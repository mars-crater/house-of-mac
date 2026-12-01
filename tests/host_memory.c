#include "rt.h"
#include <sys/sysctl.h>

void I_kernel32_dll_GlobalMemoryStatusEx(CPU *);
void I_kernel32_dll_GlobalMemoryStatus(CPU *);
int main(void) {
    uint64_t host;
    size_t size = sizeof host;
    if (sysctlbyname("hw.memsize", &host, &size, NULL, 0)) return 1;
    for (int extended = 0; extended <= 1; ++extended) {
        uint64_t info[8] = {0}, b = G(info);
        CPU cpu = {0}, *c = &cpu;
        A0 = b;
        wr32(b, extended ? 64 : 56);
        info[7] = UINT64_MAX;
        if (extended) I_kernel32_dll_GlobalMemoryStatusEx(c);
        else I_kernel32_dll_GlobalMemoryStatus(c);
        if ((extended && !cpu.rax) || info[1] != host || info[2] > host ||
            rd32(b + 4) > 100 || info[3] < host || info[4] > info[3] ||
            info[7] != (extended ? 0 : UINT64_MAX)) return 2;
    }
    printf("PASS: both memory APIs report %llu MiB\n", (unsigned long long)(host >> 20));
    return 0;
}
