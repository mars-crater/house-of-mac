#pragma once
#include "cpu.h"
#include <arm_neon.h>

static inline XMM house_pshufb(XMM pixels, XMM mask) {
    // PSHUFB ignores bits 4..6 and zeroes a lane when bit 7 is set.
    return (XMM){ .vb = vqtbl1q_u8(pixels.vb, vandq_u8(mask.vb, vdupq_n_u8(0x8f))) };
}

static inline XMM house_pmaddubsw(XMM pixels, XMM weights) {
    int16x8_t lo = vmulq_s16(vreinterpretq_s16_u16(vmovl_u8(vget_low_u8(pixels.vb))),
                             vmovl_s8(vget_low_s8(weights.vc)));
    int16x8_t hi = vmulq_s16(vreinterpretq_s16_u16(vmovl_high_u8(pixels.vb)),
                             vmovl_high_s8(weights.vc));
    // Individual products fit in 16 bits; saturate the adjacent-pair sums.
    return (XMM){ .vh = vqaddq_s16(vuzp1q_s16(lo, hi), vuzp2q_s16(lo, hi)) };
}
