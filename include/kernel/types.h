/*
 * types.h — fixed-width integer types used throughout the kernel.
 *
 * <stdint.h>, <stddef.h> and <stdbool.h> are "freestanding" headers: the
 * compiler provides them even with -ffreestanding, so no libc is involved.
 */
#ifndef KERNEL_TYPES_H
#define KERNEL_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;

#endif /* KERNEL_TYPES_H */
