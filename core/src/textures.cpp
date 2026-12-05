// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
#include "iris/textures.hpp"

#include <algorithm>
#include <cctype>

#include <nlohmann/json.hpp>

#include "iris/picture.hpp"

namespace iris::textures
{
    namespace
    {
        char Lower(char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }

        std::string ToLower(std::string_view s)
        {
            std::string out(s);
            for (auto& c : out)
                c = Lower(c);
            return out;
        }

        bool StartsWith(std::string_view s, std::string_view prefix) { return s.substr(0, prefix.size()) == prefix; }

        bool Contains(std::string_view s, std::string_view part) { return s.find(part) != std::string_view::npos; }

        // Generated composites ("~weapon_..._spc-rgb&...") belong to the
        // group of what they were made from.
        std::string_view Base(std::string_view name) { return !name.empty() && name[0] == '~' ? name.substr(1) : name; }

        std::uint8_t Luma(const std::uint8_t* p)
        {
            return static_cast<std::uint8_t>((p[0] * 299u + p[1] * 587u + p[2] * 114u + 500u) / 1000u);
        }
    }  // namespace

    bool IsValidImageName(std::string_view name)
    {
        if (name.empty() || name.size() > 120 || name == "." || Contains(name, ".."))
            return false;
        for (const char c : name)
        {
            const auto u = static_cast<unsigned char>(c);
            if (u < 0x20 || u > 0x7e || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' ||
                c == '<' || c == '>' || c == '|')
                return false;
        }
        return name.back() != '.' && name.back() != ' ';
    }

    std::optional<std::string> ImageNameFromEntry(std::string_view entry)
    {
        // Some archives (iw_dlc10_00.iwd) separate folders with backslashes.
        std::string lower = ToLower(entry);
        std::replace(lower.begin(), lower.end(), '\\', '/');
        constexpr std::string_view prefix = "images/", suffix = ".iwi";
        if (lower.size() <= prefix.size() + suffix.size() || !StartsWith(lower, prefix) ||
            lower.compare(lower.size() - suffix.size(), suffix.size(), suffix) != 0)
            return std::nullopt;
        std::string name = lower.substr(prefix.size(), lower.size() - prefix.size() - suffix.size());
        if (!IsValidImageName(name))
            return std::nullopt;
        return name;
    }

    bool IsLocalizedArchive(std::string_view name) { return StartsWith(ToLower(name), "localized_"); }

    std::vector<std::string> SearchOrder(std::vector<std::string> archives)
    {
        std::stable_sort(archives.begin(), archives.end(), [](const std::string& a, const std::string& b) {
            const bool la = IsLocalizedArchive(a), lb = IsLocalizedArchive(b);
            if (la != lb)
                return !la;  // localized archives last
            return ToLower(a) > ToLower(b);
        });
        return archives;
    }

    std::string_view Label(Group group)
    {
        switch (group)
        {
        case Group::All: return "All";
        case Group::Weapons: return "Weapons";
        case Group::Emblems: return "Emblems";
        case Group::CallingCards: return "Calling cards";
        case Group::LoadingScreens: return "Loading screens";
        case Group::Interface: return "HUD & icons";
        case Group::Vehicles: return "Vehicles";
        case Group::Replaced: return "Replaced";
        }
        return "All";
    }

    bool InGroup(std::string_view name, Group group)
    {
        const std::string n = ToLower(Base(name));
        switch (group)
        {
        case Group::Weapons: return StartsWith(n, "weapon_") || StartsWith(n, "weap_");
        case Group::Emblems: return StartsWith(n, "cardicon_") || StartsWith(n, "faction_");
        case Group::CallingCards: return StartsWith(n, "cardtitle_");
        case Group::LoadingScreens: return StartsWith(n, "loadscreen_");
        case Group::Interface:
            return StartsWith(n, "hud_") || StartsWith(n, "compass_") || StartsWith(n, "specialty_") ||
                   StartsWith(n, "killstreak_") || StartsWith(n, "dpad_") || StartsWith(n, "icon_") ||
                   StartsWith(n, "rank_") || StartsWith(n, "minimap_");
        case Group::Vehicles: return StartsWith(n, "vehicle_") || StartsWith(n, "veh_");
        case Group::All:
        case Group::Replaced: return true;
        }
        return true;
    }

    bool Matches(std::string_view name, std::string_view query)
    {
        const std::string n = ToLower(name);
        std::size_t i = 0;
        while (i < query.size())
        {
            while (i < query.size() && std::isspace(static_cast<unsigned char>(query[i])))
                ++i;
            std::size_t j = i;
            while (j < query.size() && !std::isspace(static_cast<unsigned char>(query[j])))
                ++j;
            if (j > i && !Contains(n, ToLower(query.substr(i, j - i))))
                return false;
            i = j;
        }
        return true;
    }

    Original FromHeader(const iwi::Header& header)
    {
        Original o;
        o.width = header.width;
        o.height = header.height;
        o.format = header.format;
        o.flags = header.flags;
        o.version = header.version;
        o.qualityLevels = iwi::HasQualityLevels(header);
        return o;
    }

    std::optional<std::uint8_t> ReplacementFormat(const Original& original)
    {
        using F = iwi::Format;
        if (original.flags & iwi::kFlagCubemap)
            return std::nullopt;
        switch (static_cast<F>(original.format))
        {
        case F::Dxt1: return static_cast<std::uint8_t>(F::Dxt1);
        case F::Dxt3:
        case F::Dxt5: return static_cast<std::uint8_t>(F::Dxt5);
        case F::Rgba:
        case F::Rgb:
        case F::LuminanceAlpha:
        case F::Luminance:
        case F::Alpha: return static_cast<std::uint8_t>(F::Rgba);
        }
        return std::nullopt;
    }

    std::optional<Replacement> MakeReplacement(const Original& original, const iwi::Image& picture, std::string* error)
    {
        auto fail = [&](std::string message) -> std::optional<Replacement> {
            if (error)
                *error = std::move(message);
            return std::nullopt;
        };
        if (original.flags & iwi::kFlagCubemap)
            return fail("cube maps (sky boxes and reflections) cannot be replaced yet");
        const auto format = ReplacementFormat(original);
        if (!format)
            return fail(iwi::FormatName(original.format) + " textures cannot be replaced yet");
        if (original.width == 0 || original.height == 0 || original.width > 4096 || original.height > 4096)
            return fail("the texture's size is not supported");
        if (picture.width == 0 || picture.height == 0 ||
            picture.rgba.size() != static_cast<std::size_t>(picture.width) * picture.height * 4)
            return fail("the picture is empty");

        Replacement r;
        r.format = *format;
        r.resized = picture.width != original.width || picture.height != original.height;
        r.fitted = r.resized ? picture::Resize(picture, original.width, original.height) : picture;

        bool transparent = false;
        for (std::size_t i = 3; i < r.fitted.rgba.size(); i += 4)
            if (r.fitted.rgba[i] != 255)
            {
                transparent = true;
                break;
            }

        using F = iwi::Format;
        auto& px = r.fitted.rgba;
        switch (static_cast<F>(original.format))
        {
        case F::Rgb:
            for (std::size_t i = 3; i < px.size(); i += 4)
                px[i] = 255;
            r.transparencyDropped = transparent;
            break;
        case F::Luminance:
        case F::LuminanceAlpha:
            for (std::size_t i = 0; i + 3 < px.size(); i += 4)
            {
                const auto l = Luma(&px[i]);
                px[i] = px[i + 1] = px[i + 2] = l;
                if (original.format == static_cast<std::uint8_t>(F::Luminance))
                    px[i + 3] = 255;
            }
            r.transparencyDropped = transparent && original.format == static_cast<std::uint8_t>(F::Luminance);
            break;
        case F::Alpha:
            for (std::size_t i = 0; i + 3 < px.size(); i += 4)
            {
                const std::uint8_t a = transparent ? px[i + 3] : Luma(&px[i]);
                px[i] = px[i + 1] = px[i + 2] = 0;
                px[i + 3] = a;
            }
            break;
        case F::Dxt1:
            r.transparencyDropped = transparent;
            break;
        default: break;
        }

        std::string encodeError;
        auto file = iwi::Encode(r.fitted, r.format, original.flags, original.qualityLevels, original.version, &encodeError);
        if (!file)
            return fail(encodeError);
        r.iwi = std::move(*file);
        return r;
    }

    std::string ManifestJson(const std::vector<OverrideRecord>& records)
    {
        nlohmann::json list = nlohmann::json::array();
        for (const auto& r : records)
            list.push_back({{"image", r.image},
                            {"archive", r.archive},
                            {"picture", r.picture},
                            {"installedAt", r.installedAt},
                            {"sourceFile", r.sourceFile},
                            {"original",
                             {{"width", r.original.width},
                              {"height", r.original.height},
                              {"format", r.original.format},
                              {"flags", r.original.flags},
                              {"version", r.original.version},
                              {"qualityLevels", r.original.qualityLevels}}}});
        return nlohmann::json{{"kind", "iw4iris-texture-overrides"}, {"version", 1}, {"overrides", list}}.dump(2);
    }

    std::optional<std::vector<OverrideRecord>> ParseManifest(std::string_view json, std::string* error)
    {
        nlohmann::json j;
        try
        {
            j = nlohmann::json::parse(json.begin(), json.end());
        }
        catch (const nlohmann::json::exception& e)
        {
            if (error)
                *error = std::string("not a texture list: ") + e.what();
            return std::nullopt;
        }
        if (!j.is_object() || j.value("kind", std::string()) != "iw4iris-texture-overrides" ||
            !j.contains("overrides") || !j["overrides"].is_array())
        {
            if (error)
                *error = "not a texture list";
            return std::nullopt;
        }
        std::vector<OverrideRecord> out;
        std::string skipped;
        for (const auto& e : j["overrides"])
        {
            try
            {
                OverrideRecord r;
                r.image = e.at("image").get<std::string>();
                r.archive = e.value("archive", std::string());
                r.picture = e.at("picture").get<std::string>();
                r.installedAt = e.value("installedAt", std::string());
                r.sourceFile = e.value("sourceFile", std::string());
                const auto& o = e.at("original");
                r.original.width = o.at("width").get<std::uint16_t>();
                r.original.height = o.at("height").get<std::uint16_t>();
                r.original.format = o.at("format").get<std::uint8_t>();
                r.original.flags = o.at("flags").get<std::uint32_t>();
                r.original.version = o.value("version", std::uint8_t{8});
                r.original.qualityLevels = o.value("qualityLevels", true);
                if (!IsValidImageName(r.image) || !IsValidImageName(r.picture))
                    throw std::runtime_error("invalid name");
                const bool duplicate = std::any_of(out.begin(), out.end(), [&](const OverrideRecord& x) {
                    return ToLower(x.image) == ToLower(r.image);
                });
                if (duplicate)
                    throw std::runtime_error("listed twice");
                out.push_back(std::move(r));
            }
            catch (const std::exception&)
            {
                const std::string name = e.is_object() && e.contains("image") && e["image"].is_string()
                                             ? e["image"].get<std::string>()
                                             : std::string("?");
                skipped += (skipped.empty() ? "" : ", ") + name;
            }
        }
        if (error)
            *error = skipped.empty() ? std::string() : "skipped unreadable entries: " + skipped;
        return out;
    }
}  // namespace iris::textures
