/* fm_image.cpp - load a picture the player chose (PNG, JPEG or WebP) for the
 * VR cabinet, with the runtime's own decoder (texture_image_decode: stb_image
 * and libwebp). Used for the marquee (POP topper) image picked in the launcher
 * (2026-11-22). The picture never leaves the player's PC. */
#include "texture_image_decode.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

extern "C" int fm_image_load_fit(const char *path, float aspect, int max_w,
                                 uint8_t **out, int *out_w, int *out_h);

/* Decode, crop the middle to width:height = aspect (0: keep the picture's
 * shape), shrink to at most max_w wide by averaging, and return RGBA rows
 * bottom first (OpenGL's order) in a malloc'd buffer. Returns 1 on success. */
int fm_image_load_fit(const char *path, float aspect, int max_w,
                      uint8_t **out, int *out_w, int *out_h) {
    *out = nullptr; *out_w = *out_h = 0;
    if (!path || !*path || max_w < 1) return 0;
    std::error_code ec;
    std::filesystem::path p = std::filesystem::u8path(path);
    uintmax_t size = std::filesystem::file_size(p, ec);
    if (ec || size == 0 || size > TEXTURE_IMAGE_MAX_ENCODED_BYTES) {
        std::fprintf(stdout, "[fm_vr] marquee image: cannot read %s\n", path);
        return 0;
    }
    std::ifstream f(p, std::ios::binary);
    std::vector<uint8_t> enc((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    DecodedTextureImage img;
    std::string err;
    if (!texture_image_decode(enc.data(), enc.size(), TEXTURE_IMAGE_DEFAULT_DECODED_BUDGET, img, err)) {
        std::fprintf(stdout, "[fm_vr] marquee image: %s (%s)\n", err.c_str(), path);
        return 0;
    }
    /* the crop */
    uint32_t cx = 0, cy = 0, cw = img.width, ch = img.height;
    if (aspect > 0.0f) {
        if ((float)cw / (float)ch > aspect) {
            uint32_t w = (uint32_t)((float)ch * aspect + 0.5f);
            if (w < 1) w = 1;
            cx = (cw - w) / 2; cw = w;
        } else {
            uint32_t h = (uint32_t)((float)cw / aspect + 0.5f);
            if (h < 1) h = 1;
            cy = (ch - h) / 2; ch = h;
        }
    }
    /* the size: an area average, so a big photo does not shimmer */
    uint32_t ow = cw > (uint32_t)max_w ? (uint32_t)max_w : cw;
    uint32_t oh = (uint32_t)((uint64_t)ch * ow / cw);
    if (oh < 1) oh = 1;
    uint8_t *dst = (uint8_t *)std::malloc((size_t)ow * oh * 4);
    if (!dst) return 0;
    for (uint32_t y = 0; y < oh; y++) {
        uint32_t y0 = cy + (uint32_t)((uint64_t)y * ch / oh), y1 = cy + (uint32_t)((uint64_t)(y + 1) * ch / oh);
        if (y1 <= y0) y1 = y0 + 1;
        for (uint32_t x = 0; x < ow; x++) {
            uint32_t x0 = cx + (uint32_t)((uint64_t)x * cw / ow), x1 = cx + (uint32_t)((uint64_t)(x + 1) * cw / ow);
            if (x1 <= x0) x1 = x0 + 1;
            uint64_t s[4] = { 0, 0, 0, 0 }, n = 0;
            for (uint32_t yy = y0; yy < y1; yy++)
                for (uint32_t xx = x0; xx < x1; xx++) {
                    const uint8_t *t = &img.rgba[((size_t)yy * img.width + xx) * 4];
                    for (int k = 0; k < 4; k++) s[k] += t[k];
                    n++;
                }
            uint8_t *o = &dst[((size_t)(oh - 1 - y) * ow + x) * 4];   /* bottom row first */
            for (int k = 0; k < 4; k++) o[k] = (uint8_t)(s[k] / n);
        }
    }
    *out = dst; *out_w = (int)ow; *out_h = (int)oh;
    std::fprintf(stdout, "[fm_vr] marquee image: %s (%u x %u, shown %u x %u)\n", path, img.width, img.height, ow, oh);
    return 1;
}
