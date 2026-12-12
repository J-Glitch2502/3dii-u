// Host-only declarations for dynamically resolved nn_save exports.
#pragma once
#include <cstdint>
enum SAVEStatus { SAVE_STATUS_OK = 0 };
SAVEStatus SAVEGetSharedSaveDataPath(std::uint64_t, const char *, char *, std::uint32_t);
SAVEStatus SAVEGetSharedDataTitlePath(std::uint64_t, const char *, char *, std::uint32_t);
