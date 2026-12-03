#include "Licence.h"
#include <cstring>
#include <vector>

// Monocypher 4.0.2 (BSD-2 / CC0, see third_party/monocypher/LICENCE.md), compiled into this
// translation unit so no plugin target needs a C source or an extra library.
#if defined (__clang__)
 #pragma clang diagnostic push
 #pragma clang diagnostic ignored "-Weverything"
#elif defined (__GNUC__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wzero-as-null-pointer-constant"
 #pragma GCC diagnostic ignored "-Wsign-conversion"
 #pragma GCC diagnostic ignored "-Wconversion"
 #pragma GCC diagnostic ignored "-Wold-style-cast"
 #pragma GCC diagnostic ignored "-Wuseless-cast"
 #pragma GCC diagnostic ignored "-Wcast-align"
#elif defined (_MSC_VER)
 #pragma warning (push, 0)
#endif
#include "third_party/monocypher/monocypher.c"
#if defined (__clang__)
 #pragma clang diagnostic pop
#elif defined (__GNUC__)
 #pragma GCC diagnostic pop
#elif defined (_MSC_VER)
 #pragma warning (pop)
#endif

namespace rba::licence
{
namespace
{
    // Ed25519 public key(s) of the licence server, stored masked so they are not one obvious
    // 32-byte constant in the binary. More than one entry allows a key rotation.
    constexpr std::uint8_t keyMask[32] = {
        0xc5, 0x6d, 0x79, 0x79, 0x8d, 0xc1, 0x67, 0x35, 0xdc, 0xcc, 0xa1, 0xc6, 0xa4, 0xba, 0xaa, 0x3c,
        0xc8, 0x70, 0x38, 0x4e, 0xc8, 0xc3, 0xe5, 0x95, 0xeb, 0x6c, 0x71, 0xf5, 0xb8, 0x8c, 0x2f, 0x0b };
    constexpr std::uint8_t maskedKeys[][32] = {
        { 0x49, 0x99, 0x47, 0x92, 0x72, 0x56, 0xdf, 0x86, 0xd3, 0xf0, 0xe3, 0x7e, 0xa8, 0x1c, 0x0a, 0x47,
          0x68, 0xa5, 0x0f, 0xb4, 0x8e, 0x17, 0x98, 0x2d, 0x42, 0x60, 0x9b, 0x11, 0x65, 0xfd, 0x7d, 0x85 } };

    //==========================================================================
    // SHA-512 (FIPS 180-4). Ed25519 needs it; JUCE only ships SHA-256.
    constexpr std::uint64_t K[80] = {
        0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL, 0x3956c25bf348b538ULL,
        0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL, 0xd807aa98a3030242ULL, 0x12835b0145706fbeULL,
        0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL, 0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL,
        0xc19bf174cf692694ULL, 0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL,
        0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL, 0x983e5152ee66dfabULL,
        0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL, 0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL,
        0x06ca6351e003826fULL, 0x142929670a0e6e70ULL, 0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL,
        0x53380d139d95b3dfULL, 0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,
        0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL, 0xd192e819d6ef5218ULL,
        0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL, 0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL,
        0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL, 0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL,
        0x682e6ff3d6b2b8a3ULL, 0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,
        0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL, 0xca273eceea26619cULL,
        0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL, 0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL,
        0x113f9804bef90daeULL, 0x1b710b35131c471bULL, 0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL,
        0x431d67c49c100d4cULL, 0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL };

    inline std::uint64_t rotr (std::uint64_t x, int n) { return (x >> n) | (x << (64 - n)); }

    void sha512Block (std::uint64_t h[8], const std::uint8_t* p)
    {
        std::uint64_t w[80];
        for (int i = 0; i < 16; ++i)
        {
            w[i] = 0;
            for (int j = 0; j < 8; ++j)
                w[i] = (w[i] << 8) | p[i * 8 + j];
        }
        for (int i = 16; i < 80; ++i)
        {
            const auto s0 = rotr (w[i - 15], 1) ^ rotr (w[i - 15], 8) ^ (w[i - 15] >> 7);
            const auto s1 = rotr (w[i - 2], 19) ^ rotr (w[i - 2], 61) ^ (w[i - 2] >> 6);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        auto a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 80; ++i)
        {
            const auto t1 = hh + (rotr (e, 14) ^ rotr (e, 18) ^ rotr (e, 41)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
            const auto t2 = (rotr (a, 28) ^ rotr (a, 34) ^ rotr (a, 39)) + ((a & b) ^ (a & c) ^ (b & c));
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }

    int b64Value (char c)
    {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '-' || c == '+') return 62;
        if (c == '_' || c == '/') return 63;
        return -1;
    }

    bool parseInt (const std::string& s, std::int64_t& out)
    {
        if (s.empty() || s.size() > 18)
            return false;
        std::int64_t v = 0;
        for (auto c : s)
        {
            if (c < '0' || c > '9')
                return false;
            v = v * 10 + (c - '0');
        }
        out = v;
        return true;
    }

    bool parsePayload (const std::string& text, Claims& c)
    {
        std::int64_t version = 0;
        bool haveI = false, haveX = false;
        size_t pos = 0;
        while (pos < text.size())
        {
            auto end = text.find ('\n', pos);
            if (end == std::string::npos)
                end = text.size();
            const auto line = text.substr (pos, end - pos);
            pos = end + 1;
            const auto eq = line.find ('=');
            if (eq == std::string::npos || eq != 1)
                continue;   // unknown or empty line: ignore (newer servers may add keys)
            const auto key = line[0];
            const auto value = line.substr (2);
            switch (key)
            {
                case 'v': if (! parseInt (value, version)) return false; break;
                case 'p': c.product = value; break;
                case 'm': c.machine = value; break;
                case 'u': c.user = value; break;
                case 'e': c.email = value; break;
                case 't': c.tier = value; break;
                case 'i': if (! parseInt (value, c.issuedAt)) return false; haveI = true; break;
                case 'x': if (! parseInt (value, c.expiresAt)) return false; haveX = true; break;
                case 'r': if (! parseInt (value, c.refreshAfter)) return false; break;
                default: break;
            }
        }
        c.version = (int) version;
        return version == 1 && haveI && haveX && ! c.product.empty() && ! c.machine.empty();
    }
}

//==============================================================================
void sha512 (const std::uint8_t* data, std::size_t size, std::uint8_t out[64])
{
    std::uint64_t h[8] = { 0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL, 0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,
                           0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL, 0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL };
    std::size_t done = 0;
    for (; size - done >= 128; done += 128)
        sha512Block (h, data + done);

    std::uint8_t tail[256] = {};
    const auto rest = size - done;
    if (rest > 0)
        std::memcpy (tail, data + done, rest);
    tail[rest] = 0x80;
    const std::size_t tailLen = rest < 112 ? 128 : 256;
    const std::uint64_t bits = (std::uint64_t) size * 8;
    for (int i = 0; i < 8; ++i)
        tail[tailLen - 1 - i] = (std::uint8_t) (bits >> (8 * i));
    for (std::size_t off = 0; off < tailLen; off += 128)
        sha512Block (h, tail + off);

    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 8; ++j)
            out[i * 8 + j] = (std::uint8_t) (h[i] >> (56 - 8 * j));
}

bool ed25519Verify (const std::uint8_t signature[64], const std::uint8_t publicKey[32],
                    const std::uint8_t* message, std::size_t size)
{
    // RFC 8032: k = SHA-512(R || A || M) mod L, then check [S]B = R + [k]A.
    std::vector<std::uint8_t> buf (64 + size);
    std::memcpy (buf.data(), signature, 32);
    std::memcpy (buf.data() + 32, publicKey, 32);
    if (size > 0)
        std::memcpy (buf.data() + 64, message, size);
    std::uint8_t hash[64], hram[32];
    sha512 (buf.data(), buf.size(), hash);
    crypto_eddsa_reduce (hram, hash);
    return crypto_eddsa_check_equation (signature, publicKey, hram) == 0;
}

std::string base64UrlDecode (const std::string& in)
{
    std::string out;
    out.reserve (in.size() * 3 / 4);
    std::uint32_t acc = 0;
    int bits = 0;
    for (auto ch : in)
    {
        if (ch == '=')
            break;
        const auto v = b64Value (ch);
        if (v < 0)
            return {};
        acc = (acc << 6) | (std::uint32_t) v;
        bits += 6;
        if (bits >= 8)
        {
            bits -= 8;
            out.push_back ((char) ((acc >> bits) & 0xff));
        }
    }
    if (bits >= 6 || (acc & ((1u << bits) - 1u)) != 0)
        return {};   // canonical encoding only: one licence has exactly one spelling
    return out;
}

bool verify (const std::string& licence, Claims& out)
{
    out = {};
    if (licence.size() > 4096)
        return false;
    const auto dot = licence.find ('.');
    if (dot == std::string::npos)
        return false;
    const auto payload = base64UrlDecode (licence.substr (0, dot));
    const auto sig = base64UrlDecode (licence.substr (dot + 1));
    if (payload.empty() || sig.size() != 64)
        return false;

    bool signedByUs = false;
    for (const auto& masked : maskedKeys)
    {
        std::uint8_t key[32];
        for (int i = 0; i < 32; ++i)
            key[i] = (std::uint8_t) (masked[i] ^ keyMask[i]);
        if (ed25519Verify (reinterpret_cast<const std::uint8_t*> (sig.data()), key,
                           reinterpret_cast<const std::uint8_t*> (payload.data()), payload.size()))
        {
            signedByUs = true;
            break;
        }
    }
    if (! signedByUs)
        return false;

    Claims c;
    if (! parsePayload (payload, c))
        return false;
    out = c;
    return true;
}

bool isUsable (const std::string& licence, const std::string& product, const std::string& machine,
               std::int64_t nowSeconds, Claims& out)
{
    if (! verify (licence, out))
        return false;
    constexpr std::int64_t clockSlack = 24 * 60 * 60;   // time zones and slightly wrong clocks
    return out.product == product
        && out.machine == machine
        && nowSeconds <= out.expiresAt
        && nowSeconds >= out.issuedAt - clockSlack;
}
} // namespace rba::licence
