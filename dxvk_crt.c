#include "rt.h"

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

void I_kernel32_dll_ExitThread(CPU *);
void I_api_ms_win_crt_runtime_l1_1_0_dll__endthreadex(CPU *c) {
    // The thread cleanup handler delivers DLL_THREAD_DETACH, signals joiners,
    // and releases the running reference, including on an explicit exit.
    I_kernel32_dll_ExitThread(c);
}

void I_kernel32_dll_FreeLibraryAndExitThread(CPU *c) {
    // Translated modules remain resident, matching the runtime's FreeLibrary.
    A0 = A1;
    I_api_ms_win_crt_runtime_l1_1_0_dll__endthreadex(c);
}
