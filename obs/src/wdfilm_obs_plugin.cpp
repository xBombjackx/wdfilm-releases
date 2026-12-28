/*
 * Copyright (C) 2026 Werewolf Dynamics
 *
 * This file is part of wdfilm-obs (standalone OBS Studio video effect filter).
 * Licensed under the GNU General Public License, version 2 or later (GPL-2.0-or-later).
 * See obs/LICENSE for full license text.
 */
#include "wdfilm_obs_lut_loader.h"

#include <obs-module.h>
#include <graphics/vec2.h>
#include <graphics/vec3.h>
#include <graphics/vec4.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// Target OBS Studio 30.0+ ABI so a single binary loads across OBS 30.x, 31.x, and 32.x+
// (obs_open_module rejects modules whose major.minor exceeds the host's LIBOBS_API_VER).
static obs_module_t* obs_module_pointer = nullptr;
MODULE_EXPORT void obs_module_set_pointer(obs_module_t* module);
void obs_module_set_pointer(obs_module_t* module) {
    obs_module_pointer = module;
}
obs_module_t* obs_current_module(void) {
    return obs_module_pointer;
}
MODULE_EXPORT uint32_t obs_module_ver(void);
uint32_t obs_module_ver(void) {
    return MAKE_SEMANTIC_VERSION(30, 0, 0);
}
OBS_MODULE_USE_DEFAULT_LOCALE("wdfilm-obs", "en-US")

namespace {

constexpr const char* kSettingStock             = "stock_id";
constexpr const char* kSettingPrevStock         = "_prev_stock_id";
constexpr const char* kSettingCustomLutPath     = "custom_lut_path";
constexpr const char* kSettingLookAmount        = "look_amount";
constexpr const char* kSettingExposure          = "exposure_ev";
constexpr const char* kSettingWarmth            = "warmth";
constexpr const char* kSettingTint              = "tint";
constexpr const char* kSettingHalationStrength  = "halation_strength";
constexpr const char* kSettingHalationThreshold = "halation_threshold";
constexpr const char* kSettingGrainAmount       = "grain_amount";
constexpr const char* kSettingGrainFormat       = "grain_format";
constexpr const char* kSettingGrain24fps        = "grain_24fps";
constexpr const char* kSettingVignette          = "vignette";

constexpr const char* kCustomStockId = "__custom__";

constexpr int64_t kGrainFormat16mm = 0;
constexpr int64_t kGrainFormat35mm = 1;
constexpr int64_t kGrainFormat6x7  = 2;

std::vector<wdfilm_obs::ObsStockEntry> g_stock_catalog;

const wdfilm_obs::ObsStockEntry* findStockEntry(const std::string& id) {
    for (const auto& e : g_stock_catalog) {
        if (e.id == id) return &e;
    }
    return g_stock_catalog.empty() ? nullptr : &g_stock_catalog.front();
}

struct WdFilmFilter {
    obs_source_t* context = nullptr;

    gs_effect_t* effect = nullptr;
    gs_texture_t* lut_tex = nullptr;

    gs_texrender_t* src_render  = nullptr;
    gs_texrender_t* hal_half    = nullptr;
    gs_texrender_t* hal_quarter = nullptr;
    gs_texrender_t* hal_eighth  = nullptr;

    // Cached effect uniform handles
    gs_eparam_t* p_image              = nullptr;
    gs_eparam_t* p_halation_tex       = nullptr;
    gs_eparam_t* p_clut_3d            = nullptr;
    gs_eparam_t* p_clut_scale         = nullptr;
    gs_eparam_t* p_clut_offset        = nullptr;
    gs_eparam_t* p_texel_size         = nullptr;
    gs_eparam_t* p_frame_size         = nullptr;
    gs_eparam_t* p_look_amount        = nullptr;
    gs_eparam_t* p_exposure_gain      = nullptr;
    gs_eparam_t* p_wb_gain            = nullptr;
    gs_eparam_t* p_halation_strength  = nullptr;
    gs_eparam_t* p_halation_threshold = nullptr;
    gs_eparam_t* p_halation_color     = nullptr;
    gs_eparam_t* p_vignette_strength  = nullptr;
    gs_eparam_t* p_grain_amount       = nullptr;
    gs_eparam_t* p_grain_scale        = nullptr;
    gs_eparam_t* p_grain_seed         = nullptr;
    gs_eparam_t* p_grain_chroma       = nullptr;

    // Active loaded LUT key & metadata (reloaded only when stock or custom file path changes)
    std::string loaded_lut_key;
    struct vec3 clut_scale     = { 63.0f / 64.0f, 63.0f / 64.0f, 63.0f / 64.0f };
    struct vec3 clut_offset    = { 0.5f / 64.0f,  0.5f / 64.0f,  0.5f / 64.0f  };
    struct vec3 halation_color = { 1.0f, 0.28f, 0.05f };
    bool is_monochrome = false;

    // Live GPU-only controls (zero CPU rebake or disk I/O on change)
    float look_amount        = 1.0f;
    float exposure_gain      = 1.0f;
    struct vec3 wb_gain      = { 1.0f, 1.0f, 1.0f };
    float halation_strength  = 0.0385f;
    float halation_threshold = 0.8680f;
    float grain_amount       = 0.3300f;
    float grain_scale        = 1.35f;
    bool  grain_24fps        = true;
    float vignette_strength  = 0.0f;

    // Grain cadence state
    float elapsed_sec = 0.0f;
    uint32_t frame_counter = 0;
    float grain_seed = 0.0f;
};

void uploadLoadedLut(WdFilmFilter* f, const wdfilm_obs::ObsLoadedLut& loaded) {
    if (loaded.size < 2u || loaded.rgba16f.empty()) return;

    const uint8_t* ptr = reinterpret_cast<const uint8_t*>(loaded.rgba16f.data());
    obs_enter_graphics();
    gs_texture_t* new_tex = gs_voltexture_create(loaded.size, loaded.size, loaded.size,
                                                 GS_RGBA16F, 1, &ptr, 0);
    if (new_tex) {
        if (f->lut_tex) {
            gs_voltexture_destroy(f->lut_tex);
        }
        f->lut_tex = new_tex;

        const float n_f = static_cast<float>(loaded.size);
        const float nm1 = n_f - 1.0f;
        float sc[3], off[3];
        for (int c = 0; c < 3; ++c) {
            const float span = std::max(1e-5f, loaded.domain_max[c] - loaded.domain_min[c]);
            const float s = (nm1 / span) / n_f;
            sc[c] = s;
            off[c] = (-loaded.domain_min[c] * (nm1 / span) + 0.5f) / n_f;
        }
        vec3_set(&f->clut_scale, sc[0], sc[1], sc[2]);
        vec3_set(&f->clut_offset, off[0], off[1], off[2]);
    } else {
        blog(LOG_ERROR, "[wdfilm-obs] Failed to create %ux%ux%u GS_RGBA16F 3D LUT texture",
             loaded.size, loaded.size, loaded.size);
    }
    obs_leave_graphics();
}

void cacheEffectParams(WdFilmFilter* f) {
    if (!f->effect) return;
    f->p_image              = gs_effect_get_param_by_name(f->effect, "image");
    f->p_halation_tex       = gs_effect_get_param_by_name(f->effect, "halation_tex");
    f->p_clut_3d            = gs_effect_get_param_by_name(f->effect, "clut_3d");
    f->p_clut_scale         = gs_effect_get_param_by_name(f->effect, "clut_scale");
    f->p_clut_offset        = gs_effect_get_param_by_name(f->effect, "clut_offset");
    f->p_texel_size         = gs_effect_get_param_by_name(f->effect, "texel_size");
    f->p_frame_size         = gs_effect_get_param_by_name(f->effect, "frame_size");
    f->p_look_amount        = gs_effect_get_param_by_name(f->effect, "look_amount");
    f->p_exposure_gain      = gs_effect_get_param_by_name(f->effect, "exposure_gain");
    f->p_wb_gain            = gs_effect_get_param_by_name(f->effect, "wb_gain");
    f->p_halation_strength  = gs_effect_get_param_by_name(f->effect, "halation_strength");
    f->p_halation_threshold = gs_effect_get_param_by_name(f->effect, "halation_threshold");
    f->p_halation_color     = gs_effect_get_param_by_name(f->effect, "halation_color");
    f->p_vignette_strength  = gs_effect_get_param_by_name(f->effect, "vignette_strength");
    f->p_grain_amount       = gs_effect_get_param_by_name(f->effect, "grain_amount");
    f->p_grain_scale        = gs_effect_get_param_by_name(f->effect, "grain_scale");
    f->p_grain_seed         = gs_effect_get_param_by_name(f->effect, "grain_seed");
    f->p_grain_chroma       = gs_effect_get_param_by_name(f->effect, "grain_chroma");
}

void ensureHalationTexrenders(WdFilmFilter* f, enum gs_color_format src_format) {
    if (f->src_render && gs_texrender_get_format(f->src_render) != src_format) {
        gs_texrender_destroy(f->src_render);
        f->src_render = nullptr;
    }
    if (!f->src_render)  f->src_render  = gs_texrender_create(src_format, GS_ZS_NONE);
    if (!f->hal_half)    f->hal_half    = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
    if (!f->hal_quarter) f->hal_quarter = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
    if (!f->hal_eighth)  f->hal_eighth  = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
}

void runKawasePass(WdFilmFilter* f,
                   gs_texrender_t* dst_tr,
                   uint32_t dst_w,
                   uint32_t dst_h,
                   gs_texture_t* src_tex,
                   uint32_t src_w,
                   uint32_t src_h,
                   bool src_is_srgb,
                   const char* tech_name) {
    if (!dst_tr || !src_tex) return;
    gs_texrender_reset(dst_tr);
    if (gs_texrender_begin_with_color_space(dst_tr, dst_w, dst_h, GS_CS_SRGB_16F)) {
        struct vec4 clear_color;
        vec4_zero(&clear_color);
        gs_clear(GS_CLEAR_COLOR, &clear_color, 0.0f, 0);
        gs_ortho(0.0f, static_cast<float>(dst_w), 0.0f, static_cast<float>(dst_h), -100.0f, 100.0f);

        gs_blend_state_push();
        gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);

        if (f->p_image) {
            if (src_is_srgb) {
                gs_effect_set_texture_srgb(f->p_image, src_tex);
            } else {
                gs_effect_set_texture(f->p_image, src_tex);
            }
        }
        if (f->p_texel_size) {
            struct vec2 ts = { 1.0f / static_cast<float>(std::max(1u, src_w)),
                               1.0f / static_cast<float>(std::max(1u, src_h)) };
            gs_effect_set_vec2(f->p_texel_size, &ts);
        }
        if (f->p_frame_size) {
            struct vec2 fs = { static_cast<float>(std::max(1u, src_w)),
                               static_cast<float>(std::max(1u, src_h)) };
            gs_effect_set_vec2(f->p_frame_size, &fs);
        }
        if (f->p_exposure_gain)      gs_effect_set_float(f->p_exposure_gain, f->exposure_gain);
        if (f->p_wb_gain)            gs_effect_set_vec3(f->p_wb_gain, &f->wb_gain);
        if (f->p_halation_threshold) gs_effect_set_float(f->p_halation_threshold, f->halation_threshold);
        if (f->p_halation_color)     gs_effect_set_vec3(f->p_halation_color, &f->halation_color);

        while (gs_effect_loop(f->effect, tech_name)) {
            gs_draw_sprite(src_tex, 0, dst_w, dst_h);
        }

        gs_blend_state_pop();
        gs_texrender_end(dst_tr);
    }
}

void bindCommonFilmUniforms(WdFilmFilter* f, uint32_t cx, uint32_t cy) {
    if (f->p_clut_3d)            gs_effect_set_texture(f->p_clut_3d, f->lut_tex);
    if (f->p_clut_scale)         gs_effect_set_vec3(f->p_clut_scale, &f->clut_scale);
    if (f->p_clut_offset)        gs_effect_set_vec3(f->p_clut_offset, &f->clut_offset);
    if (f->p_look_amount)        gs_effect_set_float(f->p_look_amount, f->look_amount);
    if (f->p_exposure_gain)      gs_effect_set_float(f->p_exposure_gain, f->exposure_gain);
    if (f->p_wb_gain)            gs_effect_set_vec3(f->p_wb_gain, &f->wb_gain);
    if (f->p_halation_strength)  gs_effect_set_float(f->p_halation_strength, f->halation_strength);
    if (f->p_vignette_strength)  gs_effect_set_float(f->p_vignette_strength, f->vignette_strength);
    if (f->p_grain_amount)       gs_effect_set_float(f->p_grain_amount, f->grain_amount);
    if (f->p_grain_scale)        gs_effect_set_float(f->p_grain_scale, f->grain_scale);
    if (f->p_grain_seed)         gs_effect_set_float(f->p_grain_seed, f->grain_seed);
    if (f->p_grain_chroma)       gs_effect_set_float(f->p_grain_chroma, f->is_monochrome ? 0.0f : 0.25f);
    if (f->p_frame_size) {
        struct vec2 fs = { static_cast<float>(std::max(1u, cx)),
                           static_cast<float>(std::max(1u, cy)) };
        gs_effect_set_vec2(f->p_frame_size, &fs);
    }
}

const char* wdfilm_filter_get_name(void* unused) {
    UNUSED_PARAMETER(unused);
    return obs_module_text("FilterName");
}

void wdfilm_filter_defaults(obs_data_t* settings) {
    obs_data_set_default_string(settings, kSettingStock, "portrait_400");
    obs_data_set_default_string(settings, kSettingPrevStock, "portrait_400");
    obs_data_set_default_string(settings, kSettingCustomLutPath, "");
    obs_data_set_default_double(settings, kSettingLookAmount, 1.0);
    obs_data_set_default_double(settings, kSettingExposure, 0.0);
    obs_data_set_default_double(settings, kSettingWarmth, 0.0);
    obs_data_set_default_double(settings, kSettingTint, 0.0);
    obs_data_set_default_double(settings, kSettingHalationStrength, 0.0385);
    obs_data_set_default_double(settings, kSettingHalationThreshold, 0.8680);
    obs_data_set_default_double(settings, kSettingGrainAmount, 0.3300);
    obs_data_set_default_int(settings, kSettingGrainFormat, kGrainFormat35mm);
    obs_data_set_default_bool(settings, kSettingGrain24fps, true);
    obs_data_set_default_double(settings, kSettingVignette, 0.0);
}

bool onStockChanged(obs_properties_t* props, obs_property_t* property, obs_data_t* settings) {
    UNUSED_PARAMETER(property);
    const char* stock_cstr = obs_data_get_string(settings, kSettingStock);
    const std::string stock = (stock_cstr && stock_cstr[0] != '\0') ? stock_cstr : "portrait_400";
    const bool is_custom = (stock == kCustomStockId);
    obs_property_t* p_path = obs_properties_get(props, kSettingCustomLutPath);
    if (p_path) {
        obs_property_set_visible(p_path, is_custom);
    }
    const char* prev_cstr = obs_data_get_string(settings, kSettingPrevStock);
    if (settings && !obs_data_has_user_value(settings, kSettingPrevStock)) {
        obs_data_set_string(settings, kSettingPrevStock, stock.c_str());
        return true;
    }
    const std::string prev = prev_cstr ? prev_cstr : "";
    if (stock != prev) {
        if (!is_custom) {
            if (const auto* entry = findStockEntry(stock)) {
                if (entry->id == stock) {
                    obs_data_set_double(settings, kSettingHalationStrength, entry->default_halation_strength);
                    obs_data_set_double(settings, kSettingHalationThreshold, entry->default_halation_threshold);
                    obs_data_set_double(settings, kSettingGrainAmount, entry->default_grain_amount);
                    obs_data_set_double(settings, kSettingVignette, entry->default_vignette);
                    obs_data_set_int(settings, kSettingGrainFormat, entry->default_grain_format);
                }
            }
        }
        obs_data_set_string(settings, kSettingPrevStock, stock.c_str());
    }
    return true;
}

obs_properties_t* wdfilm_filter_properties(void* data) {
    bool initial_is_custom = false;
    if (data != nullptr) {
        auto* f = static_cast<WdFilmFilter*>(data);
        if (f->context != nullptr) {
            obs_data_t* cur_settings = obs_source_get_settings(f->context);
            if (cur_settings != nullptr) {
                const char* cur_stock = obs_data_get_string(cur_settings, kSettingStock);
                initial_is_custom = (cur_stock != nullptr && std::strcmp(cur_stock, kCustomStockId) == 0);
                obs_data_release(cur_settings);
            }
        }
    }

    obs_properties_t* props = obs_properties_create();

    obs_property_t* stock_list = obs_properties_add_list(
        props, kSettingStock, obs_module_text("Stock"),
        OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
    static const char* kCatOrder[] = { "Color Negative", "Slide", "Cinema", "Black & White", "Vintage & Lo-Fi" };
    for (const char* cat : kCatOrder) {
        for (const auto& stock : g_stock_catalog) {
            if (stock.category != cat) continue;
            std::string label = "[" + stock.category + "] " + stock.display_name;
            obs_property_list_add_string(stock_list, label.c_str(), stock.id.c_str());
        }
    }
    for (const auto& stock : g_stock_catalog) {
        bool known = false;
        for (const char* cat : kCatOrder) {
            if (stock.category == cat) { known = true; break; }
        }
        if (!known) {
            std::string label = "[" + stock.category + "] " + stock.display_name;
            obs_property_list_add_string(stock_list, label.c_str(), stock.id.c_str());
        }
    }
    obs_property_list_add_string(stock_list, obs_module_text("CustomLutOption"), kCustomStockId);
    obs_property_set_modified_callback(stock_list, onStockChanged);

    char* stocks_dir = obs_module_file("stocks");
    obs_property_t* p_path = obs_properties_add_path(
        props, kSettingCustomLutPath, obs_module_text("CustomLutPath"),
        OBS_PATH_FILE,
        "LUT Files (*.png *.cube);;OBS 512x512 PNG (*.png);;3D Cube LUT (*.cube)",
        stocks_dir ? stocks_dir : "");
    bfree(stocks_dir);
    if (p_path) {
        obs_property_set_visible(p_path, initial_is_custom);
    }

    obs_properties_add_float_slider(props, kSettingLookAmount, obs_module_text("LookAmount"), 0.0, 1.0, 0.01);
    obs_properties_add_float_slider(props, kSettingExposure, obs_module_text("Exposure"), -3.0, 3.0, 0.05);
    obs_properties_add_float_slider(props, kSettingWarmth, obs_module_text("Warmth"), -1.0, 1.0, 0.02);
    obs_properties_add_float_slider(props, kSettingTint, obs_module_text("Tint"), -1.0, 1.0, 0.02);

    obs_properties_add_float_slider(props, kSettingHalationStrength, obs_module_text("HalationStrength"), 0.0, 2.0, 0.02);
    obs_properties_add_float_slider(props, kSettingHalationThreshold, obs_module_text("HalationThreshold"), 0.30, 1.50, 0.02);

    obs_properties_add_float_slider(props, kSettingGrainAmount, obs_module_text("GrainAmount"), 0.0, 2.0, 0.02);
    obs_property_t* fmt_list = obs_properties_add_list(
        props, kSettingGrainFormat, obs_module_text("GrainFormat"),
        OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(fmt_list, obs_module_text("GrainFormat16mm"), kGrainFormat16mm);
    obs_property_list_add_int(fmt_list, obs_module_text("GrainFormat35mm"), kGrainFormat35mm);
    obs_property_list_add_int(fmt_list, obs_module_text("GrainFormat6x7"),  kGrainFormat6x7);

    obs_property_t* g24 = obs_properties_add_bool(props, kSettingGrain24fps, obs_module_text("Grain24fps"));
    obs_property_set_long_description(g24, obs_module_text("Grain24fpsDesc"));

    obs_properties_add_float_slider(props, kSettingVignette, obs_module_text("Vignette"), 0.0, 1.5, 0.02);

    return props;
}

void wdfilm_filter_update(void* data, obs_data_t* settings) {
    auto* f = static_cast<WdFilmFilter*>(data);
    if (!f) return;

    const char* stock_cstr = obs_data_get_string(settings, kSettingStock);
    const std::string stock_id = (stock_cstr && stock_cstr[0] != '\0') ? stock_cstr : "portrait_400";
    if (settings && !obs_data_has_user_value(settings, kSettingPrevStock)) {
        obs_data_set_string(settings, kSettingPrevStock, stock_id.c_str());
    }
    const char* custom_cstr = obs_data_get_string(settings, kSettingCustomLutPath);
    const std::string custom_path = (custom_cstr && custom_cstr[0] != '\0') ? custom_cstr : "";

    f->look_amount = static_cast<float>(obs_data_get_double(settings, kSettingLookAmount));
    const float ev = std::clamp(static_cast<float>(obs_data_get_double(settings, kSettingExposure)), -3.0f, 3.0f);
    f->exposure_gain = std::exp2(ev);

    float wb[3] = { 1.0f, 1.0f, 1.0f };
    wdfilm_obs::computeOpticalWbGain(
        static_cast<float>(obs_data_get_double(settings, kSettingWarmth)),
        static_cast<float>(obs_data_get_double(settings, kSettingTint)),
        wb);
    vec3_set(&f->wb_gain, wb[0], wb[1], wb[2]);

    f->halation_strength  = static_cast<float>(obs_data_get_double(settings, kSettingHalationStrength));
    f->halation_threshold = static_cast<float>(obs_data_get_double(settings, kSettingHalationThreshold));
    f->grain_amount       = static_cast<float>(obs_data_get_double(settings, kSettingGrainAmount));
    f->grain_24fps        = obs_data_get_bool(settings, kSettingGrain24fps);
    f->vignette_strength  = static_cast<float>(obs_data_get_double(settings, kSettingVignette));

    const int64_t fmt = obs_data_get_int(settings, kSettingGrainFormat);
    if (fmt == kGrainFormat16mm) {
        f->grain_scale = 2.20f;
    } else if (fmt == kGrainFormat6x7) {
        f->grain_scale = 0.85f;
    } else {
        f->grain_scale = 1.35f;
    }

    const bool is_custom = (stock_id == kCustomStockId);
    const std::string lut_key = is_custom ? ("custom:" + custom_path) : ("stock:" + stock_id);
    if (lut_key == f->loaded_lut_key && f->lut_tex != nullptr) {
        return;
    }

    std::string lut_file_path;
    if (is_custom) {
        lut_file_path = custom_path;
        f->is_monochrome = false;
        vec3_set(&f->halation_color, 1.0f, 0.28f, 0.05f);
    } else {
        const auto* entry = findStockEntry(stock_id);
        const std::string rel = "stocks/" + (entry ? entry->id : stock_id) + ".png";
        char* resolved = obs_module_file(rel.c_str());
        if (resolved) {
            lut_file_path = resolved;
            bfree(resolved);
        }
        if (entry) {
            f->is_monochrome = entry->is_monochrome;
            vec3_set(&f->halation_color, entry->halation_color[0], entry->halation_color[1], entry->halation_color[2]);
        }
    }

    if (lut_file_path.empty()) {
        return;
    }

    wdfilm_obs::ObsLoadedLut loaded{};
    std::string err;
    if (wdfilm_obs::loadLutFromFile(lut_file_path, loaded, err)) {
        uploadLoadedLut(f, loaded);
        f->loaded_lut_key = lut_key;
    } else {
        blog(LOG_ERROR, "[wdfilm-obs] Failed to load LUT '%s': %s", lut_file_path.c_str(), err.c_str());
    }
}

void* wdfilm_filter_create(obs_data_t* settings, obs_source_t* context) {
    auto* f = new WdFilmFilter();
    f->context = context;

    char* effect_path = obs_module_file("wdfilm.effect");
    if (effect_path) {
        char* err_str = nullptr;
        obs_enter_graphics();
        f->effect = gs_effect_create_from_file(effect_path, &err_str);
        if (f->effect) {
            cacheEffectParams(f);
        }
        obs_leave_graphics();

        if (!f->effect) {
            blog(LOG_ERROR, "[wdfilm-obs] Failed to load wdfilm.effect from '%s': %s",
                 effect_path, err_str ? err_str : "(unknown error)");
        }
        bfree(err_str);
        bfree(effect_path);
    } else {
        blog(LOG_ERROR, "[wdfilm-obs] Could not locate wdfilm.effect in plugin data folder");
    }

    if (settings && !obs_data_has_user_value(settings, kSettingPrevStock)) {
        const char* stock_cstr = obs_data_get_string(settings, kSettingStock);
        const std::string stock_id = (stock_cstr && stock_cstr[0] != '\0') ? stock_cstr : "portrait_400";
        obs_data_set_string(settings, kSettingPrevStock, stock_id.c_str());
    }
    wdfilm_filter_update(f, settings);
    return f;
}

void wdfilm_filter_destroy(void* data) {
    auto* f = static_cast<WdFilmFilter*>(data);
    if (!f) return;

    obs_enter_graphics();
    if (f->effect)      gs_effect_destroy(f->effect);
    if (f->lut_tex)     gs_voltexture_destroy(f->lut_tex);
    if (f->src_render)  gs_texrender_destroy(f->src_render);
    if (f->hal_half)    gs_texrender_destroy(f->hal_half);
    if (f->hal_quarter) gs_texrender_destroy(f->hal_quarter);
    if (f->hal_eighth)  gs_texrender_destroy(f->hal_eighth);
    obs_leave_graphics();

    delete f;
}

void wdfilm_filter_tick(void* data, float seconds) {
    auto* f = static_cast<WdFilmFilter*>(data);
    if (!f) return;

    f->elapsed_sec += std::max(0.0f, seconds);
    if (f->elapsed_sec > 100000.0f) {
        f->elapsed_sec = std::fmod(f->elapsed_sec, 1000.0f);
    }

    if (f->grain_24fps) {
        f->grain_seed = std::fmod(std::floor(f->elapsed_sec * 24.0f), 4096.0f);
    } else {
        f->frame_counter = (f->frame_counter + 1u) & 4095u;
        f->grain_seed = static_cast<float>(f->frame_counter);
    }
}

void wdfilm_filter_render(void* data, gs_effect_t* unused_effect) {
    UNUSED_PARAMETER(unused_effect);
    auto* f = static_cast<WdFilmFilter*>(data);
    if (!f || !f->effect || !f->lut_tex) {
        if (f && f->context) obs_source_skip_video_filter(f->context);
        return;
    }

    obs_source_t* target = obs_filter_get_target(f->context);
    obs_source_t* parent = obs_filter_get_parent(f->context);
    if (!target || !parent) {
        obs_source_skip_video_filter(f->context);
        return;
    }

    const enum gs_color_space preferred_spaces[] = {
        GS_CS_SRGB,
        GS_CS_SRGB_16F,
        GS_CS_709_EXTENDED,
    };
    const enum gs_color_space source_space = obs_source_get_color_space(
        target, OBS_COUNTOF(preferred_spaces), preferred_spaces);
    if (source_space == GS_CS_709_EXTENDED) {
        obs_source_skip_video_filter(f->context);
        return;
    }

    const uint32_t cx = obs_source_get_base_width(target);
    const uint32_t cy = obs_source_get_base_height(target);
    if (cx == 0u || cy == 0u) {
        obs_source_skip_video_filter(f->context);
        return;
    }

    // Fast path: Halation disabled -> single-pass filter draw via libobs filter_texrender.
    // Always pass OBS_NO_DIRECT_RENDERING so straight-alpha sources (e.g., transparent PNGs)
    // are premultiplied and linear-sRGB framebuffer state is active before DrawFilmDirect.
    if (f->halation_strength <= 0.0001f) {
        const enum gs_color_format format = gs_get_format_from_space(source_space);
        if (obs_source_process_filter_begin_with_color_space(
                f->context, format, source_space, OBS_NO_DIRECT_RENDERING)) {
            bindCommonFilmUniforms(f, cx, cy);

            gs_blend_state_push();
            gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);

            obs_source_process_filter_tech_end(f->context, f->effect, 0, 0, "DrawFilmDirect");

            gs_blend_state_pop();
        }
        return;
    }

    // Multi-pass path: 1/4-res Dual-Kawase linear Halation injected before 3D LUT
    const enum gs_color_format src_format = gs_get_format_from_space(source_space);
    ensureHalationTexrenders(f, src_format);
    if (!f->src_render || !f->hal_half || !f->hal_quarter || !f->hal_eighth) {
        obs_source_skip_video_filter(f->context);
        return;
    }

    // 1. Capture upstream source/filter chain in its native color space
    gs_texrender_reset(f->src_render);
    if (!gs_texrender_begin_with_color_space(f->src_render, cx, cy, source_space)) {
        obs_source_skip_video_filter(f->context);
        return;
    }
    {
        struct vec4 clear_color;
        vec4_zero(&clear_color);
        gs_clear(GS_CLEAR_COLOR, &clear_color, 0.0f, 0);
        gs_ortho(0.0f, static_cast<float>(cx), 0.0f, static_cast<float>(cy), -100.0f, 100.0f);

        gs_blend_state_push();
        gs_blend_function_separate(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA,
                                   GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);

        const uint32_t parent_flags = obs_source_get_output_flags(parent);
        const bool custom_draw = (parent_flags & OBS_SOURCE_CUSTOM_DRAW) != 0;
        const bool async       = (parent_flags & OBS_SOURCE_ASYNC) != 0;
        if (target == parent && !custom_draw && !async) {
            obs_source_default_render(target);
        } else {
            obs_source_video_render(target);
        }

        gs_blend_state_pop();
        gs_texrender_end(f->src_render);
    }

    gs_texture_t* src_tex = gs_texrender_get_texture(f->src_render);
    if (!src_tex) {
        obs_source_skip_video_filter(f->context);
        return;
    }

    // 2. Dual-Kawase 1/2 -> 1/4 -> 1/8 -> 1/4 linear halation scatter
    const uint32_t w2 = std::max(1u, cx / 2u), h2 = std::max(1u, cy / 2u);
    const uint32_t w4 = std::max(1u, cx / 4u), h4 = std::max(1u, cy / 4u);
    const uint32_t w8 = std::max(1u, cx / 8u), h8 = std::max(1u, cy / 8u);

    runKawasePass(f, f->hal_half,    w2, h2, src_tex, cx, cy, true,  "HalationThresholdDown");
    gs_texture_t* half_tex = gs_texrender_get_texture(f->hal_half);
    runKawasePass(f, f->hal_quarter, w4, h4, half_tex, w2, h2, false, "KawaseDown");
    gs_texture_t* quarter_tex = gs_texrender_get_texture(f->hal_quarter);
    runKawasePass(f, f->hal_eighth,  w8, h8, quarter_tex, w4, h4, false, "KawaseDown");
    gs_texture_t* eighth_tex = gs_texrender_get_texture(f->hal_eighth);
    runKawasePass(f, f->hal_quarter, w4, h4, eighth_tex, w8, h8, false, "KawaseUp");
    gs_texture_t* hal_tex = gs_texrender_get_texture(f->hal_quarter);

    // 3. Final composite directly to OBS output target with hardware linear->sRGB framebuffer write
    const bool prev_srgb = gs_set_linear_srgb(true);
    const bool prev_fb_srgb = gs_framebuffer_srgb_enabled();
    gs_enable_framebuffer_srgb(true);

    gs_blend_state_push();
    gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);

    if (f->p_image) gs_effect_set_texture_srgb(f->p_image, src_tex);
    const char* final_tech = "DrawFilmDirect";
    if (hal_tex) {
        if (f->p_halation_tex) gs_effect_set_texture(f->p_halation_tex, hal_tex);
        final_tech = "DrawFilmWithHalation";
    }
    bindCommonFilmUniforms(f, cx, cy);

    while (gs_effect_loop(f->effect, final_tech)) {
        gs_draw_sprite(src_tex, 0, cx, cy);
    }

    gs_blend_state_pop();
    gs_enable_framebuffer_srgb(prev_fb_srgb);
    gs_set_linear_srgb(prev_srgb);
}

enum gs_color_space wdfilm_filter_get_color_space(void* data,
                                                  size_t count,
                                                  const enum gs_color_space* preferred_spaces) {
    UNUSED_PARAMETER(count);
    UNUSED_PARAMETER(preferred_spaces);
    auto* f = static_cast<WdFilmFilter*>(data);
    if (!f || !f->context) return GS_CS_SRGB;

    obs_source_t* target = obs_filter_get_target(f->context);
    if (!target) return GS_CS_SRGB;

    const enum gs_color_space potential_spaces[] = {
        GS_CS_SRGB,
        GS_CS_SRGB_16F,
        GS_CS_709_EXTENDED,
    };
    return obs_source_get_color_space(target, OBS_COUNTOF(potential_spaces), potential_spaces);
}

struct obs_source_info g_wdfilm_filter_info{};

} // namespace

bool obs_module_load(void) {
    char* manifest_path = obs_module_file("stocks/manifest.tsv");
    if (manifest_path) {
        std::string err;
        if (!wdfilm_obs::loadStockManifest(manifest_path, g_stock_catalog, err)) {
            blog(LOG_WARNING, "[wdfilm-obs] Could not load stock manifest '%s': %s", manifest_path, err.c_str());
        }
        bfree(manifest_path);
    } else {
        blog(LOG_WARNING, "[wdfilm-obs] stocks/manifest.tsv not found in plugin data folder");
    }

    g_wdfilm_filter_info = {};
    g_wdfilm_filter_info.id                    = "wdfilm_obs_filter";
    g_wdfilm_filter_info.type                  = OBS_SOURCE_TYPE_FILTER;
    g_wdfilm_filter_info.output_flags          = OBS_SOURCE_VIDEO | OBS_SOURCE_SRGB;
    g_wdfilm_filter_info.get_name              = wdfilm_filter_get_name;
    g_wdfilm_filter_info.create                = wdfilm_filter_create;
    g_wdfilm_filter_info.destroy               = wdfilm_filter_destroy;
    g_wdfilm_filter_info.update                = wdfilm_filter_update;
    g_wdfilm_filter_info.get_defaults          = wdfilm_filter_defaults;
    g_wdfilm_filter_info.get_properties        = wdfilm_filter_properties;
    g_wdfilm_filter_info.video_tick            = wdfilm_filter_tick;
    g_wdfilm_filter_info.video_render          = wdfilm_filter_render;
    g_wdfilm_filter_info.video_get_color_space = wdfilm_filter_get_color_space;

    const size_t reg_size = offsetof(struct obs_source_info, video_get_color_space) +
                            sizeof(g_wdfilm_filter_info.video_get_color_space);
    obs_register_source_s(&g_wdfilm_filter_info, reg_size);
    blog(LOG_INFO, "[wdfilm-obs] Loaded standalone GPLv2 WD Film GPU filter (%zu pre-baked stocks)",
         g_stock_catalog.size());
    return true;
}

void obs_module_unload(void) {
    g_stock_catalog.clear();
    blog(LOG_INFO, "[wdfilm-obs] Unloaded WD Film GPU filter");
}
