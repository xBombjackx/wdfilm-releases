/*
 * Copyright (C) 2026 Werewolf Dynamics
 *
 * This file is part of wdfilm-obs (standalone OBS Studio video effect filter).
 * Licensed under the GNU General Public License, version 2 or later (GPL-2.0-or-later).
 * See obs/LICENSE for full license text.
 */
#include "wdfilm_obs_lut_loader.h"

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include <stb_image.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <locale>
#include <sstream>

namespace wdfilm_obs {

namespace {

std::filesystem::path utf8Path(const std::string& s) {
    return std::filesystem::path(reinterpret_cast<const char8_t*>(s.c_str()));
}

bool readFileBytes(const std::string& path_utf8, std::vector<uint8_t>& out, std::string& out_error) {
    std::ifstream ifs(utf8Path(path_utf8), std::ios::binary | std::ios::ate);
    if (!ifs) {
        out_error = "Failed to open file: " + path_utf8;
        return false;
    }
    const std::streamoff sz = ifs.tellg();
    if (sz <= 0 || sz > 256ll * 1024ll * 1024ll) {
        out_error = "Invalid or empty file: " + path_utf8;
        return false;
    }
    out.resize(static_cast<size_t>(sz));
    ifs.seekg(0, std::ios::beg);
    if (!ifs.read(reinterpret_cast<char*>(out.data()), sz)) {
        out_error = "Failed to read file: " + path_utf8;
        return false;
    }
    return true;
}

float srgbToLinear(float u) {
    if (!std::isfinite(u)) return 0.0f;
    const float x = std::clamp(u, 0.0f, 1.0f);
    return (x <= 0.04045f) ? (x / 12.92f) : std::pow((x + 0.055f) / 1.055f, 2.4f);
}

// IEEE 754 binary32 -> binary16 (round-to-nearest-even)
uint16_t floatToHalf(float f) {
    if (!std::isfinite(f)) return 0u;
    uint32_t x = 0;
    std::memcpy(&x, &f, sizeof(x));
    const uint32_t sign = (x >> 16) & 0x8000u;
    int32_t exp = static_cast<int32_t>((x >> 23) & 0xFFu) - 127 + 15;
    uint32_t mant = x & 0x007FFFFFu;
    if (exp <= 0) {
        if (exp < -10) return static_cast<uint16_t>(sign);
        mant |= 0x00800000u;
        const uint32_t shift = static_cast<uint32_t>(14 - exp);
        uint32_t sub = mant >> shift;
        const uint32_t rem = mant & ((1u << shift) - 1u);
        const uint32_t half_bit = 1u << (shift - 1u);
        if (rem > half_bit || (rem == half_bit && (sub & 1u))) ++sub;
        return static_cast<uint16_t>(sign | sub);
    }
    if (exp >= 31) {
        return static_cast<uint16_t>(sign | 0x7BFFu); // Clamp to finite max half (65504)
    }
    uint32_t h_mant = mant >> 13;
    const uint32_t rem = mant & 0x1FFFu;
    if (rem > 0x1000u || (rem == 0x1000u && (h_mant & 1u))) {
        ++h_mant;
        if (h_mant == 0x400u) {
            h_mant = 0u;
            ++exp;
            if (exp >= 31) return static_cast<uint16_t>(sign | 0x7BFFu);
        }
    }
    return static_cast<uint16_t>(sign | (static_cast<uint32_t>(exp) << 10) | h_mant);
}

bool endsWithCI(const std::string& s, const char* suffix) {
    const size_t n = std::strlen(suffix);
    if (s.size() < n) return false;
    const size_t off = s.size() - n;
    for (size_t i = 0; i < n; ++i) {
        if (std::tolower(static_cast<unsigned char>(s[off + i])) !=
            std::tolower(static_cast<unsigned char>(suffix[i]))) {
            return false;
        }
    }
    return true;
}

bool parseFloatClassic(const std::string& tok, float& out_val) {
    std::istringstream iss(tok);
    iss.imbue(std::locale::classic());
    float v = 0.0f;
    if (!(iss >> v) || !std::isfinite(v)) return false;
    out_val = v;
    return true;
}

bool loadPngObsLut(const std::vector<uint8_t>& bytes, ObsLoadedLut& out_lut, std::string& out_error) {
    constexpr uint32_t kLutWidth = 64u;
    const int len = static_cast<int>(bytes.size());
    const bool is16 = stbi_is_16_bit_from_memory(bytes.data(), len) != 0;

    int w = 0, h = 0, comp = 0;
    uint16_t* img16 = nullptr;
    unsigned char* img8 = nullptr;
    if (is16) {
        img16 = stbi_load_16_from_memory(bytes.data(), len, &w, &h, &comp, 3);
        if (!img16) {
            out_error = std::string("PNG decode failed: ") + (stbi_failure_reason() ? stbi_failure_reason() : "unknown");
            return false;
        }
    } else {
        img8 = stbi_load_from_memory(bytes.data(), len, &w, &h, &comp, 3);
        if (!img8) {
            out_error = std::string("PNG decode failed: ") + (stbi_failure_reason() ? stbi_failure_reason() : "unknown");
            return false;
        }
    }

    struct StbiGuard {
        void* p;
        ~StbiGuard() { if (p) stbi_image_free(p); }
    } guard{ is16 ? static_cast<void*>(img16) : static_cast<void*>(img8) };

    if (w <= 0 || h <= 0 ||
        (static_cast<uint32_t>(w) % kLutWidth) != 0u ||
        (static_cast<uint32_t>(h) % kLutWidth) != 0u ||
        static_cast<uint64_t>(w) * static_cast<uint64_t>(h) !=
            static_cast<uint64_t>(kLutWidth) * kLutWidth * kLutWidth) {
        out_error = "OBS PNG LUT must be 512x512 (or tiled 64^3 layout), got " +
                    std::to_string(w) + "x" + std::to_string(h);
        return false;
    }

    const uint32_t macro_w = static_cast<uint32_t>(w) / kLutWidth;
    const uint32_t total = kLutWidth * kLutWidth * kLutWidth;
    out_lut = ObsLoadedLut{};
    out_lut.size = kLutWidth;
    out_lut.rgba16f.resize(static_cast<size_t>(total) * 4u);
    const uint16_t one_h = floatToHalf(1.0f);

    for (uint32_t iz = 0; iz < kLutWidth; ++iz) {
        const uint32_t z_x = (iz % macro_w) * kLutWidth;
        const uint32_t z_y = (iz / macro_w) * kLutWidth;
        for (uint32_t iy = 0; iy < kLutWidth; ++iy) {
            const uint32_t py = z_y + iy;
            for (uint32_t ix = 0; ix < kLutWidth; ++ix) {
                const uint32_t px = z_x + ix;
                const size_t src = (static_cast<size_t>(py) * static_cast<uint32_t>(w) + px) * 3u;
                float r = 0.0f, g = 0.0f, b = 0.0f;
                if (is16) {
                    r = static_cast<float>(img16[src + 0u]) / 65535.0f;
                    g = static_cast<float>(img16[src + 1u]) / 65535.0f;
                    b = static_cast<float>(img16[src + 2u]) / 65535.0f;
                } else {
                    r = static_cast<float>(img8[src + 0u]) / 255.0f;
                    g = static_cast<float>(img8[src + 1u]) / 255.0f;
                    b = static_cast<float>(img8[src + 2u]) / 255.0f;
                }
                const size_t dst = ((static_cast<size_t>(iz) * kLutWidth + iy) * kLutWidth + ix) * 4u;
                out_lut.rgba16f[dst + 0u] = floatToHalf(srgbToLinear(r));
                out_lut.rgba16f[dst + 1u] = floatToHalf(srgbToLinear(g));
                out_lut.rgba16f[dst + 2u] = floatToHalf(srgbToLinear(b));
                out_lut.rgba16f[dst + 3u] = one_h;
            }
        }
    }
    return true;
}

bool loadCubeLut(const std::vector<uint8_t>& bytes, ObsLoadedLut& out_lut, std::string& out_error) {
    std::string text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    std::istringstream stream(text);
    stream.imbue(std::locale::classic());

    uint32_t n = 0;
    float dmin[3] = { 0.0f, 0.0f, 0.0f };
    float dmax[3] = { 1.0f, 1.0f, 1.0f };
    std::vector<uint16_t> rgba16f;
    const uint16_t one_h = floatToHalf(1.0f);

    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t pos = line.find_first_not_of(" \t");
        if (pos == std::string::npos || line[pos] == '#') continue;

        std::istringstream ls(line.substr(pos));
        ls.imbue(std::locale::classic());
        std::string head;
        ls >> head;
        if (head.empty()) continue;

        if (head == "TITLE") {
            continue;
        } else if (head == "LUT_3D_SIZE") {
            uint32_t sz = 0;
            if (!(ls >> sz) || sz < 2u || sz > 128u) {
                out_error = "Invalid LUT_3D_SIZE in .cube file (expected 2..128)";
                return false;
            }
            n = sz;
            rgba16f.reserve(static_cast<size_t>(n) * n * n * 4u);
        } else if (head == "LUT_1D_SIZE") {
            out_error = "1D .cube LUTs are not supported; export a 3D .cube LUT";
            return false;
        } else if (head == "DOMAIN_MIN") {
            float a = 0.0f, b = 0.0f, c = 0.0f;
            if (ls >> a >> b >> c && std::isfinite(a) && std::isfinite(b) && std::isfinite(c)) {
                dmin[0] = a; dmin[1] = b; dmin[2] = c;
            }
        } else if (head == "DOMAIN_MAX") {
            float a = 1.0f, b = 1.0f, c = 1.0f;
            if (ls >> a >> b >> c && std::isfinite(a) && std::isfinite(b) && std::isfinite(c)) {
                dmax[0] = a; dmax[1] = b; dmax[2] = c;
            }
        } else {
            float r = 0.0f, g = 0.0f, b = 0.0f;
            if (parseFloatClassic(head, r) && (ls >> g >> b) && std::isfinite(g) && std::isfinite(b)) {
                rgba16f.push_back(floatToHalf(srgbToLinear(r)));
                rgba16f.push_back(floatToHalf(srgbToLinear(g)));
                rgba16f.push_back(floatToHalf(srgbToLinear(b)));
                rgba16f.push_back(one_h);
            }
        }
    }

    if (n < 2u) {
        out_error = "Missing LUT_3D_SIZE in .cube file";
        return false;
    }
    for (int c = 0; c < 3; ++c) {
        if (dmin[c] >= dmax[c]) {
            out_error = "Invalid DOMAIN_MIN >= DOMAIN_MAX in .cube file";
            return false;
        }
    }
    const size_t expected = static_cast<size_t>(n) * n * n * 4u;
    if (rgba16f.size() != expected) {
        out_error = "Truncated or malformed .cube LUT: expected " + std::to_string(expected / 4u) +
                    " entries, got " + std::to_string(rgba16f.size() / 4u);
        return false;
    }

    out_lut = ObsLoadedLut{};
    out_lut.size = n;
    out_lut.rgba16f = std::move(rgba16f);
    for (int c = 0; c < 3; ++c) {
        out_lut.domain_min[c] = dmin[c];
        out_lut.domain_max[c] = dmax[c];
    }
    return true;
}

} // namespace

bool loadStockManifest(const std::string& manifest_path_utf8,
                       std::vector<ObsStockEntry>& out_stocks,
                       std::string& out_error) {
    out_stocks.clear();
    std::vector<uint8_t> bytes;
    if (!readFileBytes(manifest_path_utf8, bytes, out_error)) {
        return false;
    }
    std::string text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;

        std::vector<std::string> cols;
        size_t start = 0;
        while (start <= line.size()) {
            const size_t tab = line.find('\t', start);
            if (tab == std::string::npos) {
                cols.push_back(line.substr(start));
                break;
            }
            cols.push_back(line.substr(start, tab - start));
            start = tab + 1;
        }
        if (cols.size() < 7u || cols[0].empty()) continue;

        ObsStockEntry e{};
        e.id = cols[0];
        e.display_name = cols[1];
        e.category = cols[2];
        e.is_monochrome = (cols[3] == "1" || cols[3] == "true");
        float hr = 1.0f, hg = 0.28f, hb = 0.05f;
        if (parseFloatClassic(cols[4], hr) && parseFloatClassic(cols[5], hg) && parseFloatClassic(cols[6], hb)) {
            e.halation_color[0] = std::max(0.0f, hr);
            e.halation_color[1] = std::max(0.0f, hg);
            e.halation_color[2] = std::max(0.0f, hb);
        }
        out_stocks.push_back(std::move(e));
    }
    if (out_stocks.empty()) {
        out_error = "OBS stock manifest is empty: " + manifest_path_utf8;
        return false;
    }
    return true;
}

bool loadLutFromFile(const std::string& lut_path_utf8,
                     ObsLoadedLut& out_lut,
                     std::string& out_error) {
    std::vector<uint8_t> bytes;
    if (!readFileBytes(lut_path_utf8, bytes, out_error)) {
        return false;
    }
    if (endsWithCI(lut_path_utf8, ".cube")) {
        return loadCubeLut(bytes, out_lut, out_error);
    }
    if (bytes.size() >= 8u) {
        static constexpr uint8_t kPngSig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
        if (std::memcmp(bytes.data(), kPngSig, 8u) == 0) {
            return loadPngObsLut(bytes, out_lut, out_error);
        }
    }
    // Fallback: try parsing as .cube if not a PNG
    return loadCubeLut(bytes, out_lut, out_error);
}

void computeOpticalWbGain(float warmth, float tint, float out_rgb[3]) {
    const float w = std::isfinite(warmth) ? std::clamp(warmth, -1.0f, 1.0f) : 0.0f;
    const float t = std::isfinite(tint) ? std::clamp(tint, -1.0f, 1.0f) : 0.0f;
    const float r = std::exp2(w * 0.45f + t * 0.20f);
    const float g = std::exp2(-t * 0.35f);
    const float b = std::exp2(-w * 0.55f + t * 0.20f);
    const float norm = 3.0f / std::max(1e-5f, r + g + b);
    out_rgb[0] = r * norm;
    out_rgb[1] = g * norm;
    out_rgb[2] = b * norm;
}

} // namespace wdfilm_obs
