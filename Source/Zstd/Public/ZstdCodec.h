// Thin wrapper around Zstandard, usable both inside Unreal and standalone with CMake.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#ifdef ZSTD_API
#include "CoreTypes.h"
#else
#define ZSTD_API
#endif

namespace impact::codec
{
ZSTD_API bool compress(const void *src, std::size_t srcBytes, std::vector<std::uint8_t> &out, int level = 15);
ZSTD_API bool decompress(const void *src, std::size_t srcBytes, std::size_t maxRawBytes, std::vector<std::uint8_t> &out);
} // namespace impact::codec
