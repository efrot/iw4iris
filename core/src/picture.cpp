// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
#include "iris/picture.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "vendor/stb_image_impl.hpp"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wcast-qual"
#elif defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#define STBI_WRITE_NO_STDIO
#include <stb_image_write.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace iris::picture
{
    std::optional<iwi::Image> Decode(std::span<const std::uint8_t> file, std::string* error)
    {
        if (file.empty() || file.size() > 0x7fffffff)
        {
            if (error)
                *error = "the file is empty or too large";
            return std::nullopt;
        }
        int w = 0, h = 0, channels = 0;
        if (!stbi_info_from_memory(file.data(), static_cast<int>(file.size()), &w, &h, &channels))
        {
            if (error)
                *error = std::string("not a PNG, JPEG, BMP or TGA picture (") + stbi_failure_reason() + ")";
            return std::nullopt;
        }
        if (w <= 0 || h <= 0 || w > 8192 || h > 8192)
        {
            if (error)
                *error = "pictures can be at most 8192 x 8192 pixels";
            return std::nullopt;
        }
        unsigned char* pixels = stbi_load_from_memory(file.data(), static_cast<int>(file.size()), &w, &h, &channels, 4);
        if (!pixels)
        {
            if (error)
                *error = std::string("the picture could not be read (") + stbi_failure_reason() + ")";
            return std::nullopt;
        }
        iwi::Image image;
        image.width = static_cast<std::uint32_t>(w);
        image.height = static_cast<std::uint32_t>(h);
        image.rgba.assign(pixels, pixels + static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
        stbi_image_free(pixels);
        return image;
    }

    std::vector<std::uint8_t> EncodePng(const iwi::Image& image)
    {
        std::vector<std::uint8_t> out;
        if (image.width == 0 || image.height == 0 || image.rgba.size() != static_cast<std::size_t>(image.width) * image.height * 4)
            return out;
        stbi_write_png_to_func(
            [](void* context, void* data, int size) {
                auto* bytes = static_cast<std::vector<std::uint8_t>*>(context);
                const auto* p = static_cast<const std::uint8_t*>(data);
                bytes->insert(bytes->end(), p, p + size);
            },
            &out, static_cast<int>(image.width), static_cast<int>(image.height), 4, image.rgba.data(),
            static_cast<int>(image.width * 4));
        return out;
    }

    iwi::Image Resize(const iwi::Image& image, std::uint32_t width, std::uint32_t height)
    {
        iwi::Image out;
        out.width = std::max(1u, width);
        out.height = std::max(1u, height);
        out.rgba.resize(static_cast<std::size_t>(out.width) * out.height * 4);
        if (image.width == 0 || image.height == 0)
            return out;
        const double sx = static_cast<double>(image.width) / out.width;
        const double sy = static_cast<double>(image.height) / out.height;
        for (std::uint32_t y = 0; y < out.height; ++y)
        {
            const double fy = std::clamp((y + 0.5) * sy - 0.5, 0.0, static_cast<double>(image.height - 1));
            const auto y0 = static_cast<std::uint32_t>(fy);
            const std::uint32_t y1 = std::min(image.height - 1, y0 + 1);
            const double ty = fy - y0;
            for (std::uint32_t x = 0; x < out.width; ++x)
            {
                const double fx = std::clamp((x + 0.5) * sx - 0.5, 0.0, static_cast<double>(image.width - 1));
                const auto x0 = static_cast<std::uint32_t>(fx);
                const std::uint32_t x1 = std::min(image.width - 1, x0 + 1);
                const double tx = fx - x0;
                for (int c = 0; c < 4; ++c)
                {
                    auto px = [&](std::uint32_t px_, std::uint32_t py_) {
                        return static_cast<double>(image.rgba[(static_cast<std::size_t>(py_) * image.width + px_) * 4 + c]);
                    };
                    const double v = (px(x0, y0) * (1 - tx) + px(x1, y0) * tx) * (1 - ty) +
                                     (px(x0, y1) * (1 - tx) + px(x1, y1) * tx) * ty;
                    out.rgba[(static_cast<std::size_t>(y) * out.width + x) * 4 + c] =
                        static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.0, 255.0)));
                }
            }
        }
        return out;
    }
}  // namespace iris::picture
