#include "converted_module.h"

#include <coreinit/debug.h>
#include <coreinit/dynload.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <whb/proc.h>
#include <stdbool.h>

static u8 *memory;
static volatile u32 preempt, checkpoint;
static u32 bulk_copy;

static void unexpected_call(CPU *cpu, u32 arg)
{
    (void)cpu;
    (void)arg;
    OSFatal("Unexpected guest call in the conversion module probe");
}

static void unexpected_yield(CPU *cpu)
{
    unexpected_call(cpu, 0);
}

static void unexpected_instruction(CPU *cpu, u32 addr, u32 word)
{
    (void)word;
    unexpected_call(cpu, addr);
}

static const struct ConverterHost services = {
    sizeof(services), CONVERTER_MODULE_ABI, &memory, &preempt, &checkpoint, &bulk_copy,
    unexpected_call, unexpected_call, unexpected_yield, unexpected_instruction, memcpy, sqrtf, sqrt,
};

static bool check_module(const char *path)
{
    OSDynLoad_Module handle;
    OSDynLoad_Error status = OSDynLoad_Acquire(path, &handle);
    if (status != OS_DYNLOAD_OK) {
        OSReport("[converted-probe] acquire: %08x\n", (unsigned)status);
        return false;
    }

    void *symbol = NULL;
    status = OSDynLoad_FindExport(handle, OS_DYNLOAD_EXPORT_FUNC, "converter_bind", &symbol);
    bool ok = false;
    if (status == OS_DYNLOAD_OK && symbol) {
        ConverterBind bind = (ConverterBind)symbol;
        struct ConverterHost incompatible = services;
        incompatible.abi += 1;
        const bool rejected = !bind(&incompatible);
        const struct ConverterModule *module = bind(&services);
        if (module && module->size >= sizeof(*module) && module->abi == CONVERTER_MODULE_ABI) {
            OSReport("[converted-probe] program %016llx, %u entries, %u CROs, %u geometry programs\n",
                     (unsigned long long)module->program_id, module->entry_count, module->cro_count, module->geometry_count);
            ok = rejected && module->program_id == CONVERTER_PROGRAM_ID &&
                 module->entries && module->entry_count && module->entry_count < 1000000u &&
                 (!module->geometry_count || module->geometry) &&
                 (!module->cro_count || module->cros) && (!module->class_count || module->classes);
            for (u32 i = 0; ok && i < module->entry_count; ++i) {
                const GuestEntry *entry = &module->entries[i];
                ok = entry->fn && (i == 0 || entry[-1].addr < entry->addr);
            }
        }
    }
    OSDynLoad_Release(handle);
    return ok;
}

int main(void)
{
    WHBProcInit();
    const char *path = "~/3ds-converter/probe/converted_game.rpl";
    const bool first = check_module(path);
    const bool reload = check_module(path);
    OSReport("[converted-probe] SD module bind/reload: %s\n", first && reload ? "PASS" : "FAIL");
    while (WHBProcIsRunning())
        OSSleepTicks(OSMillisecondsToTicks(25));
    WHBProcShutdown();
    return 0;
}
