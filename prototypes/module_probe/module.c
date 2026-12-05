#include "probe_abi.h"

#include <coreinit/dynload.h>

static uint32_t ticks;

static uint32_t step(void)
{
    return ++ticks;
}

const struct ConverterProbe *converter_probe_query(void)
{
    static const struct ConverterProbe probe = {
        sizeof(struct ConverterProbe), CONVERTER_PROBE_ABI, PROBE_GAME_ID, step,
    };
    return &probe;
}

int rpl_entry(OSDynLoad_Module module, OSDynLoad_EntryReason reason)
{
    (void)module;
    if (reason == OS_DYNLOAD_LOADED)
        ticks = 0;
    return 0;
}
