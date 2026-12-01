#include "rt.h"
#include "handles.h"

// The framework exposes up to 64 logical CPUs, all in processor group 0.
// Unity queries RelationGroup twice: once for size and once for the record.
void I_kernel32_dll_GetLogicalProcessorInformationEx(CPU *c) {
    uint64_t buf = A1, length = A2;
    if (A0 != 4 || !length) { set_last_error(87); RET(0); return; }
    enum { record_size = 80 };
    uint32_t capacity = rd32(length);
    wr32(length, record_size);
    if (!buf || capacity < record_size) {
        set_last_error(122); RET(0); return;
    }
    memset(PTR(buf), 0, record_size);
    wr32(buf, 4); wr32(buf + 4, record_size);
    wr16(buf + 8, 1); wr16(buf + 10, 1);
    wr8(buf + 32, rt_ncpu()); wr8(buf + 33, rt_ncpu());
    wr64(buf + 72, rt_cpu_mask());
    RET(1);
}
