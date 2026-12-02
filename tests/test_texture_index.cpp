#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

#include <miniz.h>

#include "TextureIndex.hpp"
#include "iris/iwi.hpp"
#include "test.hpp"

using namespace iris::launcher;
namespace fs = std::filesystem;

namespace
{
    std::optional<std::string> EnvValue(const char* name)
    {
#if defined(_MSC_VER)
        char* value = nullptr;
        std::size_t length = 0;
        if (_dupenv_s(&value, &length, name) != 0 || !value)
            return std::nullopt;
        std::string out(value);
        std::free(value);
        return out.empty() ? std::nullopt : std::optional<std::string>(out);
#else
        const char* value = std::getenv(name);
        return value && *value ? std::optional<std::string>(value) : std::nullopt;
#endif
    }

    std::string Utf8(const fs::path& p)
    {
        const auto u8 = p.u8string();
        return std::string(u8.begin(), u8.end());
    }

    void WriteZip(const fs::path& file, const std::vector<std::pair<std::string, std::string>>& entries)
    {
        mz_zip_archive zip{};
        CHECK(mz_zip_writer_init_file(&zip, Utf8(file).c_str(), 0));
        for (const auto& [name, data] : entries)
            CHECK(mz_zip_writer_add_mem(&zip, name.c_str(), data.data(), data.size(), static_cast<mz_uint>(MZ_BEST_SPEED)));
        CHECK(mz_zip_writer_finalize_archive(&zip));
        mz_zip_writer_end(&zip);
    }

    std::string AsText(const std::optional<std::vector<std::uint8_t>>& bytes)
    {
        return bytes ? std::string(bytes->begin(), bytes->end()) : std::string("<none>");
    }
}  // namespace

TEST_CASE("texture index: archives in search order, the first one wins")
{
    const fs::path dir = fs::temp_directory_path() / "iw4iris-texture-index-test";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    WriteZip(dir / "iw_00.iwd", {{"images/a.iwi", "base"}, {"images/b.iwi", "only base"}, {"sound/x.wav", "no"}});
    WriteZip(dir / "iw_dlc5_00.iwd", {{"images/A.IWI", "map pack"}, {"images/sub/c.iwi", "not an image name"}});
    WriteZip(dir / "localized_english_iw00.iwd", {{"images/d.iwi", "localized"}});
    std::ofstream(dir / "broken.iwd") << "not a zip";
    std::ofstream(dir / "readme.txt") << "ignored";

    const auto index = texture_index::Build(dir);
    CHECK(index->archiveNames.size() == 3);
    CHECK(index->archiveNames[0] == "localized_english_iw00.iwd");
    CHECK(index->archiveNames[1] == "iw_dlc5_00.iwd");
    CHECK(index->archiveNames[2] == "iw_00.iwd");
    CHECK(index->unreadable.size() == 1 && index->unreadable[0] == "broken.iwd");
    CHECK(index->entries.size() == 3);  // a, b, d
    const auto* a = texture_index::Find(*index, "A");
    CHECK(a && a->name == "a" && a->sources.size() == 2);
    std::string error;
    CHECK(AsText(texture_index::Read(*index, a->sources[0], &error)) == "map pack");
    CHECK(AsText(texture_index::Read(*index, a->sources[1], &error)) == "base");
    const auto* b = texture_index::Find(*index, "b");
    CHECK(b && b->sources.size() == 1 && AsText(texture_index::Read(*index, b->sources[0], &error)) == "only base");
    CHECK(!texture_index::Find(*index, "c"));
    CHECK(!texture_index::Find(*index, "zzz"));
    CHECK(!texture_index::Read(*index, texture_index::Source{9, 0, 0}, &error));
    fs::remove_all(dir, ec);
}

// IW4IRIS_GAME_MAIN=<game>\main: the real installation's archives.
TEST_CASE("texture index: the real installation")
{
    const auto folder = EnvValue("IW4IRIS_GAME_MAIN");
    if (!folder)
        return;
    const auto started = std::chrono::steady_clock::now();
    const auto index = texture_index::Build(fs::path(*folder));
    const auto ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
    std::printf("      texture index: %zu textures in %zu archives, %lld ms\n", index->entries.size(),
                index->archives.size(), static_cast<long long>(ms));
    CHECK(index->unreadable.empty());
    CHECK(index->entries.size() > 15000);
    std::size_t several = 0;
    for (const auto& e : index->entries)
        several += e.sources.size() > 1 ? 1 : 0;
    std::printf("      %zu names are in more than one archive\n", several);
    const auto* sniper = texture_index::Find(*index, "weapon_cheytac_new_col");
    CHECK(sniper != nullptr);
    std::string error;
    const auto bytes = texture_index::Read(*index, sniper->sources.front(), &error);
    CHECK_MSG(bytes.has_value(), error);
    const auto header = iris::iwi::ParseHeader(*bytes, &error);
    CHECK_MSG(header.has_value(), error);
    CHECK(iris::iwi::Decode(*bytes).has_value());
}
