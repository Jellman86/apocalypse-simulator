#include "ZstdCodec.h"

#include "zstd.h"

namespace impact::codec
{
bool compress(const void *src, std::size_t srcBytes, std::vector<std::uint8_t> &out, int level)
{
    if (!src && srcBytes > 0)
        return false;
    const std::size_t bound = ZSTD_compressBound(srcBytes);
    out.resize(bound);
    const std::size_t got = ZSTD_compress(out.data(), bound, src, srcBytes, level);
    if (ZSTD_isError(got))
    {
        out.clear();
        return false;
    }
    out.resize(got);
    return true;
}

bool decompress(const void *src, std::size_t srcBytes, std::size_t maxRawBytes, std::vector<std::uint8_t> &out)
{
    if (!src || srcBytes == 0)
        return false;
    const unsigned long long raw = ZSTD_getFrameContentSize(src, srcBytes);
    if (raw == ZSTD_CONTENTSIZE_ERROR || raw == ZSTD_CONTENTSIZE_UNKNOWN || raw > maxRawBytes)
        return false;
    const std::size_t want = static_cast<std::size_t>(raw);
    out.resize(want);
    const std::size_t got = ZSTD_decompress(out.data(), want, src, srcBytes);
    if (ZSTD_isError(got) || got != want)
    {
        out.clear();
        return false;
    }
    return true;
}
} // namespace impact::codec
