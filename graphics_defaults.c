#include "rt.h"

// Extend the game's Windows GPU shortlist using the active Unity renderer's
// SystemInfo. A software renderer on an Apple host is not an Apple GPU.
int house_apple_medium_default(CPU *c) {
    CPU query = *c;
    uint64_t method_info = 0;
    int vendor = (int)guest_call(&query, 0x166cc2730, 1, &method_info);
    if (vendor != 0x106b) return 0;
    int ram = (int)guest_call(&query, 0x166cc2980, 1, &method_info);
    int graphics = (int)guest_call(&query, 0x166cc2800, 1, &method_info);
    int cores = (int)guest_call(&query, 0x166cc29b0, 1, &method_info);
    // Conservative first-launch policy. GPU and system memory overlap:
    // require headroom in both reports rather than adding them together.
    int medium = ram >= 16384 && graphics >= 6144 && cores >= 8;
    static int logged;
    if (!__atomic_exchange_n(&logged, 1, __ATOMIC_RELAXED))
        rt_log("[graphics] Apple defaults: %d CPUs, %d MiB RAM, %d MiB graphics budget: %s\n",
               cores, ram, graphics, medium ? "medium" : "low");
    return medium;
}
