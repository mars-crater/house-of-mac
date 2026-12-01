#include "rt.h"
#include "cocoa.h"
#include <pthread.h>

// Keep the Win64 layout independent of host headers. RAWINPUTHEADER is
// 24 bytes; RAWKEYBOARD and RAWMOUSE occupy 16 and 24 bytes respectively.
typedef struct {
    uint32_t type, bytes;
    uint64_t device, wparam;
    union {
        struct { uint16_t scan, flags, reserved, vk; uint32_t msg, extra; } key;
        struct { uint32_t flags, buttons, raw; int32_t dx, dy; uint32_t extra; } mouse;
    };
} Packet;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct { int enabled; uint64_t target; } reg[2];
enum { RING = 1024 };
static struct { uint64_t id; Packet p; int read; } ring[RING];
static uint64_t serial;

void framework_win_from_cocoa(uint64_t, uint32_t, uint64_t, uint64_t);
static void publish(uint64_t hwnd, Packet packet) {
    pthread_mutex_lock(&lock);
    if (!reg[packet.type].enabled) { pthread_mutex_unlock(&lock); return; }
    if (reg[packet.type].target) hwnd = reg[packet.type].target;
    uint64_t id = ++serial;
    packet.device = 0x52415700 + packet.type;
    ring[id % RING].id = id;
    ring[id % RING].p = packet;
    ring[id % RING].read = 0;
    pthread_mutex_unlock(&lock);
    framework_win_from_cocoa(hwnd, 0xff, 0, id); // WM_INPUT
}

void raw_key(uint64_t hwnd, uint32_t msg, uint64_t vk, uint64_t lp) {
    Packet p = { .type = 1, .bytes = 40 };
    p.key.scan = (lp >> 16) & 255;
    p.key.flags = ((lp >> 31) & 1) | (((lp >> 24) & 1) << 1);
    p.key.vk = vk;
    p.key.msg = msg;
    publish(hwnd, p);
}

void win_from_cocoa(uint64_t hwnd, uint32_t msg, uint64_t wp, uint64_t lp) {
    framework_win_from_cocoa(hwnd, msg, wp, lp);
    Packet p = { .bytes = 48 };
    static int x, y, have_position;
    switch (msg) {
        case 0x200: {
            int nx = (int16_t)lp, ny = (int16_t)(lp >> 16);
            if (have_position) { p.mouse.dx = nx - x; p.mouse.dy = ny - y; }
            x = nx; y = ny; have_position = 1; break;
        }
        case 0x201: case 0x203: p.mouse.buttons = 1; break;
        case 0x202: p.mouse.buttons = 2; break;
        case 0x204: case 0x206: p.mouse.buttons = 4; break;
        case 0x205: p.mouse.buttons = 8; break;
        case 0x207: case 0x209: p.mouse.buttons = 16; break;
        case 0x208: p.mouse.buttons = 32; break;
        case 0x20a: p.mouse.buttons = 0x400 | (wp & 0xffff0000); break;
        default: return;
    }
    publish(hwnd, p);
}

void I_user32_dll_RegisterRawInputDevices(CPU *c) {
    if (!A0 || !A1 || A2 != 16) { set_last_error(87); RET(0); return; }
    pthread_mutex_lock(&lock);
    for (uint32_t i = 0; i < A1; ++i) {
        uint64_t r = A0 + 16ull * i;
        uint16_t usage = rd16(r+2);
        if (rd16(r) != 1 || (usage != 2 && usage != 6)) continue;
        int type = usage == 6;
        reg[type].enabled = !(rd32(r+4) & 1);
        reg[type].target = rd64(r+8);
    }
    pthread_mutex_unlock(&lock);
    RET(1);
}

void I_user32_dll_GetRawInputData(CPU *c) {
    uint32_t command = A1;
    if (!A3 || (uint32_t)AN(4) != 24 || (command != 0x10000003 && command != 0x10000005)) {
        set_last_error(87); RET(UINT32_MAX); return;
    }
    pthread_mutex_lock(&lock);
    size_t i = A0 % RING;
    if (A0 && ring[i].id == A0) {
        unsigned size = command == 0x10000005 ? 24 : ring[i].p.bytes;
        if (!A2) { wr32(A3, size); RET(0); }
        else if (rd32(A3) < size) { wr32(A3,size); set_last_error(122); RET(UINT32_MAX); }
        else {
            memcpy(PTR(A2), &ring[i].p, size);
            if (size != 24) ring[i].read = 1;
            RET(size);
        }
    } else { set_last_error(6); RET(UINT32_MAX); }
    pthread_mutex_unlock(&lock);
}

void I_user32_dll_GetRawInputBuffer(CPU *c) {
    if (!A1 || A2 != 24) { set_last_error(87); RET(UINT32_MAX); return; }
    uint32_t cap = rd32(A1), bytes = 0, count = 0;
    pthread_mutex_lock(&lock);
    for (uint64_t id = serial < RING ? 1 : serial-RING+1; id <= serial; ++id) {
        size_t i = id % RING;
        if (ring[i].read) continue;
        unsigned n = ring[i].p.bytes;
        if (!A0) { bytes = n; break; }
        if (n > cap-bytes) {
            if (!count) { set_last_error(122); count = UINT32_MAX; bytes = n; }
            break;
        }
        memcpy(PTR(A0+bytes), &ring[i].p, n);
        bytes += n; ++count; ring[i].read = 1;
    }
    pthread_mutex_unlock(&lock);
    wr32(A1, bytes); RET(count);
}
