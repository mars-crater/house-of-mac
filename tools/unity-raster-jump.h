// The pinned Unity rasterizer recovers from cell pool exhaustion using a
// statically linked MSVC longjmp. Guest frames and native C frames must both
// unwind. Bound the native jump target to the lifetime of the raster call.
#pragma once
#include "cpu.h"
#include <setjmp.h>

void F_1612caf60(CPU *);
void F_161808828(CPU *);

typedef struct RasterJump {
    jmp_buf host;
    CPU *cpu;
    uint64_t buffer;
    struct RasterJump *previous;
} RasterJump;

static _Thread_local RasterJump *raster_jump;

static void house_raster_call(CPU *c) {
    if (rd64(c->rsp) != 0x16130fe71ull) {
        F_1612caf60(c);
        return;
    }
    // The caller has already saved its guest context at raster + 0xa0.
    // Its recovery branch returns 0x62, the raster overflow error.
    CPU saved = *c;
    RasterJump target = {.cpu = c, .buffer = c->r8 + 0xa0, .previous = raster_jump};
    raster_jump = &target;
    if (setjmp(target.host) == 0) {
        F_1612caf60(c);
    } else {
        *c = saved;
        c->rsp += 8;
        c->rax = 0x62;
    }
    raster_jump = target.previous;
}

static void house_raster_longjmp(CPU *c) {
    if (raster_jump && raster_jump->cpu == c && raster_jump->buffer == c->rcx &&
        rd64(c->rsp) == 0x16130f591ull)
        longjmp(raster_jump->host, 1);
    F_161808828(c);
}

#define F_1612caf60 house_raster_call
#define F_161808828 house_raster_longjmp
