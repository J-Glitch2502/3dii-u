#pragma once

#include <cstdint>
#include <string>

namespace wiiu {
void configure_converter_pair(std::uint64_t guest_title);
bool return_to_converter_home();
bool converter_pair_guest_exit();
void dispatch_converter_pair();
std::string paired_system_archive(const char *name);
}
