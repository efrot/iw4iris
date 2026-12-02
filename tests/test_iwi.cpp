#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>

#include "iris/iwi.hpp"
#include "iris/picture.hpp"
#include "iris/textures.hpp"
#include "test.hpp"

using namespace iris;

namespace
{
    std::vector<std::uint8_t> Header(std::uint8_t format, std::uint16_t w, std::uint16_t h, std::uint32_t flags,
                                     std::size_t dataSize)
    {
        std::vector<std::uint8_t> f(iwi::kHeaderSize + dataSize);
        std::memcpy(f.data(), "IWi", 3);
        f[3] = 8;
        std::memcpy(&f[4], &flags, 4);
        f[8] = format;
        std::memcpy(&f[10], &w, 2);
        std::memcpy(&f[12], &h, 2);
        const std::uint16_t depth = 1;
        std::memcpy(&f[14], &depth, 2);
        const auto total = static_cast<std::uint32_t>(f.size());
        for (int i = 0; i < 4; ++i)
            std::memcpy(&f[16 + 4 * i], &total, 4);
        return f;
    }

    iwi::Image Gradient(std::uint32_t w, std::uint32_t h)
    {
        iwi::Image img;
        img.width = w;
        img.height = h;
        img.rgba.resize(static_cast<std::size_t>(w) * h * 4);
        for (std::uint32_t y = 0; y < h; ++y)
            for (std::uint32_t x = 0; x < w; ++x)
            {
                auto* p = &img.rgba[(static_cast<std::size_t>(y) * w + x) * 4];
                p[0] = static_cast<std::uint8_t>(x * 255 / std::max(1u, w - 1));
                p[1] = static_cast<std::uint8_t>(y * 255 / std::max(1u, h - 1));
                p[2] = static_cast<std::uint8_t>((x + y) % 256);
                p[3] = static_cast<std::uint8_t>(200);
            }
        return img;
    }

    std::optional<std::string> Env(const char* name)
    {
#if defined(_MSC_VER)
        char* value = nullptr;
        std::size_t length = 0;
        if (_dupenv_s(&value, &length, name) != 0 || !value)
            return std::nullopt;
        std::string out(value);
        std::free(value);
        return out;
#else
        const char* value = std::getenv(name);
        return value ? std::optional<std::string>(value) : std::nullopt;
#endif
    }

    std::uint32_t SizeField(const std::vector<std::uint8_t>& f, int i)
    {
        std::uint32_t v = 0;
        std::memcpy(&v, &f[16 + 4 * i], 4);
        return v;
    }
}  // namespace

TEST_CASE("iwi: DXT1 blocks decode with their four- and three-colour palettes")
{
    // 4x4, no mipmaps. Colour 0 pure red (0xF800), colour 1 pure blue
    // (0x001F): c0 > c1, four colours. Indices: first row 0,1,2,3.
    auto f = Header(11, 4, 4, iwi::kFlagNoMipmaps, 8);
    const std::uint16_t c0 = 0xF800, c1 = 0x001F;
    std::memcpy(&f[32], &c0, 2);
    std::memcpy(&f[34], &c1, 2);
    f[36] = 0b11100100;  // texels 0..3: 0, 1, 2, 3
    std::string error;
    const auto img = iwi::Decode(f, &error);
    CHECK_MSG(img.has_value(), error);
    CHECK(img->width == 4 && img->height == 4);
    const auto px = [&](int i) { return &img->rgba[static_cast<std::size_t>(i) * 4]; };
    CHECK(px(0)[0] == 255 && px(0)[1] == 0 && px(0)[2] == 0 && px(0)[3] == 255);
    CHECK(px(1)[0] == 0 && px(1)[2] == 255);
    CHECK(px(2)[0] == 170 && px(2)[2] == 85);  // (2 red + blue) / 3
    CHECK(px(3)[0] == 85 && px(3)[2] == 170);
    CHECK(px(4)[0] == 255);  // second row: index 0
    // c0 <= c1: three colours and transparent black for index 3.
    std::memcpy(&f[32], &c1, 2);
    std::memcpy(&f[34], &c0, 2);
    const auto three = iwi::Decode(f);
    CHECK(three->rgba[3 * 4 + 3] == 0);
    CHECK(three->rgba[2 * 4 + 0] == 127 && three->rgba[2 * 4 + 2] == 127);
}

TEST_CASE("iwi: DXT5 interpolated alpha and DXT3 explicit alpha")
{
    auto f = Header(13, 4, 4, iwi::kFlagNoMipmaps, 16);
    f[32] = 255;  // alpha 0
    f[33] = 0;    // alpha 1: a0 > a1, eight values
    // texel 0 index 0 (255), texel 1 index 1 (0), texel 2 index 2 ((6*255+0)/7 = 218)
    const std::uint64_t bits = (0ull << 0) | (1ull << 3) | (2ull << 6);
    for (int i = 0; i < 6; ++i)
        f[34 + i] = static_cast<std::uint8_t>(bits >> (8 * i));
    const auto img = iwi::Decode(f);
    CHECK(img.has_value());
    CHECK(img->rgba[3] == 255 && img->rgba[7] == 0 && img->rgba[11] == 218);

    auto d3 = Header(12, 4, 4, iwi::kFlagNoMipmaps, 16);
    d3[32] = 0xF0;  // texel 0: 0, texel 1: 15 -> 255
    const auto img3 = iwi::Decode(d3);
    CHECK(img3->rgba[3] == 0 && img3->rgba[7] == 255);
}

TEST_CASE("iwi: uncompressed formats are stored B G R (A)")
{
    auto f = Header(1, 1, 1, iwi::kFlagNoMipmaps, 4);
    f[32] = 10;  // B
    f[33] = 20;  // G
    f[34] = 30;  // R
    f[35] = 40;  // A
    const auto img = iwi::Decode(f);
    CHECK(img->rgba[0] == 30 && img->rgba[1] == 20 && img->rgba[2] == 10 && img->rgba[3] == 40);
    auto l = Header(3, 1, 1, iwi::kFlagNoMipmaps, 2);
    l[32] = 77;
    l[33] = 99;
    const auto la = iwi::Decode(l);
    CHECK(la->rgba[0] == 77 && la->rgba[2] == 77 && la->rgba[3] == 99);
}

TEST_CASE("iwi: encoded images round-trip with the mip chain and size fields the game uses")
{
    const auto src = Gradient(37, 20);  // odd sizes: levels 37x20 ... 1x1
    std::string error;
    const auto file = iwi::EncodeRgba(src, 0x340, true, 8, &error);
    CHECK_MSG(file.has_value(), error);
    const auto header = iwi::ParseHeader(*file, &error);
    CHECK_MSG(header.has_value(), error);
    CHECK(header->format == 1 && header->width == 37 && header->height == 20 && header->flags == 0x340);
    CHECK(iwi::FullMipCount(37, 20) == 6);
    // Levels 37x20, 18x10, 9x5, 4x2, 2x1, 1x1 (4 bytes per pixel).
    const std::size_t l0 = 37 * 20 * 4, l1 = 18 * 10 * 4, l2 = 9 * 5 * 4, l3 = 4 * 2 * 4, l4 = 2 * 1 * 4, l5 = 4;
    CHECK(file->size() == 32 + l0 + l1 + l2 + l3 + l4 + l5);
    CHECK(SizeField(*file, 0) == file->size());
    CHECK(SizeField(*file, 1) == 32 + l1 + l2 + l3 + l4 + l5);
    CHECK(SizeField(*file, 3) == 32 + l3 + l4 + l5);
    CHECK(iwi::HasQualityLevels(*header));
    const auto back = iwi::Decode(*file);
    CHECK(back.has_value());
    CHECK(back->rgba == src.rgba);  // the largest level is stored last, exactly

    // Without quality levels: all four fields are the whole file.
    const auto flat = iwi::EncodeRgba(src, 0x340, false);
    CHECK(!iwi::HasQualityLevels(*iwi::ParseHeader(*flat)));
    CHECK(SizeField(*flat, 3) == flat->size());

    // No mipmaps: one level; the cube-map bit is never written.
    const auto single = iwi::EncodeRgba(src, iwi::kFlagNoMipmaps | iwi::kFlagCubemap, true);
    CHECK(single->size() == 32 + l0);
    CHECK((iwi::ParseHeader(*single)->flags & iwi::kFlagCubemap) == 0);
}

TEST_CASE("iwi: malformed files are refused with a reason")
{
    std::string error;
    CHECK(!iwi::ParseHeader(std::vector<std::uint8_t>{1, 2, 3}, &error));
    CHECK(!error.empty());
    auto f = Header(13, 64, 64, 0, 100);  // far too short for a 64x64 DXT5 chain
    CHECK(!iwi::ParseHeader(f, &error));
    CHECK(error.find("mip chain") != std::string::npos);
    auto v = Header(1, 1, 1, iwi::kFlagNoMipmaps, 4);
    v[3] = 6;  // CoD4's version
    CHECK(!iwi::ParseHeader(v, &error));
    auto z = Header(1, 0, 1, iwi::kFlagNoMipmaps, 0);
    CHECK(!iwi::ParseHeader(z, &error));
    auto wavelet = Header(7, 16, 16, 0, 10);  // recognised, not decoded
    CHECK(iwi::ParseHeader(wavelet).has_value());
    CHECK(!iwi::Decode(wavelet, &error).has_value());
    CHECK(error.find("Wavelet") != std::string::npos);
    iwi::Image tooBig;
    tooBig.width = 5000;
    tooBig.height = 1;
    tooBig.rgba.resize(5000 * 4);
    CHECK(!iwi::EncodeRgba(tooBig, 0).has_value());
}

TEST_CASE("picture: PNG out and in, resizing keeps flat colours")
{
    const auto src = Gradient(13, 7);
    const auto png = picture::EncodePng(src);
    CHECK(png.size() > 8 && png[1] == 'P' && png[2] == 'N' && png[3] == 'G');
    std::string error;
    const auto back = picture::Decode(png, &error);
    CHECK_MSG(back.has_value(), error);
    CHECK(back->width == 13 && back->height == 7 && back->rgba == src.rgba);
    CHECK(!picture::Decode(std::vector<std::uint8_t>{'n', 'o', 'p', 'e'}, &error).has_value());

    iwi::Image flat;
    flat.width = flat.height = 3;
    flat.rgba.assign(3 * 3 * 4, 0);
    for (std::size_t i = 0; i < flat.rgba.size(); i += 4)
    {
        flat.rgba[i] = 12;
        flat.rgba[i + 1] = 34;
        flat.rgba[i + 2] = 56;
        flat.rgba[i + 3] = 255;
    }
    const auto big = picture::Resize(flat, 16, 9);
    CHECK(big.width == 16 && big.height == 9);
    CHECK(big.rgba[0] == 12 && big.rgba[big.rgba.size() - 3] == 34);
}

// Real images, never in the repository: set IW4IRIS_IWI_SAMPLES to a folder
// of .iwi files extracted from an installation (and IW4IRIS_IWI_PNG_OUT to a
// folder to write each one as PNG for a visual check).
TEST_CASE("iwi: real installation samples decode and re-encode")
{
    const auto dir = Env("IW4IRIS_IWI_SAMPLES");
    if (!dir)
        return;
    const auto pngOut = Env("IW4IRIS_IWI_PNG_OUT");
    int decoded = 0;
    for (const auto& entry : std::filesystem::directory_iterator(*dir))
    {
        if (entry.path().extension() != ".iwi")
            continue;
        std::ifstream in(entry.path(), std::ios::binary);
        const std::vector<std::uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        std::string error;
        const auto header = iwi::ParseHeader(file, &error);
        CHECK_MSG(header.has_value(), entry.path().filename().string() + ": " + error);
        if (!header || !iwi::IsDecodable(header->format))
            continue;
        const auto image = iwi::Decode(file, &error);
        CHECK_MSG(image.has_value(), entry.path().filename().string() + ": " + error);
        if (!image)
            continue;
        ++decoded;
        // Re-encoding keeps the original's flags and size rule and the pixels.
        const auto again = iwi::EncodeRgba(*image, header->flags, iwi::HasQualityLevels(*header), header->version);
        CHECK(again.has_value());
        CHECK(iwi::Decode(*again)->rgba == image->rgba);
        // A replacement made from the texture itself is laid out exactly like
        // it when the format is kept (DXT1, DXT5, RGBA): same file size, same
        // quality-level sizes, same flags.
        if (!header->IsCubemap())
        {
            const auto r = textures::MakeReplacement(textures::FromHeader(*header), *image, &error);
            CHECK_MSG(r.has_value(), entry.path().filename().string() + ": " + error);
            const auto rh = iwi::ParseHeader(r->iwi, &error);
            CHECK_MSG(rh.has_value(), entry.path().filename().string() + ": " + error);
            CHECK(rh->flags == header->flags && rh->version == header->version);
            if (rh->format == header->format)
            {
                CHECK_MSG(r->iwi.size() == file.size(), entry.path().filename().string());
                for (int i = 0; i < 4; ++i)
                    CHECK(rh->sizeForPicmip[i] == header->sizeForPicmip[i]);
            }
        }
        if (pngOut)
        {
            const auto png = picture::EncodePng(*image);
            std::ofstream(std::filesystem::path(*pngOut) / (entry.path().stem().string() + ".png"), std::ios::binary)
                .write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
        }
    }
    CHECK(decoded > 0);
}
