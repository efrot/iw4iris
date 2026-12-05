#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "iris/iwi.hpp"
#include "iris/textures.hpp"
#include "test.hpp"

using namespace iris;

namespace
{
    iwi::Image Solid(std::uint32_t w, std::uint32_t h, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a)
    {
        iwi::Image img;
        img.width = w;
        img.height = h;
        img.rgba.resize(static_cast<std::size_t>(w) * h * 4);
        for (std::size_t i = 0; i < img.rgba.size(); i += 4)
        {
            img.rgba[i] = r;
            img.rgba[i + 1] = g;
            img.rgba[i + 2] = b;
            img.rgba[i + 3] = a;
        }
        return img;
    }

    // Left half red, right half blue, top rows transparent.
    iwi::Image Halves(std::uint32_t w, std::uint32_t h)
    {
        auto img = Solid(w, h, 0, 0, 0, 255);
        for (std::uint32_t y = 0; y < h; ++y)
            for (std::uint32_t x = 0; x < w; ++x)
            {
                auto* p = &img.rgba[(static_cast<std::size_t>(y) * w + x) * 4];
                p[0] = static_cast<std::uint8_t>(x < w / 2 ? 230 : 10);
                p[2] = static_cast<std::uint8_t>(x < w / 2 ? 10 : 230);
                p[3] = static_cast<std::uint8_t>(y < h / 4 ? 0 : 255);
            }
        return img;
    }

    int MaxDiff(const iwi::Image& a, const iwi::Image& b, bool alpha)
    {
        int worst = 0;
        for (std::size_t i = 0; i < a.rgba.size(); ++i)
            if (alpha || i % 4 != 3)
                worst = std::max(worst, std::abs(int(a.rgba[i]) - int(b.rgba[i])));
        return worst;
    }

    std::uint32_t SizeField(const std::vector<std::uint8_t>& f, int i)
    {
        std::uint32_t v;
        std::memcpy(&v, &f[16 + 4 * i], 4);
        return v;
    }
}  // namespace

TEST_CASE("iwi: DXT1 and DXT5 encoding round-trips through the decoder")
{
    const auto src = Halves(64, 32);
    for (const std::uint8_t format : {std::uint8_t(11), std::uint8_t(13)})
    {
        std::string error;
        const auto file = iwi::Encode(src, format, 0, true, 8, &error);
        CHECK_MSG(file.has_value(), error);
        const auto header = iwi::ParseHeader(*file, &error);
        CHECK_MSG(header.has_value(), error);  // exact mip chain size
        CHECK(header->format == format && header->width == 64 && header->height == 32);
        CHECK(SizeField(*file, 0) == file->size());
        CHECK(SizeField(*file, 1) == file->size() - iwi::LevelSize(format, 64, 32));
        const auto back = iwi::Decode(*file);
        CHECK(back.has_value());
        // Flat colour blocks are exact in DXT up to 5:6:5 quantisation.
        CHECK_MSG(MaxDiff(*back, src, false) <= 8, MaxDiff(*back, src, false));
        if (format == 13)
            CHECK_MSG(MaxDiff(*back, src, true) <= 8, "DXT5 keeps alpha");
        else
            CHECK(back->rgba[3] == 255);  // DXT1 (four-colour mode) keeps no transparency
    }
    // Levels smaller than a block (2 x 1, 1 x 1) are whole blocks in the file.
    const auto tiny = iwi::Encode(Solid(2, 1, 1, 2, 3, 255), 11, 0);
    CHECK(tiny && tiny->size() == 32 + 8 + 8);
    CHECK(iwi::ParseHeader(*tiny).has_value());
    CHECK(!iwi::Encode(src, 12, 0).has_value());  // DXT3 is not written
    CHECK(!iwi::Encode(src, 2, 0).has_value());
}

TEST_CASE("textures: names, archive entries and the search order")
{
    CHECK(textures::IsValidImageName("weapon_cheytac_new_col"));
    CHECK(textures::IsValidImageName("~$white-r02g02b02&p~1a2b"));
    CHECK(textures::IsValidImageName("_flugruger_long_spc-rgb&flugr~3b55ac08"));
    CHECK(!textures::IsValidImageName(""));
    CHECK(!textures::IsValidImageName("../main/x"));
    CHECK(!textures::IsValidImageName("a/b"));
    CHECK(!textures::IsValidImageName("a\\b"));
    CHECK(!textures::IsValidImageName("c:x"));
    CHECK(!textures::IsValidImageName("trailing."));
    CHECK(!textures::IsValidImageName(std::string(121, 'a')));
    CHECK(textures::ImageNameFromEntry("images/Weapon_Col.IWI") == std::optional<std::string>("weapon_col"));
    CHECK(textures::ImageNameFromEntry("images\\Map_Pack.iwi") == std::optional<std::string>("map_pack"));
    CHECK(!textures::ImageNameFromEntry("images/sub/x.iwi"));
    CHECK(!textures::ImageNameFromEntry("images\\sub\\x.iwi"));
    CHECK(!textures::ImageNameFromEntry("sound/x.iwi"));
    CHECK(!textures::ImageNameFromEntry("images/.iwi"));
    CHECK(!textures::ImageNameFromEntry("images/x.iwi.bak"));
    // The order IW4x's `path` command printed (2026-12-02): later names first,
    // iw_dlc10 between iw_dlc3 and iw_23 (plain text order), localized last.
    const auto order = textures::SearchOrder({"iw_00.iwd", "localized_english_iw00.iwd", "IW_23.iwd", "iw_dlc10_00.iwd",
                                              "iw_dlc5_00.iwd", "localized_english_iw07.iwd", "iw_05.iwd", "iw_dlc3_00.iwd"});
    const std::vector<std::string> expected{"iw_dlc5_00.iwd", "iw_dlc3_00.iwd", "iw_dlc10_00.iwd", "IW_23.iwd", "iw_05.iwd",
                                            "iw_00.iwd", "localized_english_iw07.iwd", "localized_english_iw00.iwd"};
    CHECK(order == expected);
    CHECK(textures::IsLocalizedArchive("Localized_English_IW00.iwd"));
    CHECK(!textures::IsLocalizedArchive("iw_00.iwd"));
}

TEST_CASE("textures: groups and search words")
{
    using textures::Group;
    CHECK(textures::InGroup("weapon_cheytac_new_col", Group::Weapons));
    CHECK(textures::InGroup("~weapon_m4_spc-rgb&weapon_m4~abc", Group::Weapons));
    CHECK(!textures::InGroup("vehicle_little_bird", Group::Weapons));
    CHECK(textures::InGroup("vehicle_little_bird", Group::Vehicles));
    CHECK(textures::InGroup("cardtitle_ghost", Group::CallingCards));
    CHECK(textures::InGroup("cardicon_skull", Group::Emblems));
    CHECK(textures::InGroup("loadscreen_mp_highrise", Group::LoadingScreens));
    CHECK(textures::InGroup("hud_icon_m4", Group::Interface));
    CHECK(textures::InGroup("anything", Group::All));
    CHECK(textures::Label(Group::CallingCards) == "Calling cards");
    CHECK(textures::Matches("weapon_cheytac_new_col", ""));
    CHECK(textures::Matches("weapon_cheytac_new_col", "  CHEY  col "));
    CHECK(!textures::Matches("weapon_cheytac_new_col", "chey nml"));
}

TEST_CASE("textures: a replacement keeps the size, format, flags and version of the original")
{
    textures::Original o;
    o.width = 64;
    o.height = 32;
    o.format = 13;  // DXT5
    o.flags = 0x340;
    o.version = 9;
    o.qualityLevels = true;
    std::string error;
    const auto r = textures::MakeReplacement(o, Halves(200, 90), &error);
    CHECK_MSG(r.has_value(), error);
    CHECK(r->resized && !r->transparencyDropped && r->format == 13);
    CHECK(r->fitted.width == 64 && r->fitted.height == 32);
    const auto h = iwi::ParseHeader(r->iwi, &error);
    CHECK_MSG(h.has_value(), error);
    CHECK(h->width == 64 && h->height == 32 && h->format == 13 && h->flags == 0x340 && h->version == 9);
    CHECK(iwi::HasQualityLevels(*h));

    // DXT3 becomes DXT5, DXT1 stays DXT1 and says it drops transparency.
    o.format = 12;
    CHECK(textures::MakeReplacement(o, Halves(64, 32))->format == 13);
    o.format = 11;
    const auto d1 = textures::MakeReplacement(o, Halves(64, 32));
    CHECK(d1 && d1->format == 11 && d1->transparencyDropped && !d1->resized);

    // Uncompressed RGB: written as RGBA, opaque.
    o.format = 2;
    o.flags = iwi::kFlagNoMipmaps;
    o.qualityLevels = false;
    const auto rgb = textures::MakeReplacement(o, Halves(64, 32));
    CHECK(rgb && rgb->format == 1 && rgb->transparencyDropped);
    CHECK(rgb->iwi.size() == 32 + 64 * 32 * 4);  // one level
    CHECK(iwi::Decode(rgb->iwi)->rgba[3] == 255);
    CHECK(!iwi::HasQualityLevels(*iwi::ParseHeader(rgb->iwi)));

    // Alpha-only: the shader reads alpha; an opaque picture gives its luminance.
    o.format = 5;
    const auto a = textures::MakeReplacement(o, Solid(64, 32, 255, 255, 255, 255));
    CHECK(a && a->fitted.rgba[0] == 0 && a->fitted.rgba[3] == 255);
    o.format = 4;
    const auto l = textures::MakeReplacement(o, Solid(64, 32, 255, 0, 0, 255));
    CHECK(l && l->fitted.rgba[0] == l->fitted.rgba[1] && l->fitted.rgba[0] == 76);

    // Cube maps and wavelet images are refused with a reason.
    o.format = 13;
    o.flags = iwi::kFlagCubemap;
    CHECK(!textures::MakeReplacement(o, Halves(64, 32), &error));
    CHECK(error.find("cube") != std::string::npos);
    o.flags = 0;
    o.format = 7;
    CHECK(!textures::MakeReplacement(o, Halves(64, 32), &error));
    CHECK(!textures::MakeReplacement(textures::Original{}, Halves(4, 4), &error));
}

TEST_CASE("textures: the override list round-trips and skips bad entries")
{
    textures::OverrideRecord r;
    r.image = "weapon_cheytac_new_col";
    r.archive = "iw_05.iwd";
    r.picture = "weapon_cheytac_new_col.png";
    r.installedAt = "2026-12-02T12:00:00Z";
    r.sourceFile = "gold.png";
    r.original = {1024, 512, 11, 0x40, 8, true};
    const auto json = textures::ManifestJson({r});
    std::string error;
    const auto back = textures::ParseManifest(json, &error);
    CHECK_MSG(back.has_value(), error);
    CHECK(back->size() == 1 && error.empty());
    const auto& b = back->front();
    CHECK(b.image == r.image && b.archive == r.archive && b.picture == r.picture && b.sourceFile == r.sourceFile);
    CHECK(b.original.width == 1024 && b.original.height == 512 && b.original.format == 11 && b.original.flags == 0x40);
    CHECK(b.original.qualityLevels);

    const std::string mixed = R"({"kind":"iw4iris-texture-overrides","version":1,"overrides":[
        {"image":"../evil","picture":"x.png","original":{"width":4,"height":4,"format":1,"flags":0}},
        {"image":"ok","picture":"ok.png","original":{"width":4,"height":4,"format":1,"flags":0}},
        {"image":"OK","picture":"ok2.png","original":{"width":4,"height":4,"format":1,"flags":0}},
        {"image":"nopicture","original":{"width":4,"height":4,"format":1,"flags":0}}]})";
    const auto some = textures::ParseManifest(mixed, &error);
    CHECK(some && some->size() == 1 && some->front().image == "ok");
    CHECK(error.find("../evil") != std::string::npos && error.find("OK") != std::string::npos);
    CHECK(!textures::ParseManifest("{\"kind\":\"other\"}", &error));
    CHECK(!textures::ParseManifest("not json", &error));
}

// IW4IRIS_BENCH=1: how long a replacement of a large texture takes (printed).
TEST_CASE("textures: replacement speed")
{
#if defined(_MSC_VER)
    char* bench = nullptr;
    std::size_t length = 0;
    const bool enabled = _dupenv_s(&bench, &length, "IW4IRIS_BENCH") == 0 && bench && *bench;
    std::free(bench);
#else
    const char* bench = std::getenv("IW4IRIS_BENCH");
    const bool enabled = bench && *bench;
#endif
    if (!enabled)
        return;
    iwi::Image picture = Halves(2048, 2048);
    for (std::size_t i = 0; i < picture.rgba.size(); ++i)
        picture.rgba[i] = static_cast<std::uint8_t>(picture.rgba[i] ^ ((i * 2654435761u) >> 24));  // texture-like noise
    for (const std::uint8_t format : {std::uint8_t(11), std::uint8_t(13), std::uint8_t(1)})
    {
        textures::Original o;
        o.width = 2048;
        o.height = 2048;
        o.format = format;
        const auto start = std::chrono::steady_clock::now();
        const auto r = textures::MakeReplacement(o, picture);
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
        CHECK(r.has_value());
        std::printf("      2048 x 2048 %s with mip levels: %lld ms, %zu bytes\n", iwi::FormatName(format).c_str(),
                    static_cast<long long>(ms), r->iwi.size());
    }
}
