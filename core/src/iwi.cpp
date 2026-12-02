// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
#include "iris/iwi.hpp"

#include <algorithm>
#include <cstring>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wshadow"
#elif defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#define STB_DXT_IMPLEMENTATION
#define STB_DXT_STATIC
#include <stb_dxt.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace iris::iwi
{
    namespace
    {
        constexpr std::uint32_t kMaxDimension = 8192;

        bool Fail(std::string* error, std::string message)
        {
            if (error)
                *error = std::move(message);
            return false;
        }

        // stb_dxt (public domain / MIT), high-quality mode. DXT1 blocks come
        // out in four-colour mode (no transparent texels).
        void CompressDxtBlock(std::uint8_t* out, const std::uint8_t* rgba16, bool alpha)
        {
            stb_compress_dxt_block(out, rgba16, alpha ? 1 : 0, STB_DXT_HIGHQUAL);
        }

        std::uint16_t U16(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] | (p[1] << 8)); }
        std::uint32_t U32(const std::uint8_t* p)
        {
            return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
                   (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
        }
        void PutU16(std::uint8_t* p, std::uint16_t v)
        {
            p[0] = static_cast<std::uint8_t>(v);
            p[1] = static_cast<std::uint8_t>(v >> 8);
        }
        void PutU32(std::uint8_t* p, std::uint32_t v)
        {
            for (int i = 0; i < 4; ++i)
                p[i] = static_cast<std::uint8_t>(v >> (8 * i));
        }

        // Level sizes from the largest to the smallest.
        std::vector<std::size_t> Levels(std::uint8_t format, std::uint32_t w, std::uint32_t h, bool mipmaps)
        {
            std::vector<std::size_t> levels;
            const std::uint32_t count = mipmaps ? FullMipCount(w, h) : 1;
            for (std::uint32_t i = 0; i < count; ++i)
            {
                levels.push_back(LevelSize(format, w, h));
                w = std::max(1u, w / 2);
                h = std::max(1u, h / 2);
            }
            return levels;
        }

        void Rgb565(std::uint16_t c, std::uint8_t* out)
        {
            const unsigned r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
            out[0] = static_cast<std::uint8_t>((r << 3) | (r >> 2));
            out[1] = static_cast<std::uint8_t>((g << 2) | (g >> 4));
            out[2] = static_cast<std::uint8_t>((b << 3) | (b >> 2));
        }

        // One 4x4 colour block; `forceFourColour` for DXT3 / DXT5 (no 1-bit alpha).
        void ColourBlock(const std::uint8_t* block, bool forceFourColour, std::uint8_t out[16][4])
        {
            const std::uint16_t c0 = U16(block), c1 = U16(block + 2);
            std::uint8_t palette[4][4];
            Rgb565(c0, palette[0]);
            Rgb565(c1, palette[1]);
            palette[0][3] = palette[1][3] = 255;
            if (c0 > c1 || forceFourColour)
            {
                for (int k = 0; k < 3; ++k)
                {
                    palette[2][k] = static_cast<std::uint8_t>((2 * palette[0][k] + palette[1][k]) / 3);
                    palette[3][k] = static_cast<std::uint8_t>((palette[0][k] + 2 * palette[1][k]) / 3);
                }
                palette[2][3] = palette[3][3] = 255;
            }
            else
            {
                for (int k = 0; k < 3; ++k)
                {
                    palette[2][k] = static_cast<std::uint8_t>((palette[0][k] + palette[1][k]) / 2);
                    palette[3][k] = 0;
                }
                palette[2][3] = 255;
                palette[3][3] = 0;
            }
            const std::uint32_t indices = U32(block + 4);
            for (int i = 0; i < 16; ++i)
                std::memcpy(out[i], palette[(indices >> (2 * i)) & 3], 4);
        }

        void Dxt5Alpha(const std::uint8_t* block, std::uint8_t out[16][4])
        {
            const unsigned a0 = block[0], a1 = block[1];
            unsigned palette[8];
            palette[0] = a0;
            palette[1] = a1;
            if (a0 > a1)
                for (unsigned i = 1; i < 7; ++i)
                    palette[i + 1] = ((7 - i) * a0 + i * a1) / 7;
            else
            {
                for (unsigned i = 1; i < 5; ++i)
                    palette[i + 1] = ((5 - i) * a0 + i * a1) / 5;
                palette[6] = 0;
                palette[7] = 255;
            }
            std::uint64_t bits = 0;
            for (int i = 0; i < 6; ++i)
                bits |= static_cast<std::uint64_t>(block[2 + i]) << (8 * i);
            for (int i = 0; i < 16; ++i)
                out[i][3] = static_cast<std::uint8_t>(palette[(bits >> (3 * i)) & 7]);
        }

        void DecodeBlocks(const std::uint8_t* data, std::uint8_t format, Image& image)
        {
            const std::uint32_t bw = (image.width + 3) / 4, bh = (image.height + 3) / 4;
            const std::size_t blockBytes = format == static_cast<std::uint8_t>(Format::Dxt1) ? 8 : 16;
            std::uint8_t texels[16][4];
            for (std::uint32_t by = 0; by < bh; ++by)
                for (std::uint32_t bx = 0; bx < bw; ++bx)
                {
                    const std::uint8_t* block = data + (static_cast<std::size_t>(by) * bw + bx) * blockBytes;
                    if (format == static_cast<std::uint8_t>(Format::Dxt1))
                        ColourBlock(block, false, texels);
                    else
                    {
                        ColourBlock(block + 8, true, texels);
                        if (format == static_cast<std::uint8_t>(Format::Dxt3))
                            for (int i = 0; i < 16; ++i)
                            {
                                const unsigned nibble = (block[i / 2] >> (4 * (i % 2))) & 15;
                                texels[i][3] = static_cast<std::uint8_t>(nibble * 17);
                            }
                        else
                            Dxt5Alpha(block, texels);
                    }
                    for (int i = 0; i < 16; ++i)
                    {
                        const std::uint32_t x = bx * 4 + i % 4, y = by * 4 + i / 4;
                        if (x < image.width && y < image.height)
                            std::memcpy(&image.rgba[(static_cast<std::size_t>(y) * image.width + x) * 4], texels[i], 4);
                    }
                }
        }
    }  // namespace

    bool IsDecodable(std::uint8_t format)
    {
        switch (static_cast<Format>(format))
        {
        case Format::Rgba: case Format::Rgb: case Format::LuminanceAlpha: case Format::Luminance: case Format::Alpha:
        case Format::Dxt1: case Format::Dxt3: case Format::Dxt5:
            return true;
        }
        return false;
    }

    std::string FormatName(std::uint8_t format)
    {
        switch (static_cast<Format>(format))
        {
        case Format::Rgba: return "RGBA";
        case Format::Rgb: return "RGB";
        case Format::LuminanceAlpha: return "Luminance + alpha";
        case Format::Luminance: return "Luminance";
        case Format::Alpha: return "Alpha";
        case Format::Dxt1: return "DXT1";
        case Format::Dxt3: return "DXT3";
        case Format::Dxt5: return "DXT5";
        }
        if (format >= 6 && format <= 10)
            return "Wavelet (format " + std::to_string(format) + ")";
        return "format " + std::to_string(format);
    }

    std::size_t LevelSize(std::uint8_t format, std::uint32_t width, std::uint32_t height)
    {
        const std::size_t blocks = static_cast<std::size_t>((std::max(1u, width) + 3) / 4) * ((std::max(1u, height) + 3) / 4);
        const std::size_t pixels = static_cast<std::size_t>(std::max(1u, width)) * std::max(1u, height);
        switch (static_cast<Format>(format))
        {
        case Format::Dxt1: return blocks * 8;
        case Format::Dxt3: case Format::Dxt5: return blocks * 16;
        case Format::Rgba: return pixels * 4;
        case Format::Rgb: return pixels * 3;
        case Format::LuminanceAlpha: return pixels * 2;
        case Format::Luminance: case Format::Alpha: return pixels;
        }
        return 0;
    }

    std::uint32_t FullMipCount(std::uint32_t width, std::uint32_t height)
    {
        std::uint32_t count = 1;
        while (width > 1 || height > 1)
        {
            width = std::max(1u, width / 2);
            height = std::max(1u, height / 2);
            ++count;
        }
        return count;
    }

    std::optional<Header> ParseHeader(std::span<const std::uint8_t> file, std::string* error)
    {
        if (file.size() < kHeaderSize || std::memcmp(file.data(), "IWi", 3) != 0)
        {
            Fail(error, "not an IWI image");
            return std::nullopt;
        }
        Header h;
        h.version = file[3];
        if (h.version != 8 && h.version != 9)
        {
            Fail(error, "IWI version " + std::to_string(h.version) + " (MW2 uses 8 and 9)");
            return std::nullopt;
        }
        h.flags = U32(&file[4]);
        h.format = file[8];
        h.width = U16(&file[10]);
        h.height = U16(&file[12]);
        h.depth = U16(&file[14]);
        for (int i = 0; i < 4; ++i)
            h.sizeForPicmip[i] = U32(&file[16 + 4 * i]);
        if (h.width == 0 || h.height == 0 || h.width > kMaxDimension || h.height > kMaxDimension)
        {
            Fail(error, "image dimensions " + std::to_string(h.width) + " x " + std::to_string(h.height));
            return std::nullopt;
        }
        if (IsDecodable(h.format))
        {
            // A cube map holds six faces of every level.
            std::size_t chain = 0;
            for (const auto level : Levels(h.format, h.width, h.height, h.HasMipmaps()))
                chain += level;
            const std::size_t expected = kHeaderSize + (h.IsCubemap() ? 6 : 1) * chain;
            if (expected != file.size())
            {
                Fail(error, "the file has " + std::to_string(file.size()) + " bytes, its mip chain needs " +
                                std::to_string(expected));
                return std::nullopt;
            }
        }
        return h;
    }

    std::optional<Image> Decode(std::span<const std::uint8_t> file, std::string* error)
    {
        const auto header = ParseHeader(file, error);
        if (!header)
            return std::nullopt;
        if (!IsDecodable(header->format))
        {
            Fail(error, FormatName(header->format) + " images cannot be shown yet");
            return std::nullopt;
        }
        Image image;
        image.width = header->width;
        image.height = header->height;
        image.rgba.assign(static_cast<std::size_t>(image.width) * image.height * 4, 255);
        const std::size_t topSize = LevelSize(header->format, image.width, image.height);
        // Levels run from the smallest to the largest, a cube map's six faces
        // one after another within each level: the largest level (face 0)
        // starts 1 or 6 level sizes before the end.
        const std::size_t offset = file.size() - (header->IsCubemap() ? 6 : 1) * topSize;
        const std::uint8_t* data = file.data() + offset;
        const std::size_t pixels = static_cast<std::size_t>(image.width) * image.height;
        switch (static_cast<Format>(header->format))
        {
        case Format::Dxt1: case Format::Dxt3: case Format::Dxt5:
            DecodeBlocks(data, header->format, image);
            break;
        case Format::Rgba:
            for (std::size_t i = 0; i < pixels; ++i)
            {
                image.rgba[4 * i + 0] = data[4 * i + 2];
                image.rgba[4 * i + 1] = data[4 * i + 1];
                image.rgba[4 * i + 2] = data[4 * i + 0];
                image.rgba[4 * i + 3] = data[4 * i + 3];
            }
            break;
        case Format::Rgb:
            for (std::size_t i = 0; i < pixels; ++i)
            {
                image.rgba[4 * i + 0] = data[3 * i + 2];
                image.rgba[4 * i + 1] = data[3 * i + 1];
                image.rgba[4 * i + 2] = data[3 * i + 0];
            }
            break;
        case Format::LuminanceAlpha:
            for (std::size_t i = 0; i < pixels; ++i)
            {
                std::memset(&image.rgba[4 * i], data[2 * i], 3);
                image.rgba[4 * i + 3] = data[2 * i + 1];
            }
            break;
        case Format::Luminance:
            for (std::size_t i = 0; i < pixels; ++i)
                std::memset(&image.rgba[4 * i], data[i], 3);
            break;
        case Format::Alpha:
            for (std::size_t i = 0; i < pixels; ++i)
                image.rgba[4 * i + 3] = data[i];
            break;
        }
        return image;
    }

    Image Downsample(const Image& image)
    {
        Image out;
        out.width = std::max(1u, image.width / 2);
        out.height = std::max(1u, image.height / 2);
        out.rgba.resize(static_cast<std::size_t>(out.width) * out.height * 4);
        for (std::uint32_t y = 0; y < out.height; ++y)
            for (std::uint32_t x = 0; x < out.width; ++x)
                for (int c = 0; c < 4; ++c)
                {
                    unsigned sum = 0;
                    for (std::uint32_t dy = 0; dy < 2; ++dy)
                        for (std::uint32_t dx = 0; dx < 2; ++dx)
                        {
                            const std::uint32_t sx = std::min(image.width - 1, x * 2 + dx);
                            const std::uint32_t sy = std::min(image.height - 1, y * 2 + dy);
                            sum += image.rgba[(static_cast<std::size_t>(sy) * image.width + sx) * 4 + c];
                        }
                    out.rgba[(static_cast<std::size_t>(y) * out.width + x) * 4 + c] = static_cast<std::uint8_t>((sum + 2) / 4);
                }
        return out;
    }

    bool HasQualityLevels(const Header& header)
    {
        for (int i = 1; i < 4; ++i)
            if (header.sizeForPicmip[i] != header.sizeForPicmip[0])
                return true;
        return false;
    }

    bool IsEncodable(std::uint8_t format)
    {
        return format == static_cast<std::uint8_t>(Format::Rgba) || format == static_cast<std::uint8_t>(Format::Dxt1) ||
               format == static_cast<std::uint8_t>(Format::Dxt5);
    }

    namespace
    {
        // One mip level in the file's layout: B G R A pixels, or DXT blocks
        // (4 x 4 texels, edges of levels smaller than a block repeated).
        void AppendLevel(const Image& level, std::uint8_t format, std::vector<std::uint8_t>& out)
        {
            if (format == static_cast<std::uint8_t>(Format::Rgba))
            {
                const auto& px = level.rgba;
                for (std::size_t i = 0; i + 3 < px.size(); i += 4)
                {
                    out.push_back(px[i + 2]);
                    out.push_back(px[i + 1]);
                    out.push_back(px[i + 0]);
                    out.push_back(px[i + 3]);
                }
                return;
            }
            const bool alpha = format == static_cast<std::uint8_t>(Format::Dxt5);
            const std::size_t blockBytes = alpha ? 16 : 8;
            const std::uint32_t bw = (level.width + 3) / 4, bh = (level.height + 3) / 4;
            std::uint8_t texels[16 * 4];
            std::uint8_t block[16];
            for (std::uint32_t by = 0; by < bh; ++by)
                for (std::uint32_t bx = 0; bx < bw; ++bx)
                {
                    for (std::uint32_t i = 0; i < 16; ++i)
                    {
                        const std::uint32_t x = std::min(level.width - 1, bx * 4 + i % 4);
                        const std::uint32_t y = std::min(level.height - 1, by * 4 + i / 4);
                        std::memcpy(&texels[i * 4], &level.rgba[(static_cast<std::size_t>(y) * level.width + x) * 4], 4);
                    }
                    CompressDxtBlock(block, texels, alpha);
                    out.insert(out.end(), block, block + blockBytes);
                }
        }
    }  // namespace

    std::optional<std::vector<std::uint8_t>> Encode(const Image& image, std::uint8_t format, std::uint32_t flags,
                                                    bool qualityLevels, std::uint8_t version, std::string* error)
    {
        if (image.width == 0 || image.height == 0 || image.width > 4096 || image.height > 4096 ||
            image.rgba.size() != static_cast<std::size_t>(image.width) * image.height * 4)
        {
            Fail(error, "the image must be 1 to 4096 pixels wide and high");
            return std::nullopt;
        }
        if (!IsEncodable(format))
        {
            Fail(error, FormatName(format) + " images cannot be written");
            return std::nullopt;
        }
        if (version != 8 && version != 9)
            version = 8;
        flags &= ~kFlagCubemap;
        const bool mipmaps = (flags & kFlagNoMipmaps) == 0;
        // Levels from the largest down.
        std::vector<Image> levels{image};
        if (mipmaps)
            while (levels.back().width > 1 || levels.back().height > 1)
                levels.push_back(Downsample(levels.back()));
        std::vector<std::size_t> sizes;
        std::size_t dataSize = 0;
        for (const auto& l : levels)
        {
            sizes.push_back(LevelSize(format, l.width, l.height));
            dataSize += sizes.back();
        }
        std::vector<std::uint8_t> file(kHeaderSize);
        file.reserve(kHeaderSize + dataSize);
        std::memcpy(file.data(), "IWi", 3);
        file[3] = version;
        PutU32(&file[4], flags);
        file[8] = format;
        PutU16(&file[10], static_cast<std::uint16_t>(image.width));
        PutU16(&file[12], static_cast<std::uint16_t>(image.height));
        PutU16(&file[14], 1);
        // fileSizeForPicmip[i]: the file without its i largest levels (at
        // least the smallest level stays), or the whole file four times.
        for (std::size_t i = 0; i < 4; ++i)
        {
            std::size_t size = kHeaderSize;
            for (std::size_t l = qualityLevels ? std::min(i, levels.size() - 1) : 0; l < levels.size(); ++l)
                size += sizes[l];
            PutU32(&file[16 + 4 * i], static_cast<std::uint32_t>(size));
        }
        // Data: the smallest level first.
        for (auto it = levels.rbegin(); it != levels.rend(); ++it)
            AppendLevel(*it, format, file);
        return file;
    }

    std::optional<std::vector<std::uint8_t>> EncodeRgba(const Image& image, std::uint32_t flags, bool qualityLevels,
                                                        std::uint8_t version, std::string* error)
    {
        return Encode(image, static_cast<std::uint8_t>(Format::Rgba), flags, qualityLevels, version, error);
    }
}  // namespace iris::iwi
