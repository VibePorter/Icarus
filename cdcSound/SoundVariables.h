#pragma once
#include <cstdint>

namespace cdc {

// Numbers that scripts and sounds share. The sounds that read and write them are not implemented
// yet, so for now only scripts do.
inline uint8_t g_soundVariables[256] = {};

}
