// Native regression probe: call the same Win64 shims linked into the app.
#include "rt.h"

void I_kernel32_dll_VirtualAlloc(CPU *);
void I_kernel32_dll_VirtualFree(CPU *);
static unsigned error;
void set_last_error(uint32_t value) { error = value; }

int main(void) {
    enum { page = 4096, bytes = 16 * page };
    CPU cpu = {0};
    CPU *c = &cpu;
    A1 = bytes;
    A2 = 0x3000;
    I_kernel32_dll_VirtualAlloc(&cpu);
    uint8_t *base = PTR(cpu.rax);
    if (!base) return 1;
    // At a host page boundary, in its middle, and across several host pages.
    const unsigned ranges[][2] = {{0, 1}, {2, 1}, {2, 9}};
    for (unsigned i = 0; i < sizeof(ranges)/sizeof(ranges[0]); ++i) {
        unsigned begin = ranges[i][0] * page, size = ranges[i][1] * page;
        memset(base, 0x5a, bytes);
        A0 = G(base + begin); A1 = size; A2 = 0x4000;
        I_kernel32_dll_VirtualFree(&cpu);
        if (!cpu.rax) return 2;
        for (unsigned j = 0; j < bytes; ++j) {
            unsigned expected = j >= begin && j < begin + size ? 0 : 0x5a;
            if (base[j] != expected) {
                fprintf(stderr, "decommit [%u,%u) changed byte %u incorrectly\n", begin, begin + size, j);
                return 3;
            }
        }
    }
    A0 = G(base + bytes - page); A1 = 2 * page;
    I_kernel32_dll_VirtualFree(&cpu);
    if (cpu.rax || error != 487) return 4;
    A0 = G(base); A1 = 0; A2 = 0x8000;
    I_kernel32_dll_VirtualFree(&cpu);
    puts("PASS: decommit preserves adjacent guest pages and rejects out-of-range requests");
    return !cpu.rax;
}
