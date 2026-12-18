#ifndef PORT_H
#define PORT_H

#include "Types.h"

#ifdef __BIG_ENDIAN__
# define VBA_BIG_ENDIAN
#elif defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
# define VBA_BIG_ENDIAN
#else
# define VBA_LITTLE_ENDIAN
#endif

// swaps a 16-bit value
static inline u16 swap16(u16 v)
{
  return (v<<8)|(v>>8);
}

// swaps a 32-bit value
static inline u32 swap32(u32 v)
{
  return (v<<24)|((v<<8)&0xff0000)|((v>>8)&0xff00)|(v>>24);
}

#if defined(VBA_BIG_ENDIAN) && defined(__GNUC__) && defined(__powerpc__)

// PowerPC: byte-reversed load/store instructions
#define READ16LE(base) \
  ({ unsigned short lhbrxResult;       \
     __asm__ ("lhbrx %0, 0, %1" : "=r" (lhbrxResult) : "r" (base) : "memory"); \
      lhbrxResult; })

#define READ32LE(base) \
  ({ unsigned long lwbrxResult; \
     __asm__ ("lwbrx %0, 0, %1" : "=r" (lwbrxResult) : "r" (base) : "memory"); \
      lwbrxResult; })

#define WRITE16LE(base, value) \
  __asm__ ("sthbrx %0, 0, %1" : : "r" (value), "r" (base) : "memory")

#define WRITE32LE(base, value) \
  __asm__ ("stwbrx %0, 0, %1" : : "r" (value), "r" (base) : "memory")

#elif defined(VBA_BIG_ENDIAN)

// Other big-endian targets: load/store natively and swap
static inline u16 vbaRead16LE(const void *p) { u16 v; __builtin_memcpy(&v, p, sizeof(v)); return swap16(v); }
static inline u32 vbaRead32LE(const void *p) { u32 v; __builtin_memcpy(&v, p, sizeof(v)); return swap32(v); }
static inline void vbaWrite16LE(void *p, u16 v) { v = swap16(v); __builtin_memcpy(p, &v, sizeof(v)); }
static inline void vbaWrite32LE(void *p, u32 v) { v = swap32(v); __builtin_memcpy(p, &v, sizeof(v)); }

#define READ16LE(base) vbaRead16LE((const void *)(base))
#define READ32LE(base) vbaRead32LE((const void *)(base))
#define WRITE16LE(base, value) vbaWrite16LE((void *)(base), (u16)(value))
#define WRITE32LE(base, value) vbaWrite32LE((void *)(base), (u32)(value))

#else

// Little-endian targets: memory already is in GBA byte order.
// memcpy keeps this safe for byte buffers accessed as 16/32-bit values;
// compilers emit a single load/store.
static inline u16 vbaRead16LE(const void *p) { u16 v; __builtin_memcpy(&v, p, sizeof(v)); return v; }
static inline u32 vbaRead32LE(const void *p) { u32 v; __builtin_memcpy(&v, p, sizeof(v)); return v; }
static inline void vbaWrite16LE(void *p, u16 v) { __builtin_memcpy(p, &v, sizeof(v)); }
static inline void vbaWrite32LE(void *p, u32 v) { __builtin_memcpy(p, &v, sizeof(v)); }

#define READ16LE(base) vbaRead16LE((const void *)(base))
#define READ32LE(base) vbaRead32LE((const void *)(base))
#define WRITE16LE(base, value) vbaWrite16LE((void *)(base), (u16)(value))
#define WRITE32LE(base, value) vbaWrite32LE((void *)(base), (u32)(value))

#endif

#endif // PORT_H
