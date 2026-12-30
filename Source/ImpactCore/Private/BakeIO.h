// Internal binary serialization, SHA-256, byte-shuffle and float16 helpers for Bake.
// Every reader checks bounds before reading or allocating: input files are untrusted.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace impact::bakeio
{
// A value as it goes into a key: to nine digits. Many of them are worked out, and the last digits come out differently on
// another processor or with another compiler, while the file has to be found by the app on all of them.
inline double canonDouble(double v)
{
    if (v == 0.0 || !std::isfinite(v))
        return v == 0.0 ? 0.0 : v;
    int exponent = 0;
    const double part = std::frexp(v, &exponent);
    return std::ldexp(std::nearbyint(part * 1073741824.0), exponent - 30);
}

class Sha256
{
  public:
    void update(const void *data, std::size_t bytes)
    {
        const auto *p = static_cast<const std::uint8_t *>(data);
        m_total += static_cast<std::uint64_t>(bytes);
        while (bytes > 0)
        {
            const std::size_t take = std::min(bytes, std::size_t{64} - m_fill);
            std::memcpy(m_buf + m_fill, p, take);
            m_fill += take;
            p += take;
            bytes -= take;
            if (m_fill == 64)
            {
                compress(m_buf);
                m_fill = 0;
            }
        }
    }

    void updateU8(std::uint8_t v) { update(&v, 1); }
    void updateU16(std::uint16_t v)
    {
        const std::uint8_t b[2] = {static_cast<std::uint8_t>(v), static_cast<std::uint8_t>(v >> 8)};
        update(b, 2);
    }
    void updateU32(std::uint32_t v)
    {
        const std::uint8_t b[4] = {static_cast<std::uint8_t>(v), static_cast<std::uint8_t>(v >> 8),
                                   static_cast<std::uint8_t>(v >> 16), static_cast<std::uint8_t>(v >> 24)};
        update(b, 4);
    }
    void updateI32(std::int32_t v) { updateU32(static_cast<std::uint32_t>(v)); }
    void updateU64(std::uint64_t v)
    {
        std::uint8_t b[8];
        for (int i = 0; i < 8; ++i)
            b[i] = static_cast<std::uint8_t>(v >> (8 * i));
        update(b, 8);
    }
    void updateDouble(double v)
    {
        const double c = canonDouble(v);
        std::uint64_t bits = 0;
        std::memcpy(&bits, &c, 8);
        updateU64(bits);
    }
    void updateBool(bool v) { updateU8(v ? 1 : 0); }
    void updateStr(const std::string &s)
    {
        updateU64(static_cast<std::uint64_t>(s.size()));
        if (!s.empty())
            update(s.data(), s.size());
    }

    std::array<std::uint8_t, 32> finish()
    {
        const std::uint64_t bits = m_total * 8;
        const std::uint8_t pad = 0x80;
        update(&pad, 1);
        const std::uint8_t zero = 0;
        while (m_fill != 56)
            update(&zero, 1);
        std::uint8_t len[8];
        for (int i = 0; i < 8; ++i)
            len[i] = static_cast<std::uint8_t>(bits >> (56 - 8 * i));
        update(len, 8);
        std::array<std::uint8_t, 32> out{};
        for (int i = 0; i < 8; ++i)
        {
            out[static_cast<std::size_t>(4 * i + 0)] = static_cast<std::uint8_t>(m_state[static_cast<std::size_t>(i)] >> 24);
            out[static_cast<std::size_t>(4 * i + 1)] = static_cast<std::uint8_t>(m_state[static_cast<std::size_t>(i)] >> 16);
            out[static_cast<std::size_t>(4 * i + 2)] = static_cast<std::uint8_t>(m_state[static_cast<std::size_t>(i)] >> 8);
            out[static_cast<std::size_t>(4 * i + 3)] = static_cast<std::uint8_t>(m_state[static_cast<std::size_t>(i)]);
        }
        return out;
    }

  private:
    static std::uint32_t rotr(std::uint32_t x, unsigned n) { return (x >> n) | (x << (32 - n)); }

    void compress(const std::uint8_t block[64])
    {
        static constexpr std::uint32_t k[64] = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
            0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
            0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
            0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
            0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
            0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
            0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
            0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};
        std::uint32_t w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = (static_cast<std::uint32_t>(block[4 * i]) << 24) | (static_cast<std::uint32_t>(block[4 * i + 1]) << 16) |
                   (static_cast<std::uint32_t>(block[4 * i + 2]) << 8) | static_cast<std::uint32_t>(block[4 * i + 3]);
        for (int i = 16; i < 64; ++i)
        {
            const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        std::uint32_t a = m_state[0], b = m_state[1], c = m_state[2], d = m_state[3];
        std::uint32_t e = m_state[4], f = m_state[5], g = m_state[6], h = m_state[7];
        for (int i = 0; i < 64; ++i)
        {
            const std::uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const std::uint32_t ch = (e & f) ^ ((~e) & g);
            const std::uint32_t t1 = h + s1 + ch + k[i] + w[i];
            const std::uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t t2 = s0 + maj;
            h = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }
        m_state[0] += a;
        m_state[1] += b;
        m_state[2] += c;
        m_state[3] += d;
        m_state[4] += e;
        m_state[5] += f;
        m_state[6] += g;
        m_state[7] += h;
    }

    std::uint32_t m_state[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                                0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    std::uint8_t m_buf[64]{};
    std::size_t m_fill = 0;
    std::uint64_t m_total = 0;
};

class BinWriter
{
  public:
    std::vector<std::uint8_t> buf;

    void u8(std::uint8_t v) { buf.push_back(v); }
    void u16(std::uint16_t v)
    {
        buf.push_back(static_cast<std::uint8_t>(v));
        buf.push_back(static_cast<std::uint8_t>(v >> 8));
    }
    void i16(std::int16_t v) { u16(static_cast<std::uint16_t>(v)); }
    void u32(std::uint32_t v)
    {
        for (int i = 0; i < 4; ++i)
            buf.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
    }
    void i32(std::int32_t v) { u32(static_cast<std::uint32_t>(v)); }
    void u64(std::uint64_t v)
    {
        for (int i = 0; i < 8; ++i)
            buf.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
    }
    void f32(float v)
    {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &v, 4);
        u32(bits);
    }
    void f64(double v)
    {
        std::uint64_t bits = 0;
        std::memcpy(&bits, &v, 8);
        u64(bits);
    }
    void bytes(const void *p, std::size_t n)
    {
        if (n == 0)
            return;
        const auto *b = static_cast<const std::uint8_t *>(p);
        buf.insert(buf.end(), b, b + n);
    }
    void shuffledU16(const std::uint16_t *src, std::size_t count)
    {
        const std::size_t base = buf.size();
        buf.resize(base + count * 2);
        for (std::size_t i = 0; i < count; ++i)
        {
            buf[base + i] = static_cast<std::uint8_t>(src[i]);
            buf[base + count + i] = static_cast<std::uint8_t>(src[i] >> 8);
        }
    }
    void shuffledI16(const std::int16_t *src, std::size_t count)
    {
        const std::size_t base = buf.size();
        buf.resize(base + count * 2);
        for (std::size_t i = 0; i < count; ++i)
        {
            const auto u = static_cast<std::uint16_t>(src[i]);
            buf[base + i] = static_cast<std::uint8_t>(u);
            buf[base + count + i] = static_cast<std::uint8_t>(u >> 8);
        }
    }
    void shuffledF32(const float *src, std::size_t count)
    {
        const std::size_t base = buf.size();
        buf.resize(base + count * 4);
        for (std::size_t i = 0; i < count; ++i)
        {
            std::uint32_t u = 0;
            std::memcpy(&u, &src[i], 4);
            buf[base + i] = static_cast<std::uint8_t>(u);
            buf[base + count + i] = static_cast<std::uint8_t>(u >> 8);
            buf[base + 2 * count + i] = static_cast<std::uint8_t>(u >> 16);
            buf[base + 3 * count + i] = static_cast<std::uint8_t>(u >> 24);
        }
    }
};

class BinReader
{
  public:
    BinReader(const std::uint8_t *data, std::size_t size) : m_data(data), m_size(size) {}

    bool ok() const { return m_ok; }
    bool atEnd() const { return m_ok && m_pos == m_size; }
    std::size_t remaining() const { return m_ok && m_pos <= m_size ? m_size - m_pos : 0; }
    void fail() { m_ok = false; }

    bool need(std::size_t n)
    {
        if (!m_ok || n > m_size - m_pos)
        {
            m_ok = false;
            return false;
        }
        return true;
    }

    std::uint8_t u8()
    {
        if (!need(1))
            return 0;
        return m_data[m_pos++];
    }
    std::uint16_t u16()
    {
        if (!need(2))
            return 0;
        const std::uint16_t v = static_cast<std::uint16_t>(m_data[m_pos]) |
                                static_cast<std::uint16_t>(static_cast<std::uint16_t>(m_data[m_pos + 1]) << 8);
        m_pos += 2;
        return v;
    }
    std::int16_t i16() { return static_cast<std::int16_t>(u16()); }
    std::uint32_t u32()
    {
        if (!need(4))
            return 0;
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i)
            v |= static_cast<std::uint32_t>(m_data[m_pos + static_cast<std::size_t>(i)]) << (8 * i);
        m_pos += 4;
        return v;
    }
    std::int32_t i32() { return static_cast<std::int32_t>(u32()); }
    std::uint64_t u64()
    {
        if (!need(8))
            return 0;
        std::uint64_t v = 0;
        for (int i = 0; i < 8; ++i)
            v |= static_cast<std::uint64_t>(m_data[m_pos + static_cast<std::size_t>(i)]) << (8 * i);
        m_pos += 8;
        return v;
    }
    float f32()
    {
        const std::uint32_t bits = u32();
        float v = 0;
        std::memcpy(&v, &bits, 4);
        return v;
    }
    double f64()
    {
        const std::uint64_t bits = u64();
        double v = 0;
        std::memcpy(&v, &bits, 8);
        return v;
    }
    bool readBytes(void *dst, std::size_t n)
    {
        if (!need(n))
            return false;
        if (n > 0)
            std::memcpy(dst, m_data + m_pos, n);
        m_pos += n;
        return true;
    }
    bool readCount(std::size_t &out, std::size_t maxCount, std::size_t minElemBytes)
    {
        const std::uint32_t n = u32();
        if (!m_ok || n > maxCount)
        {
            m_ok = false;
            return false;
        }
        if (minElemBytes > 0 && static_cast<std::size_t>(n) > remaining() / minElemBytes)
        {
            m_ok = false;
            return false;
        }
        out = static_cast<std::size_t>(n);
        return true;
    }
    bool shuffledU16(std::uint16_t *dst, std::size_t count)
    {
        if (count > remaining() / 2)
        {
            m_ok = false;
            return false;
        }
        const std::uint8_t *lo = m_data + m_pos;
        const std::uint8_t *hi = lo + count;
        for (std::size_t i = 0; i < count; ++i)
            dst[i] = static_cast<std::uint16_t>(lo[i]) | static_cast<std::uint16_t>(static_cast<std::uint16_t>(hi[i]) << 8);
        m_pos += count * 2;
        return true;
    }
    bool shuffledI16(std::int16_t *dst, std::size_t count)
    {
        if (count > remaining() / 2)
        {
            m_ok = false;
            return false;
        }
        const std::uint8_t *lo = m_data + m_pos;
        const std::uint8_t *hi = lo + count;
        for (std::size_t i = 0; i < count; ++i)
        {
            const std::uint16_t u = static_cast<std::uint16_t>(lo[i]) | static_cast<std::uint16_t>(static_cast<std::uint16_t>(hi[i]) << 8);
            dst[i] = static_cast<std::int16_t>(u);
        }
        m_pos += count * 2;
        return true;
    }
    bool shuffledF32(float *dst, std::size_t count)
    {
        if (count > remaining() / 4)
        {
            m_ok = false;
            return false;
        }
        const std::uint8_t *b0 = m_data + m_pos;
        const std::uint8_t *b1 = b0 + count;
        const std::uint8_t *b2 = b1 + count;
        const std::uint8_t *b3 = b2 + count;
        for (std::size_t i = 0; i < count; ++i)
        {
            const std::uint32_t u = static_cast<std::uint32_t>(b0[i]) | (static_cast<std::uint32_t>(b1[i]) << 8) |
                                    (static_cast<std::uint32_t>(b2[i]) << 16) | (static_cast<std::uint32_t>(b3[i]) << 24);
            std::memcpy(&dst[i], &u, 4);
        }
        m_pos += count * 4;
        return true;
    }

  private:
    const std::uint8_t *m_data = nullptr;
    std::size_t m_size = 0;
    std::size_t m_pos = 0;
    bool m_ok = true;
};

// IEEE 754 float32 <-> float16 (round-to-nearest-even, finite clamped).
inline std::uint16_t f32ToF16(float f)
{
    if (!std::isfinite(f))
        return 0;
    std::uint32_t x = 0;
    std::memcpy(&x, &f, 4);
    const std::uint32_t sign = (x >> 16) & 0x8000u;
    const std::int32_t exp = static_cast<std::int32_t>((x >> 23) & 0xffu) - 127 + 15;
    std::uint32_t mant = x & 0x7fffffu;
    if (exp <= 0)
    {
        if (exp < -10)
            return static_cast<std::uint16_t>(sign);
        mant = (mant | 0x800000u) >> (1 - exp);
        return static_cast<std::uint16_t>(sign | ((mant + 0x1000u) >> 13));
    }
    if (exp >= 31)
        return static_cast<std::uint16_t>(sign | 0x7bffu);
    std::uint32_t body = (static_cast<std::uint32_t>(exp) << 10) + ((mant + 0x1000u) >> 13);
    if (body >= 0x7c00u)
        body = 0x7bffu;
    return static_cast<std::uint16_t>(sign | body);
}

inline float f16ToF32(std::uint16_t h)
{
    const std::uint32_t sign = static_cast<std::uint32_t>(h & 0x8000u) << 16;
    const std::uint32_t exp = (h >> 10) & 0x1fu;
    std::uint32_t mant = h & 0x3ffu;
    std::uint32_t out = 0;
    if (exp == 0)
    {
        if (mant == 0)
            out = sign;
        else
        {
            int e = -14;
            while ((mant & 0x400u) == 0)
            {
                mant <<= 1;
                --e;
            }
            mant &= 0x3ffu;
            out = sign | (static_cast<std::uint32_t>(e + 127) << 23) | (mant << 13);
        }
    }
    else if (exp == 31)
        out = sign; // reject NaN/Inf from untrusted files
    else
        out = sign | ((exp + 112) << 23) | (mant << 13);
    float f = 0;
    std::memcpy(&f, &out, 4);
    return f;
}

inline bool allFinite(double a) { return std::isfinite(a); }
template <typename... Rest> inline bool allFinite(double a, Rest... rest) { return std::isfinite(a) && allFinite(rest...); }

// Zigzag signed 16-bit deltas into unsigned so small +/- steps keep the high byte zero for byte-shuffling.
inline std::uint16_t zigzag16(std::int16_t d)
{
    const auto u = static_cast<std::uint16_t>(d);
    const std::uint16_t sign = d < 0 ? 0xFFFFu : 0u;
    return static_cast<std::uint16_t>((u << 1) ^ sign);
}
inline std::int16_t unzigzag16(std::uint16_t z)
{
    return static_cast<std::int16_t>((z >> 1) ^ static_cast<std::uint16_t>(0u - (z & 1u)));
}
} // namespace impact::bakeio
