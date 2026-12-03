#include "../../include/hal.h"
#include "../../include/rtl.h"
#include "lwip/arch.h"
#include "lwip/sys.h"

u32_t sys_now(void) {
    return (u32_t)HalGetTickCount();
}

uint32_t NetRandom32(void) {
    static uint32_t state = 0xA5C31E27U;
    uint32_t lo, hi;
    __asm__ volatile ("rdtsc" : "=a"(lo), "=d"(hi));
    state ^= lo ^ (hi * 0x9E3779B9U) ^ (uint32_t)HalGetTickCount();
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}
