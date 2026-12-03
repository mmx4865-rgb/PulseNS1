// Tiny WAV reader/writer for the offline test tool (PCM 16/24/32, float32).
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace wav {

struct Audio {
    int sampleRate = 48000;
    std::vector<std::vector<float>> ch; // [channel][sample]
    size_t frames() const { return ch.empty() ? 0 : ch[0].size(); }
};

inline bool read(const std::string& path, Audio& out, std::string& err) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) { err = "cannot open " + path; return false; }
    std::vector<uint8_t> d;
    uint8_t tmp[65536];
    size_t n;
    while ((n = std::fread(tmp, 1, sizeof tmp, f)) > 0) d.insert(d.end(), tmp, tmp + n);
    std::fclose(f);
    auto u16 = [&](size_t o) { return (uint32_t)d[o] | ((uint32_t)d[o + 1] << 8); };
    auto u32 = [&](size_t o) { return u16(o) | (u16(o + 2) << 16); };
    if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) || std::memcmp(d.data() + 8, "WAVE", 4)) {
        err = "not a WAV file"; return false;
    }
    int fmtTag = 0, chans = 0, bits = 0;
    size_t pos = 12, dataOff = 0, dataLen = 0;
    while (pos + 8 <= d.size()) {
        const uint32_t len = u32(pos + 4);
        if (!std::memcmp(d.data() + pos, "fmt ", 4)) {
            fmtTag = (int)u16(pos + 8);
            chans = (int)u16(pos + 10);
            out.sampleRate = (int)u32(pos + 12);
            bits = (int)u16(pos + 22);
            if (fmtTag == 0xFFFE && len >= 26) fmtTag = (int)u16(pos + 32); // extensible
        } else if (!std::memcmp(d.data() + pos, "data", 4)) {
            dataOff = pos + 8;
            dataLen = std::min<size_t>(len, d.size() - dataOff);
        }
        pos += 8 + len + (len & 1);
    }
    if (!dataOff || chans <= 0) { err = "missing fmt/data chunk"; return false; }
    const int bps = bits / 8;
    const size_t frames = dataLen / (size_t)(bps * chans);
    out.ch.assign(chans, std::vector<float>(frames));
    for (size_t i = 0; i < frames; ++i) {
        for (int c = 0; c < chans; ++c) {
            const size_t o = dataOff + (i * chans + c) * bps;
            float v;
            if (fmtTag == 3 && bits == 32) { std::memcpy(&v, &d[o], 4); }
            else if (bits == 16) v = (int16_t)u16(o) / 32768.0f;
            else if (bits == 24) {
                int32_t s = (int32_t)(d[o] | (d[o + 1] << 8) | (d[o + 2] << 16));
                if (s & 0x800000) s |= ~0xFFFFFF;
                v = s / 8388608.0f;
            } else if (bits == 32) v = (int32_t)u32(o) / 2147483648.0f;
            else { err = "unsupported bit depth"; return false; }
            out.ch[c][i] = v;
        }
    }
    return true;
}

inline bool writeFloat(const std::string& path, const Audio& a) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const uint32_t chans = (uint32_t)a.ch.size(), frames = (uint32_t)a.frames();
    const uint32_t dataLen = frames * chans * 4;
    auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto w16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); w32(36 + dataLen); std::fwrite("WAVE", 1, 4, f);
    std::fwrite("fmt ", 1, 4, f); w32(16); w16(3); w16((uint16_t)chans);
    w32((uint32_t)a.sampleRate); w32((uint32_t)a.sampleRate * chans * 4); w16((uint16_t)(chans * 4)); w16(32);
    std::fwrite("data", 1, 4, f); w32(dataLen);
    for (uint32_t i = 0; i < frames; ++i)
        for (uint32_t c = 0; c < chans; ++c) std::fwrite(&a.ch[c][i], 4, 1, f);
    std::fclose(f);
    return true;
}

} // namespace wav
