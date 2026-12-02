// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
//
// Texture Studio: the parts of replacing a game texture that do not need
// Windows. The engine reads a texture's pixels from images/<name>.iwi, found
// through its search path (IW4x's userraw folder before main\*.iwd), so a
// replacement is an .iwi file of the same name in the cinematic
// environment's userraw\images. The game folder and its archives are never
// written.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "iris/iwi.hpp"

namespace iris::textures
{
    // A texture name as the engine looks it up (images/<name>.iwi): 1 to 120
    // printable ASCII characters without path separators, ':' or "..".
    bool IsValidImageName(std::string_view name);

    // "images/Foo_Col.iwi" (or with backslashes) -> "foo_col"; nothing for
    // other archive entries.
    std::optional<std::string> ImageNameFromEntry(std::string_view entry);

    // The .iwd archives of one folder in the order the engine searches them
    // (the first one that has a file is used): IW4's file system puts later
    // names in front, so iw_dlc5_00.iwd is searched before iw_23.iwd and
    // iw_23.iwd before iw_00.iwd. Case-insensitive.
    std::vector<std::string> SearchOrder(std::vector<std::string> archives);

    // Quick filters of the texture browser.
    enum class Group
    {
        All,
        Weapons,
        Emblems,
        CallingCards,
        LoadingScreens,
        Interface,
        Vehicles,
        Replaced,  // decided by the caller (the override list)
    };
    inline constexpr Group kGroups[] = {Group::All,       Group::Weapons, Group::Emblems,  Group::CallingCards,
                                        Group::LoadingScreens, Group::Interface, Group::Vehicles, Group::Replaced};
    std::string_view Label(Group group);
    // Whether a texture name belongs to a group (Replaced and All: true).
    bool InGroup(std::string_view name, Group group);

    // Every whitespace-separated word of `query` appears in `name`
    // (case-insensitive). An empty query matches everything.
    bool Matches(std::string_view name, std::string_view query);

    // What a replacement has to keep of the texture it replaces.
    struct Original
    {
        std::uint16_t width = 0;
        std::uint16_t height = 0;
        std::uint8_t format = 0;
        std::uint32_t flags = 0;
        std::uint8_t version = 8;
        bool qualityLevels = true;
    };
    Original FromHeader(const iwi::Header& header);

    // The format a replacement of `original` is written in: DXT1 stays DXT1,
    // DXT3 and DXT5 become DXT5, everything else uncompressed RGBA. Nothing
    // for cube maps and wavelet images (not supported).
    std::optional<std::uint8_t> ReplacementFormat(const Original& original);

    struct Replacement
    {
        std::vector<std::uint8_t> iwi;   // the file to install
        iwi::Image fitted;               // the picture at the texture's size, before compression
        std::uint8_t format = 0;
        bool resized = false;            // the picture had another size
        bool transparencyDropped = false;// it has transparency, the texture's format keeps none
    };

    // A picture turned into a replacement for `original`: scaled to its size,
    // in ReplacementFormat, with its flags (mip levels, quality levels) and
    // version. Single-channel textures keep what the shader reads: luminance
    // for L / LA, alpha (or luminance of an opaque picture) for A.
    std::optional<Replacement> MakeReplacement(const Original& original, const iwi::Image& picture,
                                               std::string* error = nullptr);

    // One installed replacement (Texture Studio's overrides.json).
    struct OverrideRecord
    {
        std::string image;        // texture name
        std::string archive;      // where the original came from ("iw_05.iwd")
        std::string picture;      // the fitted picture, a PNG next to overrides.json
        std::string installedAt;  // ISO 8601, UTC
        std::string sourceFile;   // the file the user chose (file name only)
        Original original;
    };

    std::string ManifestJson(const std::vector<OverrideRecord>& records);
    // Unreadable records and ones with invalid names are skipped (and named
    // in `error`); nothing only for text that is not a manifest at all.
    std::optional<std::vector<OverrideRecord>> ParseManifest(std::string_view json, std::string* error = nullptr);
}  // namespace iris::textures
