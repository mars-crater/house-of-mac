#include "rt.h"
#include <mach/mach.h>
#include <sys/sysctl.h>
#include <unistd.h>

// Keep the runtime's virtual address limits, but report host physical memory
// and swap rather than a fixed 16 GiB machine with 12 GiB free.
static void report_memory(CPU *c, int extended) {
    uint64_t b = A0, total = 0;
    size_t size = sizeof total;
    if (!b || (extended && rd32(b) != 64) ||
        sysctlbyname("hw.memsize", &total, &size, NULL, 0) || !total) {
        RET(0); return;
    }
    vm_statistics64_data_t vm;
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    mach_port_t host = mach_host_self();
    kern_return_t status = host_statistics64(host, HOST_VM_INFO64,
        (host_info64_t)&vm, &count);
    mach_port_deallocate(mach_task_self(), host);
    if (status != KERN_SUCCESS) { RET(0); return; }
    uint64_t available = ((uint64_t)vm.free_count + vm.inactive_count) * getpagesize();
    if (available > total) available = total;
    struct xsw_usage swap = {0};
    size = sizeof swap;
    sysctlbyname("vm.swapusage", &swap, &size, NULL, 0);
    wr32(b, extended ? 64 : 56);
    wr32(b + 4, (total - available) * 100 / total);
    wr64(b + 8, total); wr64(b + 16, available);
    wr64(b + 24, total + swap.xsu_total); wr64(b + 32, available + swap.xsu_avail);
    wr64(b + 40, 128ull << 40); wr64(b + 48, 120ull << 40);
    if (extended) wr64(b + 56, 0);
    RET(1);
}

void I_kernel32_dll_GlobalMemoryStatusEx(CPU *c) { report_memory(c, 1); }
void I_kernel32_dll_GlobalMemoryStatus(CPU *c) { report_memory(c, 0); }
