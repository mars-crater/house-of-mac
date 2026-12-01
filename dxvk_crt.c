#include "rt.h"
#include "handles.h"

// DXVK's MinGW build imports these primitives through UCRT API sets.
// The framework provides the same Win64 ABI under the vcruntime140 names.
#define CRT_FORWARD(module, name) \
    void I_vcruntime140_dll_##name(CPU *); \
    void I_api_ms_win_crt_##module##_l1_1_0_dll_##name(CPU *c) { I_vcruntime140_dll_##name(c); }

CRT_FORWARD(private, memcpy)
CRT_FORWARD(private, memcmp)
CRT_FORWARD(private, memmove)
CRT_FORWARD(private, memchr)
CRT_FORWARD(string, memset)
CRT_FORWARD(private, strchr)

// _beginthreadex and CreateThread use the same six parameter positions;
// x64 uses one calling convention for the DWORD-returning guest entry.
void I_kernel32_dll_CreateThread(CPU *);
void I_api_ms_win_crt_runtime_l1_1_0_dll__beginthreadex(CPU *c) {
    I_kernel32_dll_CreateThread(c);
}

// Modules stay loaded for the lifetime of this runtime; device Release
// is not process shutdown.
void I_ntdll_dll_RtlDllShutdownInProgress(CPU *c) { RET(0); }

void I_kernel32_dll_OpenThread(CPU *);
void I_kernel32_dll_CloseHandle(CPU *);
void I_api_ms_win_crt_runtime_l1_1_0_dll__endthreadex(CPU *c) {
    uint32_t status = A0;
    A2 = rt_thread_id();
    I_kernel32_dll_OpenThread(c);
    uint64_t handle = c->rax;
    h_lock();
    HObj *thread = h_get(handle);
    if (thread) {
        thread->state = 1;
        thread->exit_code = status;
        h_wake(thread);
    }
    h_unlock();
    A0 = handle;
    I_kernel32_dll_CloseHandle(c); // OpenThread reference
    I_kernel32_dll_CloseHandle(c); // running-thread reference
    pthread_exit(NULL);
}

void I_kernel32_dll_FreeLibraryAndExitThread(CPU *c) {
    // Translated modules remain resident, matching the runtime's FreeLibrary.
    A0 = A1;
    I_api_ms_win_crt_runtime_l1_1_0_dll__endthreadex(c);
}
