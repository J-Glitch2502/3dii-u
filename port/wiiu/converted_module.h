// ABI shared by the launcher and generated game modules.
#ifndef CONVERTER_MODULE_H
#define CONVERTER_MODULE_H

#include "cpu.h"

#define CONVERTER_MODULE_ABI 1u

struct ConverterHost {
    u32 size, abi;
    u8 **memory;
    volatile u32 *preempt, *checkpoint;
    u32 *bulk_copy;
    void (*dispatch)(CPU *, u32);
    void (*svc)(CPU *, u32);
    void (*yield_to_guest)(CPU *);
    void (*undefined_instruction)(CPU *, u32, u32);
    void *(*copy)(void *, const void *, size_t);
    float (*sqrt_float)(float);
    double (*sqrt_double)(double);
};

struct ConverterModule {
    u32 size, abi;
    u64 program_id;
    const GuestEntry *entries;
    u32 entry_count, resumable;
    const GuestCro *cros;
    u32 cro_count;
    const GuestClass *classes;
    u32 class_count;
    const struct gs_native *geometry;
    u32 geometry_count;
};

typedef const struct ConverterModule *(*ConverterBind)(const struct ConverterHost *);

#endif
