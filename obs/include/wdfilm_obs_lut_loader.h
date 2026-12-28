/*
 * Copyright (C) 2026 Werewolf Dynamics
 *
 * This file is part of wdfilm-obs (standalone OBS Studio video effect filter).
 * Licensed under the GNU General Public License, version 2 or later (GPL-2.0-or-later).
 * See obs/LICENSE for full license text.
 */
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace wdfilm_obs {

struct ObsStockEntry {
    std::string id;
    std::string display_name;
    std::string category;
    bool is_monochrome = false;
    float halation_color[3] = { 1.0f, 0.28f, 0.05f };
    float default_halation_strength = 0.20f;
    float default_halation_threshold = 0.85f;
    float default_grain_amount = 0.35f;
    float default_vignette = 0.0f;
    int default_grain_format = 1; // 0=16mm, 1=35mm, 2=6x7
};

struct ObsLoadedLut {
    uint32_t size = 0;
    // Packed RGBA16Float (4 x uint16_t per texel, R fastest, G middle, B slowest) in linear sRGB.
    std::vector<uint16_t> rgba16f;
    float domain_min[3] = { 0.0f, 0.0f, 0.0f };
    float domain_max[3] = { 1.0f, 1.0f, 1.0f };
};

// Parses data/stocks/manifest.tsv (id\tdisplay_name\tcategory\tis_monochrome\thal_r\thal_g\thal_b).
bool loadStockManifest(const std::string& manifest_path_utf8,
                       std::vector<ObsStockEntry>& out_stocks,
                       std::string& out_error);

// Loads either an OBS 512x512 8-bit/16-bit PNG LUT (8x8 grid of 64x64 slices, sRGB)
// or a standard Adobe .cube 3D LUT (LUT_3D_SIZE N in [2..128], optional DOMAIN_MIN/MAX)
// into a linear-sRGB RGBA16F 3D volume texture payload ready for gs_voltexture_create().
bool loadLutFromFile(const std::string& lut_path_utf8,
                     ObsLoadedLut& out_lut,
                     std::string& out_error);

// Energy-preserving optical warmth (Y/B) and tint (G/M) linear RGB gain multipliers.
void computeOpticalWbGain(float warmth, float tint, float out_rgb[3]);

} // namespace wdfilm_obs
