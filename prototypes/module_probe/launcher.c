#include "probe_abi.h"

#include <coreinit/debug.h>
#include <coreinit/dynload.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <whb/proc.h>
#include <stdbool.h>

static bool run_module(const char *name, uint32_t expected_id)
{
    OSDynLoad_Module handle;
    OSDynLoad_Error result = OSDynLoad_Acquire(name, &handle);
    if (result != OS_DYNLOAD_OK) {
        OSReport("[converter-probe] acquire %s: %08x\n", name, (unsigned)result);
        return false;
    }
    void *address = NULL;
    result = OSDynLoad_FindExport(handle, OS_DYNLOAD_EXPORT_FUNC, "converter_probe_query", &address);
    bool ok = false;
    if (result == OS_DYNLOAD_OK && address) {
        const struct ConverterProbe *probe = ((ConverterProbeQuery)address)();
        if (probe && probe->size >= sizeof(*probe) && probe->abi == CONVERTER_PROBE_ABI &&
            probe->game_id == expected_id && probe->step) {
            ok = probe->step() == 1 && probe->step() == 2;
        }
    }
    OSReport("[converter-probe] %s expected game %u: %s (export %08x)\n",
             name, (unsigned)expected_id, ok ? "PASS" : "FAIL", (unsigned)result);
    OSDynLoad_Release(handle);
    return ok;
}

static void run_switch_test(const char *storage, const char *module_a, const char *module_b)
{
    const bool first = run_module(module_a, 1);
    const bool second = run_module(module_b, 2);
    const bool reload = run_module(module_a, 1);
    OSReport("[converter-probe] %s A/B/A: %s\n",
             storage, first && second && reload ? "PASS" : "FAIL");
}

int main(void)
{
    WHBProcInit();
    run_switch_test("title code", "converter_probe_a.rpl", "converter_probe_b.rpl");
    run_switch_test("SD library", "~/3ds-converter/probe/converter_sd_a.rpl",
                    "~/3ds-converter/probe/converter_sd_b.rpl");
    while (WHBProcIsRunning())
        OSSleepTicks(OSMillisecondsToTicks(25));
    WHBProcShutdown();
    return 0;
}
