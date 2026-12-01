#include "rt.h"
#include <mach/mach.h>
#include <mach/mach_vm.h>

void framework_virtual_query(CPU *c);

void I_kernel32_dll_VirtualQuery(CPU *c) {
    uint64_t page = A0 & ~0xfffull;
    uint64_t out = A1;
    if (!out || A2 < 48 || page >= 0x7fffffff0000ull) {
        set_last_error(87);
        RET(0);
        return;
    }

    framework_virtual_query(c);
    if (rd32(out + 40) == 0x20000) return; // framework-tracked guest allocation

    mach_vm_address_t base = page;
    mach_vm_size_t size = 0;
    vm_region_basic_info_data_64_t region;
    mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t object = MACH_PORT_NULL;
    kern_return_t result = mach_vm_region(mach_task_self(), &base, &size,
        VM_REGION_BASIC_INFO_64, (vm_region_info_t)&region, &count, &object);
    if (object != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), object);
    memset(PTR(out), 0, 48);
    wr64(out, page);
    if (result == KERN_INVALID_ADDRESS || (result == KERN_SUCCESS && base > page)) {
        uint64_t end = result == KERN_SUCCESS ? base : 0x7fffffff0000ull;
        wr64(out + 24, end - page);
        wr32(out + 32, 0x10000); // MEM_FREE
    } else if (result == KERN_SUCCESS) {
        static const uint32_t protection[] = {1, 2, 4, 4, 16, 32, 64, 64};
        uint32_t protect = protection[region.protection & 7];
        wr64(out + 8, base);
        wr32(out + 16, protect);
        wr64(out + 24, base + size - page);
        wr32(out + 32, 0x1000); // MEM_COMMIT
        wr32(out + 36, protect);
        wr32(out + 40, 0x20000); // private host mapping
    } else {
        set_last_error(87);
        RET(0);
        return;
    }
    RET(48);
}
