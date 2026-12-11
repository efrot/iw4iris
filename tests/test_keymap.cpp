#include <algorithm>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "iris/keymap.hpp"
#include "test.hpp"

using namespace iris;

namespace
{
    KeyChord C(std::string_view text)
    {
        const auto chord = ParseChord(text);
        CHECK_MSG(chord.has_value(), std::string(text));
        return *chord;
    }
}  // namespace

TEST_CASE("keymap: actions, key names and every preset are consistent")
{
    std::set<std::string_view> ids;
    for (const auto& a : KeyActions())
    {
        CHECK(!a.id.empty());
        CHECK(!a.name.empty());
        CHECK(!a.category.empty());
        CHECK(ids.insert(a.id).second);
        CHECK(FindKeyAction(a.id) == &a);
    }
    CHECK(FindKeyAction("nope") == nullptr);
    for (const auto name : KeyNames())
        CHECK(IsKnownKey(name));
    CHECK(!IsKnownKey("Hyper"));

    for (const auto& p : KeymapPresets())
    {
        const auto k = Keymap::FromPreset(p.id);
        CHECK(k.Preset() == p.id);
        CHECK(k.Conflicts().empty());
        for (const auto& a : KeyActions())
            for (const auto& c : k.Bindings(a.id))
                CHECK(IsKnownKey(c.key));
    }
    // The keys the editor had before the keymap.
    const Keymap k;
    CHECK(k.Preset() == "iw4iris");
    CHECK(k.Bindings("edit.undo") == std::vector{C("Ctrl+Z")});
    CHECK(k.Bindings("edit.redo") == (std::vector{C("Ctrl+Shift+Z"), C("Ctrl+Y")}));
    CHECK(k.Bindings("timeline.set-in") == (std::vector{C("I"), C("B")}));
    CHECK(k.Bindings("view.shortcuts") == std::vector{C("Shift+Slash")});
    CHECK(k.Bindings("camera.select-9") == std::vector{C("9")});
    CHECK(k.Bindings("unknown.action").empty());
}

TEST_CASE("keymap: chords parse and print")
{
    for (const auto name : KeyNames())
        for (int mods = 0; mods < 8; ++mods)
        {
            KeyChord c;
            c.key = std::string(name);
            c.ctrl = (mods & 1) != 0;
            c.shift = (mods & 2) != 0;
            c.alt = (mods & 4) != 0;
            CHECK(ParseChord(FormatChord(c)) == c);
            CHECK(ParseChord(DisplayChord(c)) == c);
        }
    CHECK(C("ctrl+shift+z") == C("Ctrl+Shift+Z"));
    CHECK(C("Control+K").ctrl);
    CHECK(C("Ctrl+=").key == "Equal");
    CHECK(C("[").key == "LeftBracket");
    CHECK(C(" Shift + Home ").shift);
    CHECK(DisplayChord(C("LeftBracket")) == "[");
    CHECK(DisplayChord(C("Ctrl+KeypadAdd")) == "Ctrl+Num +");
    CHECK(DisplayChord(C("Keypad5")) == "Num 5");
    CHECK(FormatChord(C("ctrl+alt+f5")) == "Ctrl+Alt+F5");
    CHECK(!ParseChord("").has_value());
    CHECK(!ParseChord("Hyper+K").has_value());
    CHECK(!ParseChord("Ctrl+").has_value());
    CHECK(!ParseChord("Ctrl+Banana").has_value());
}

TEST_CASE("keymap: binding, conflicts, replace and swap")
{
    Keymap k;
    // M is the marker key: binding it to "add a key" is a conflict.
    CHECK(k.ActionsFor(C("M"), KeyContext::Global) == std::vector<std::string>{"timeline.marker"});
    k.Bind("camera.add-key", C("M"));
    CHECK(k.Bindings("camera.add-key") == (std::vector{C("K"), C("M")}));
    CHECK(k.Conflicts().size() == 1);
    CHECK(!k.IsDefault("camera.add-key"));

    // Replace: the marker loses M.
    k.TakeChord("camera.add-key", C("M"));
    CHECK(k.Bindings("timeline.marker").empty());
    CHECK(k.Conflicts().empty());
    k.ResetAction("timeline.marker");
    k.ResetAction("camera.add-key");
    CHECK(k == Keymap());

    // Contexts: G moves a selected object and toggles the graph editor
    // otherwise; that is not a conflict.
    CHECK(k.ActionsFor(C("G"), KeyContext::Object) == std::vector<std::string>{"object.move"});
    CHECK(k.ActionsFor(C("G"), KeyContext::Global) == std::vector<std::string>{"timeline.graph"});

    // Swap: "add a key" takes M, the marker gets K.
    k.Swap("camera.add-key", 0, "timeline.marker", C("M"));
    CHECK(k.Bindings("camera.add-key") == std::vector{C("M")});
    CHECK(k.Bindings("timeline.marker") == std::vector{C("K")});
    CHECK(k.Conflicts().empty());

    // SetBinding past the end adds; the same chord twice is kept once.
    k.SetBinding("camera.add-key", 5, C("Ctrl+Alt+K"));
    CHECK(k.Bindings("camera.add-key") == (std::vector{C("M"), C("Ctrl+Alt+K")}));
    k.SetBinding("camera.add-key", 0, C("Ctrl+Alt+K"));
    CHECK(k.Bindings("camera.add-key") == std::vector{C("Ctrl+Alt+K")});
    k.Unbind("camera.add-key", C("Ctrl+Alt+K"));
    CHECK(k.Bindings("camera.add-key").empty());
    k.Bind("camera.add-key", KeyChord{});  // an empty chord is ignored
    k.Bind("no.such.action", C("J"));
    CHECK(k.Bindings("camera.add-key").empty());
    CHECK(k.ActionsFor(C("J"), KeyContext::Global).empty());
}

TEST_CASE("keymap: presets differ where they say")
{
    const auto blender = Keymap::FromPreset("blender");
    CHECK(blender.Bindings("camera.add-key") == std::vector{C("I")});
    CHECK(blender.Bindings("timeline.set-in") == std::vector{C("Ctrl+Home")});
    CHECK(blender.Bindings("playback.go-start") == std::vector{C("Shift+Left")});
    CHECK(blender.Bindings("playback.second-back").empty());
    CHECK(blender.Bindings("edit.undo") == Keymap().Bindings("edit.undo"));
    const auto premiere = Keymap::FromPreset("premiere");
    CHECK(premiere.Bindings("timeline.set-in") == std::vector{C("I")});
    CHECK(premiere.Bindings("playback.go-in").front() == C("Shift+I"));
    CHECK(Keymap::FromPreset("nonsense").Preset() == "iw4iris");
}

TEST_CASE("keymap: only changes are saved, and they come back")
{
    std::vector<std::string> warnings;
    const Keymap defaults;
    const auto plain = defaults.ToJson();
    CHECK(plain.find("\"bindings\": {}") != std::string::npos);
    CHECK(Keymap::FromJson(plain, warnings) == defaults);
    CHECK(warnings.empty());

    auto k = Keymap::FromPreset("blender");
    k.Swap("camera.add-key", 0, "timeline.marker", C("M"));
    k.Unbind("playback.toggle", C("Space"));
    const auto text = k.ToJson();
    CHECK(text.find("timeline.marker") != std::string::npos);
    CHECK(text.find("edit.undo") == std::string::npos);
    CHECK(Keymap::FromJson(text, warnings) == k);
    CHECK(warnings.empty());

    // What a newer or hand-edited file may contain.
    const auto odd = Keymap::FromJson(
        R"({"preset": "maya", "bindings": {"no.such": ["K"], "camera.add-key": ["Ctrl+Banana", "J", "J"]}})", warnings);
    CHECK(odd.Preset() == "iw4iris");
    CHECK(odd.Bindings("camera.add-key") == std::vector{C("J")});
    CHECK(warnings.size() == 3);
    warnings.clear();
    CHECK(Keymap::FromJson("not json", warnings) == Keymap());
    CHECK(warnings.size() == 1);
}
