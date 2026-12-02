// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
//
// Ordinary picture files for the asset tools: reading PNG / JPEG / BMP / TGA
// into RGBA, writing PNG. (stb_image / stb_image_write, compiled static.)
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "iris/iwi.hpp"

namespace iris::picture
{
    // PNG, JPEG, BMP or TGA from memory, as 8-bit RGBA. Refuses pictures
    // larger than 8192 x 8192.
    std::optional<iwi::Image> Decode(std::span<const std::uint8_t> file, std::string* error = nullptr);

    // A PNG file of the image (RGBA, 8 bits per channel).
    std::vector<std::uint8_t> EncodePng(const iwi::Image& image);

    // The image scaled to w x h (bilinear), for fitting a replacement to
    // the size of the texture it replaces.
    iwi::Image Resize(const iwi::Image& image, std::uint32_t width, std::uint32_t height);
}  // namespace iris::picture
