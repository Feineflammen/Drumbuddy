#include "core/wav.h"
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace drumbuddy {
namespace {
[[noreturn]] void bad(const char* message) { throw std::runtime_error(message); }
std::uint32_t u32(const std::uint8_t* p) { return p[0] | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) | (std::uint32_t(p[3]) << 24); }
unsigned u16(const std::uint8_t* p) { return p[0] | (unsigned(p[1]) << 8); }
bool tag(const std::uint8_t* p, const char* s) { return std::memcmp(p, s, 4) == 0; }
std::uint32_t rotr(std::uint32_t x, unsigned n) { return (x >> n) | (x << (32 - n)); }
}
std::vector<std::uint8_t> readFile(const std::filesystem::path& path, std::uint64_t maxBytes) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("Datei fehlt oder nicht lesbar: " + path.u8string());
    const auto n = file.tellg();
    if (n < 0 || static_cast<std::uint64_t>(n) > maxBytes) bad("Datei zu gross");
    std::vector<std::uint8_t> b(static_cast<std::size_t>(n)); file.seekg(0);
    if (!b.empty() && !file.read(reinterpret_cast<char*>(b.data()), static_cast<std::streamsize>(b.size()))) bad("Datei unvollstaendig gelesen");
    return b;
}
SampleData decodeWav(const std::vector<std::uint8_t>& b, bool kitProfile) {
    if (b.size() < 12 || !tag(b.data(), "RIFF") || !tag(b.data() + 8, "WAVE")) bad("WAV: RIFF/WAVE erwartet");
    if (std::uint64_t(u32(b.data() + 4)) + 8 != b.size()) bad("WAV: falsche RIFF-Laenge");
    SampleData s; bool fmt = false, data = false; unsigned align = 0; std::size_t start = 0, bytes = 0;
    for (std::size_t p = 12; p < b.size();) {
        if (b.size() - p < 8) bad("WAV: abgeschnittener Chunk");
        auto n = std::size_t(u32(b.data() + p + 4)); const auto* t = b.data() + p; p += 8;
        if (n > b.size() - p || n + (n & 1) > b.size() - p) bad("WAV: Chunklaenge/Pad ungueltig");
        if (tag(t, "fmt ")) {
            if (fmt || data || n < 16) bad("WAV: fmt fehlt, doppelt oder zu spaet"); fmt = true;
            auto code = u16(b.data() + p); s.channels = static_cast<int>(u16(b.data() + p + 2));
            s.sampleRate = u32(b.data() + p + 4); auto rate = u32(b.data() + p + 8);
            align = u16(b.data() + p + 12); s.bits = static_cast<int>(u16(b.data() + p + 14));
            s.floating = code == 3;
            if ((code != 1 && code != 3) || (kitProfile && code != 1) ||
                (s.floating ? s.bits != 32 : s.bits != 16 && s.bits != 24 && s.bits != 32)) bad("WAV: Format nicht unterstuetzt");
            if (s.channels < 1 || s.channels > 2 || s.sampleRate < 8000 || s.sampleRate > 192000 ||
                align != static_cast<unsigned>(s.channels * s.bits / 8) || rate != s.sampleRate * align) bad("WAV: Audioformat/Alignment ungueltig");
            if (n != 16 && (n < 18 || u16(b.data() + p + 16) != n - 18)) bad("WAV: falsche fmt-Erweiterungslaenge");
        } else if (tag(t, "data")) {
            if (!fmt || data || n == 0 || n % align) bad("WAV: data fehlt, doppelt oder unvollstaendig");
            data = true; start = p; bytes = n;
        }
        p += n + (n & 1);
    }
    if (!fmt || !data) bad("WAV: fmt/data fehlt");
    s.pcm.resize(bytes / static_cast<unsigned>(s.bits / 8));
    for (std::size_t i = 0, p = start; i < s.pcm.size(); ++i, p += static_cast<unsigned>(s.bits / 8)) {
        double v;
        if (s.floating) { auto bits = u32(b.data() + p); float f; std::memcpy(&f, &bits, 4); v = f; if (!std::isfinite(v)) bad("WAV: NaN/Infinity"); }
        else {
            std::int64_t n = 0; for (int j = 0; j < s.bits / 8; ++j) n |= std::int64_t(b[p + j]) << (8 * j);
            const std::int64_t sign = std::int64_t(1) << (s.bits - 1); if (n & sign) n -= sign * 2;
            v = static_cast<double>(n) / static_cast<double>(sign);
        }
        s.pcm[i] = static_cast<float>(v);
    }
    return s;
}
std::string sha256(const std::vector<std::uint8_t>& bytes) {
    constexpr std::array<std::uint32_t,64> k{{
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2}};
    std::array<std::uint32_t,8> h{{0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19}};
    const std::size_t blocks = (bytes.size() + 9 + 63) / 64;
    for (std::size_t block = 0; block < blocks; ++block) {
        std::array<std::uint8_t,64> chunk{};
        for (std::size_t j = 0; j < 64; ++j) {
            auto p = block * 64 + j;
            if (p < bytes.size()) chunk[j] = bytes[p];
            else if (p == bytes.size()) chunk[j] = 0x80;
            if (p >= blocks * 64 - 8) chunk[j] = static_cast<std::uint8_t>((std::uint64_t(bytes.size()) * 8) >> (8 * (blocks * 64 - 1 - p)));
        }
        std::array<std::uint32_t,64> w{};
        for (unsigned i = 0; i < 16; ++i) w[i] = (std::uint32_t(chunk[4*i]) << 24) | (std::uint32_t(chunk[4*i+1]) << 16) | (std::uint32_t(chunk[4*i+2]) << 8) | chunk[4*i+3];
        for (unsigned i = 16; i < 64; ++i) { auto a = w[i-15], b = w[i-2]; w[i] = w[i-16] + (rotr(a,7)^rotr(a,18)^(a>>3)) + w[i-7] + (rotr(b,17)^rotr(b,19)^(b>>10)); }
        auto a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],z=h[7];
        for (unsigned i=0;i<64;++i) { auto t=z+(rotr(e,6)^rotr(e,11)^rotr(e,25))+((e&f)^(~e&g))+k[i]+w[i]; auto u=(rotr(a,2)^rotr(a,13)^rotr(a,22))+((a&b)^(a&c)^(b&c)); z=g;g=f;f=e;e=d+t;d=c;c=b;b=a;a=t+u; }
        h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=z;
    }
    std::string out; constexpr char hex[]="0123456789abcdef";
    for(auto x:h) for(int i=7;i>=0;--i) out+=hex[(x>>(4*i))&15];
    return out;
}
}
