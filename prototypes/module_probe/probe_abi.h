#ifndef CONVERTER_PROBE_ABI_H
#define CONVERTER_PROBE_ABI_H

#include <stdint.h>

#define CONVERTER_PROBE_ABI 1u

struct ConverterProbe {
    uint32_t size;
    uint32_t abi;
    uint32_t game_id;
    uint32_t (*step)(void);
};

typedef const struct ConverterProbe *(*ConverterProbeQuery)(void);

#endif
