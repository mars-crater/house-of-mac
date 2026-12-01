// GC can inspect a translated worker while its registers are spilled at a
// native wait boundary. Never return a stale snapshot of running guest code.
#include "rt.h"
#include "handles.h"
#include <CoreFoundation/CoreFoundation.h>

void framework_wait_ex(CPU *c);
void framework_wait_single(CPU *c);
void framework_wait_multiple(CPU *c);
void framework_sleep(CPU *c);
void framework_enter_cs(CPU *c);
void framework_lock_shared(CPU *c);
void framework_lock_exclusive(CPU *c);
void framework_resume(CPU *c);

typedef struct WaitSnapshot {
    uint32_t tid;
    unsigned holds;
    CPU cpu;
    struct WaitSnapshot *next;
} WaitSnapshot;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t resumed = PTHREAD_COND_INITIALIZER;
static WaitSnapshot *waiting;

static void snapshot_wait(CPU *c, void (*wait)(CPU *)) {
    WaitSnapshot snapshot = { .tid = rt_thread_id(), .cpu = *c };
    pthread_mutex_lock(&lock);
    snapshot.next = waiting;
    waiting = &snapshot;
    pthread_mutex_unlock(&lock);
    wait(c);
    pthread_mutex_lock(&lock);
    while (snapshot.holds) pthread_cond_wait(&resumed, &lock);
    WaitSnapshot **link = &waiting;
    while (*link != &snapshot) link = &(*link)->next;
    *link = snapshot.next;
    pthread_mutex_unlock(&lock);
}
void I_kernel32_dll_WaitForSingleObjectEx(CPU *c) { snapshot_wait(c, framework_wait_ex); }
void I_kernel32_dll_WaitForSingleObject(CPU *c) { snapshot_wait(c, framework_wait_single); }
void I_kernel32_dll_WaitForMultipleObjects(CPU *c) { snapshot_wait(c, framework_wait_multiple); }
void I_kernel32_dll_WaitForMultipleObjectsEx(CPU *c) { snapshot_wait(c, framework_wait_multiple); }
void I_kernel32_dll_Sleep(CPU *c) { snapshot_wait(c, framework_sleep); }
int rt_cs_try(CPU *, uint64_t);
static void enter_cs(CPU *c) {
    if (!pthread_main_np()) { framework_enter_cs(c); return; }
    // DXGI holds its lock while synchronously requesting a CAMetalLayer
    // from the main queue during resize. Service that queue while waiting.
    while (!rt_cs_try(c, A0))
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.002, true);
}
void I_kernel32_dll_EnterCriticalSection(CPU *c) { snapshot_wait(c, enter_cs); }
void I_kernel32_dll_AcquireSRWLockShared(CPU *c) { snapshot_wait(c, framework_lock_shared); }
void I_kernel32_dll_AcquireSRWLockExclusive(CPU *c) { snapshot_wait(c, framework_lock_exclusive); }

static WaitSnapshot *lookup(uint64_t handle) {
    h_lock();
    HObj *thread = h_get(handle);
    uint32_t tid = thread && thread->type == HT_THREAD ? thread->tid : 0;
    h_unlock();
    for (WaitSnapshot *s = waiting; s; s = s->next)
        if (s->tid == tid) return s;
    return NULL;
}

void I_kernel32_dll_SuspendThread(CPU *c) {
    pthread_mutex_lock(&lock);
    WaitSnapshot *s = lookup(A0);
    if (s && s->tid != rt_thread_id()) RET(s->holds++);
    else {
        if (getenv("HOUSEPARTY_TRACE_GC") && c->rdi == 100 && rd64(c->rsp) == 0x16440014b) {
            h_lock();
            HObj *target = h_get(A0);
            rt_log("[gc] target tid %u handle %llx collector tid %u\n", target ? target->tid : 0,
                   (unsigned long long)A0, rt_thread_id());
            h_unlock();
        }
        set_last_error(50); RET(UINT32_MAX);
    }
    int busy = !s;
    pthread_mutex_unlock(&lock);
    // A worker in a synchronous Cocoa call cannot reach a wait boundary
    // until the main thread services the dispatch queue.
    if (busy && pthread_main_np())
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.001, true);
}

void I_kernel32_dll_ResumeThread(CPU *c) {
    pthread_mutex_lock(&lock);
    WaitSnapshot *s = lookup(A0);
    if (s && s->holds) {
        RET(s->holds--);
        if (!s->holds) pthread_cond_broadcast(&resumed);
        pthread_mutex_unlock(&lock);
    } else {
        pthread_mutex_unlock(&lock);
        framework_resume(c);
    }
}

void I_kernel32_dll_GetThreadContext(CPU *c) {
    // This exact IL2CPP collector reads the 16 GPR slots only.
    uint64_t out = A1;
    pthread_mutex_lock(&lock);
    WaitSnapshot *s = lookup(A0);
    if (s && s->holds && out && rd64(c->rsp) == 0x164400167 &&
        rd32(out + 48) == 0x100003) {
        const CPU *r = &s->cpu;
        uint64_t regs[] = { r->rax, r->rcx, r->rdx, r->rbx, r->rsp, r->rbp,
            r->rsi, r->rdi, r->r8, r->r9, r->r10, r->r11, r->r12, r->r13, r->r14, r->r15 };
        memcpy(PTR(out + 120), regs, sizeof(regs));
        RET(1);
    } else {
        set_last_error(50);
        RET(0);
    }
    pthread_mutex_unlock(&lock);
}
