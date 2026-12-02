// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
//
// IWI, the PC image format of Modern Warfare 2 (the .iwi files in
// main\*.iwd and zone images). Layout verified against all 19,433 images of
// a Steam MW2 + IW4x installation (2026-12-02):
//
//   0   char[3]  "IWi"
//   3   u8       version: 8 (base game) or 9 (DLC map packs), same layout
//   4   u32      flags (kFlagNoMipmaps, kFlagCubemap, ...)
//   8   u8       format (Format)
//   9   u8       unused
//   10  u16      width, height, depth
//   16  u32[4]   file size when the 0..3 largest mip levels are skipped
//                ([0] is the whole file)
//   32  data     mip levels from the smallest to the largest; a cube map
//                holds its six faces one after another in every level
//
// All 19,397 DXT and uncompressed images of the installation (78 of them
// cube maps) hold exactly their full mip chain, or one level with
// kFlagNoMipmaps. 35 wavelet-compressed images (formats 6 to 9) and one of
// format 23 are recognised but not decoded.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace iris::iwi
{
    inline constexpr std::size_t kHeaderSize = 32;
    inline constexpr std::uint32_t kFlagNoMipmaps = 0x2;
    inline constexpr std::uint32_t kFlagCubemap = 0x10000;

    enum class Format : std::uint8_t
    {
        Rgba = 1,           // 4 bytes per pixel, stored B G R A (D3DFMT_A8R8G8B8)
        Rgb = 2,            // 3 bytes per pixel, stored B G R
        LuminanceAlpha = 3, // L A
        Luminance = 4,      // L
        Alpha = 5,          // A
        Dxt1 = 11,
        Dxt3 = 12,
        Dxt5 = 13,
    };

    struct Header
    {
        std::uint8_t version = 8;
        std::uint32_t flags = 0;
        std::uint8_t format = 0;
        std::uint16_t width = 0;
        std::uint16_t height = 0;
        std::uint16_t depth = 1;
        std::uint32_t sizeForPicmip[4]{};

        bool HasMipmaps() const { return (flags & kFlagNoMipmaps) == 0; }
        bool IsCubemap() const { return (flags & kFlagCubemap) != 0; }
    };

    // 8-bit RGBA, rows top to bottom.
    struct Image
    {
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        std::vector<std::uint8_t> rgba;
    };

    // Whether a format can be decoded (and, for Rgba, written).
    bool IsDecodable(std::uint8_t format);
    // "DXT5", "RGBA", ... ; "format 7" for unknown ones.
    std::string FormatName(std::uint8_t format);

    // Bytes of one mip level of `format` (0 for formats this code does not know).
    std::size_t LevelSize(std::uint8_t format, std::uint32_t width, std::uint32_t height);
    // The number of mip levels a w x h image has with full mipmaps.
    std::uint32_t FullMipCount(std::uint32_t width, std::uint32_t height);

    // Reads and checks the header: tag, version 8 or 9, dimensions, and that
    // the file is as long as its declared mip chain (decodable formats).
    std::optional<Header> ParseHeader(std::span<const std::uint8_t> file, std::string* error = nullptr);

    // The largest mip level (face 0 of a cube map) as RGBA.
    std::optional<Image> Decode(std::span<const std::uint8_t> file, std::string* error = nullptr);

    // Whether an image stores reduced-quality sizes (the four size fields
    // differ). All 19,397 decodable images follow one of two rules: with
    // quality levels (17,505), field i is the file without the i largest
    // levels of every face (at least the smallest stays); without (1,892),
    // all four are the file size.
    bool HasQualityLevels(const Header& header);

    // Whether Encode can write a format: Rgba, Dxt1 and Dxt5.
    bool IsEncodable(std::uint8_t format);

    // Writes an IWI of `format` (Rgba, Dxt1 or Dxt5) with the full mip chain
    // (box-filtered), or a single level when `flags` has kFlagNoMipmaps.
    // `flags` and `qualityLevels` should come from the image this one
    // replaces, so the engine treats it the same way; the cube-map bit is
    // cleared (one face is written). Dxt1 keeps no transparency. Dimensions
    // must be 1 .. 4096.
    std::optional<std::vector<std::uint8_t>> Encode(const Image& image, std::uint8_t format, std::uint32_t flags,
                                                    bool qualityLevels = true, std::uint8_t version = 8,
                                                    std::string* error = nullptr);

    // Encode(image, Rgba, ...).
    std::optional<std::vector<std::uint8_t>> EncodeRgba(const Image& image, std::uint32_t flags,
                                                        bool qualityLevels = true, std::uint8_t version = 8,
                                                        std::string* error = nullptr);

    // A w x h -> max(1, w/2) x max(1, h/2) box filter (exposed for tests).
    Image Downsample(const Image& image);
}  // namespace iris::iwi
