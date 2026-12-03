#ifndef OBSINOS_LWIP_ARCH_CC_H
#define OBSINOS_LWIP_ARCH_CC_H

#include <stdint.h>
#include <stddef.h>
#include "../../../include/hal.h"

typedef uint32_t sys_prot_t;
#define BYTE_ORDER LITTLE_ENDIAN
#define LWIP_NO_CTYPE_H 1
#define LWIP_PLATFORM_DIAG(args) do { HalPrintf args; } while (0)
#define LWIP_PLATFORM_ASSERT(message) do { \
    HalPrintf("[lwIP] assertion failed: %s (%s:%d)\n", message, __FILE__, __LINE__); \
    for (;;) HalHlt(); \
} while (0)

#define PACK_STRUCT_FIELD(x) x
#define PACK_STRUCT_STRUCT __attribute__((packed))
#define PACK_STRUCT_BEGIN
#define PACK_STRUCT_END
#define PACK_STRUCT_FLD_8(x) x
#define PACK_STRUCT_FLD_S(x) x

#endif
