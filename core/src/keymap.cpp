// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
#include "iris/keymap.hpp"

#include <algorithm>
#include <cctype>
#include <utility>

#include <nlohmann/json.hpp>

namespace iris
{
    namespace
    {
        using json = nlohmann::json;

        constexpr std::string_view kKeyNames[] = {
            "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T", "U",
            "V", "W", "X", "Y", "Z", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "F1", "F2", "F3", "F4", "F5",
            "F6", "F7", "F8", "F9", "F10", "F11", "F12", "Space", "Enter", "Escape", "Tab", "Backspace", "Delete",
            "Insert", "Home", "End", "PageUp", "PageDown", "Left", "Right", "Up", "Down", "Minus", "Equal",
            "LeftBracket", "RightBracket", "Backslash", "Slash", "Semicolon", "Apostrophe", "Comma", "Period",
            "GraveAccent", "Keypad0", "Keypad1", "Keypad2", "Keypad3", "Keypad4", "Keypad5", "Keypad6", "Keypad7",
            "Keypad8", "Keypad9", "KeypadAdd", "KeypadSubtract", "KeypadMultiply", "KeypadDivide", "KeypadDecimal",
            "KeypadEnter",
        };

        struct Symbol
        {
            std::string_view key;
            std::string_view shown;
        };
        constexpr Symbol kSymbols[] = {
            {"Minus", "-"},          {"Equal", "="},          {"LeftBracket", "["},     {"RightBracket", "]"},
            {"Backslash", "\\"},     {"Slash", "/"},          {"Semicolon", ";"},       {"Apostrophe", "'"},
            {"Comma", ","},          {"Period", "."},         {"GraveAccent", "`"},     {"KeypadAdd", "Num +"},
            {"KeypadSubtract", "Num -"}, {"KeypadMultiply", "Num *"}, {"KeypadDivide", "Num /"},
            {"KeypadDecimal", "Num ."}, {"KeypadEnter", "Num Enter"}, {"PageUp", "Page Up"},
            {"PageDown", "Page Down"}, {"Escape", "Esc"},     {"Delete", "Del"},
        };

        constexpr KeyActionInfo kActions[] = {
            {"file.new", "New project", "File"},
            {"file.open", "Open a project", "File"},
            {"file.save", "Save the project", "File"},
            {"edit.undo", "Undo", "Edit"},
            {"edit.redo", "Redo", "Edit"},
            {"edit.palette", "Command palette (search every action)", "Edit"},
            {"keys.copy", "Copy the selected keys", "Edit"},
            {"keys.paste", "Paste keys at the playhead", "Edit"},
            {"keys.delete", "Delete the selected keys", "Edit"},
            {"playback.toggle", "Play / pause", "Playback"},
            {"playback.frame-back", "One frame back", "Playback", KeyContext::Global, true},
            {"playback.frame-forward", "One frame forward", "Playback", KeyContext::Global, true},
            {"playback.second-back", "One second back", "Playback", KeyContext::Global, true},
            {"playback.second-forward", "One second forward", "Playback", KeyContext::Global, true},
            {"playback.go-in", "Go to the in point", "Playback"},
            {"playback.go-out", "Go to the out point", "Playback"},
            {"playback.go-start", "Go to the start", "Playback"},
            {"playback.go-end", "Go to the end", "Playback"},
            {"playback.previous-point", "Previous edit point (key, marker, cut, kill)", "Playback", KeyContext::Global, true},
            {"playback.next-point", "Next edit point (key, marker, cut, kill)", "Playback", KeyContext::Global, true},
            {"timeline.set-in", "Set the in point at the playhead", "Timeline"},
            {"timeline.set-out", "Set the out point at the playhead", "Timeline"},
            {"timeline.zoom-in", "Zoom the timeline in", "Timeline", KeyContext::Global, true},
            {"timeline.zoom-out", "Zoom the timeline out", "Timeline", KeyContext::Global, true},
            {"timeline.fit", "Fit the timeline", "Timeline"},
            {"timeline.marker", "Add a marker at the playhead", "Timeline"},
            {"timeline.graph", "Graph editor on / off", "Timeline"},
            {"camera.add-key", "Add a key from the view", "Camera"},
            {"camera.update-key", "Update the selected key from the view", "Camera"},
            {"camera.fly", "Fly the camera (again: stop)", "Camera"},
            {"camera.free-view", "Free view / back to the shot", "Camera"},
            {"camera.next", "Next camera", "Camera"},
            {"camera.select-1", "Camera 1", "Camera"},
            {"camera.select-2", "Camera 2", "Camera"},
            {"camera.select-3", "Camera 3", "Camera"},
            {"camera.select-4", "Camera 4", "Camera"},
            {"camera.select-5", "Camera 5", "Camera"},
            {"camera.select-6", "Camera 6", "Camera"},
            {"camera.select-7", "Camera 7", "Camera"},
            {"camera.select-8", "Camera 8", "Camera"},
            {"camera.select-9", "Camera 9", "Camera"},
            {"players.previous", "Previous player", "Camera"},
            {"players.next", "Next player", "Camera"},
            {"view.shortcuts", "Keyboard shortcuts window", "View"},
            {"object.duplicate", "Duplicate the selected object", "Object", KeyContext::Object},
            {"object.place", "Place the object on the ground", "Object", KeyContext::Object},
            {"object.move", "Move the object", "Object", KeyContext::Object},
            {"object.rotate", "Rotate the object", "Object", KeyContext::Object},
            {"object.scale", "Scale the object", "Object", KeyContext::Object},
            {"object.delete", "Delete the object", "Object", KeyContext::Object},
            {"object.deselect", "Deselect the object", "Object", KeyContext::Object},
            {"object.focus", "Look at the object", "Object", KeyContext::Object},
        };

        constexpr KeymapPreset kPresets[] = {
            {"iw4iris", "IW4Iris", "The default keys."},
            {"blender", "Blender-like",
             "I adds a key, Ctrl+Home / Ctrl+End set in / out, Shift+Left / Shift+Right jump to the start / end, "
             "F3 searches."},
            {"premiere", "Premiere-like", "I / O set in / out, Shift+I / Shift+O go to them."},
        };

        // Bindings as text: alternatives separated by '|', "" for none.
        struct Default
        {
            std::string_view action;
            std::string_view chords;
        };

        constexpr Default kIw4irisDefaults[] = {
            {"file.new", "Ctrl+N"},
            {"file.open", "Ctrl+O"},
            {"file.save", "Ctrl+S"},
            {"edit.undo", "Ctrl+Z"},
            {"edit.redo", "Ctrl+Shift+Z|Ctrl+Y"},
            {"edit.palette", "Ctrl+K|Ctrl+Shift+P"},
            {"keys.copy", "Ctrl+C"},
            {"keys.paste", "Ctrl+V"},
            {"keys.delete", "Delete"},
            {"playback.toggle", "Space"},
            {"playback.frame-back", "Left"},
            {"playback.frame-forward", "Right"},
            {"playback.second-back", "Shift+Left"},
            {"playback.second-forward", "Shift+Right"},
            {"playback.go-in", "Home"},
            {"playback.go-out", "End"},
            {"playback.go-start", "Shift+Home"},
            {"playback.go-end", "Shift+End"},
            {"playback.previous-point", "Up"},
            {"playback.next-point", "Down"},
            {"timeline.set-in", "I|B"},
            {"timeline.set-out", "O|N"},
            {"timeline.zoom-in", "Equal|KeypadAdd"},
            {"timeline.zoom-out", "Minus|KeypadSubtract"},
            {"timeline.fit", "Backslash"},
            {"timeline.marker", "M"},
            {"timeline.graph", "G"},
            {"camera.add-key", "K"},
            {"camera.update-key", "U"},
            {"camera.fly", "F"},
            {"camera.free-view", "V"},
            {"camera.next", "C"},
            {"camera.select-1", "1"},
            {"camera.select-2", "2"},
            {"camera.select-3", "3"},
            {"camera.select-4", "4"},
            {"camera.select-5", "5"},
            {"camera.select-6", "6"},
            {"camera.select-7", "7"},
            {"camera.select-8", "8"},
            {"camera.select-9", "9"},
            {"players.previous", "LeftBracket"},
            {"players.next", "RightBracket"},
            {"view.shortcuts", "Shift+Slash"},
            {"object.duplicate", "Ctrl+D"},
            {"object.place", "P"},
            {"object.move", "G"},
            {"object.rotate", "R"},
            {"object.scale", "S"},
            {"object.delete", "Delete"},
            {"object.deselect", "Escape"},
            {"object.focus", "F"},
        };

        // Differences from the IW4Iris keys.
        constexpr Default kBlender[] = {
            {"camera.add-key", "I"},
            {"timeline.set-in", "Ctrl+Home"},
            {"timeline.set-out", "Ctrl+End"},
            {"playback.go-start", "Shift+Left"},
            {"playback.go-end", "Shift+Right"},
            {"playback.second-back", ""},
            {"playback.second-forward", ""},
            {"edit.palette", "F3|Ctrl+K"},
        };
        constexpr Default kPremiere[] = {
            {"timeline.set-in", "I"},
            {"timeline.set-out", "O"},
            {"playback.go-in", "Shift+I|Home"},
            {"playback.go-out", "Shift+O|End"},
        };

        std::string Lower(std::string_view text)
        {
            std::string out(text);
            for (auto& c : out)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return out;
        }

        std::string Trim(std::string_view text)
        {
            while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())))
                text.remove_prefix(1);
            while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())))
                text.remove_suffix(1);
            return std::string(text);
        }

        std::vector<KeyChord> ParseList(std::string_view text)
        {
            std::vector<KeyChord> out;
            while (!text.empty())
            {
                const auto bar = text.find('|');
                const auto part = text.substr(0, bar);
                if (const auto chord = ParseChord(part))
                    out.push_back(*chord);
                if (bar == std::string_view::npos)
                    break;
                text.remove_prefix(bar + 1);
            }
            return out;
        }

        std::map<std::string, std::vector<KeyChord>, std::less<>> PresetBindings(std::string_view preset)
        {
            std::map<std::string, std::vector<KeyChord>, std::less<>> map;
            for (const auto& a : kActions)
                map[std::string(a.id)];
            for (const auto& d : kIw4irisDefaults)
                map[std::string(d.action)] = ParseList(d.chords);
            std::span<const Default> extra;
            if (preset == "blender")
                extra = kBlender;
            else if (preset == "premiere")
                extra = kPremiere;
            for (const auto& d : extra)
                map[std::string(d.action)] = ParseList(d.chords);
            return map;
        }

        bool KnownPreset(std::string_view id)
        {
            return std::any_of(std::begin(kPresets), std::end(kPresets), [&](const KeymapPreset& p) { return p.id == id; });
        }

        KeyContext ContextOf(std::string_view action)
        {
            const auto* info = FindKeyAction(action);
            return info ? info->context : KeyContext::Global;
        }
    }  // namespace

    std::span<const std::string_view> KeyNames() { return kKeyNames; }

    bool IsKnownKey(std::string_view key)
    {
        return std::find(std::begin(kKeyNames), std::end(kKeyNames), key) != std::end(kKeyNames);
    }

    std::optional<KeyChord> ParseChord(std::string_view text)
    {
        KeyChord chord;
        std::string rest = Trim(text);
        // Modifiers are prefixes ("Ctrl+", "Shift + "); what is left is the
        // key, which may itself contain '+' or a space ("Num +").
        for (bool found = true; found;)
        {
            found = false;
            const std::string lower = Lower(rest);
            for (const auto& [name, flag] : {std::pair<std::string_view, bool KeyChord::*>{"ctrl", &KeyChord::ctrl},
                                             {"control", &KeyChord::ctrl},
                                             {"shift", &KeyChord::shift},
                                             {"alt", &KeyChord::alt}})
            {
                if (!lower.starts_with(name))
                    continue;
                const std::string after = Trim(std::string_view(rest).substr(name.size()));
                if (after.size() < 2 || after.front() != '+')
                    continue;
                chord.*flag = true;
                rest = Trim(std::string_view(after).substr(1));
                found = true;
                break;
            }
        }
        if (rest.empty())
            return std::nullopt;
        const auto key = Lower(rest);
        for (const auto name : kKeyNames)
            if (Lower(name) == key)
            {
                chord.key = std::string(name);
                return chord;
            }
        for (const auto& s : kSymbols)
            if (Lower(s.shown) == key)
            {
                chord.key = std::string(s.key);
                return chord;
            }
        if (key.size() == 5 && key.starts_with("num ") && key[4] >= '0' && key[4] <= '9')
        {
            chord.key = std::string("Keypad") + key[4];
            return chord;
        }
        if (key == "+")
        {
            chord.key = "Equal";
            return chord;
        }
        return std::nullopt;
    }

    std::string FormatChord(const KeyChord& chord)
    {
        std::string out;
        if (chord.ctrl)
            out += "Ctrl+";
        if (chord.shift)
            out += "Shift+";
        if (chord.alt)
            out += "Alt+";
        return out + chord.key;
    }

    std::string DisplayChord(const KeyChord& chord)
    {
        std::string key = chord.key;
        for (const auto& s : kSymbols)
            if (s.key == chord.key)
                key = std::string(s.shown);
        if (chord.key.size() == 7 && chord.key.starts_with("Keypad"))
            key = "Num " + chord.key.substr(6);
        std::string out;
        if (chord.ctrl)
            out += "Ctrl+";
        if (chord.shift)
            out += "Shift+";
        if (chord.alt)
            out += "Alt+";
        return out + key;
    }

    std::span<const KeyActionInfo> KeyActions() { return kActions; }

    const KeyActionInfo* FindKeyAction(std::string_view id)
    {
        for (const auto& a : kActions)
            if (a.id == id)
                return &a;
        return nullptr;
    }

    std::span<const KeymapPreset> KeymapPresets() { return kPresets; }

    Keymap::Keymap() : bindings_(PresetBindings("iw4iris")) {}

    Keymap Keymap::FromPreset(std::string_view presetId)
    {
        Keymap k;
        k.preset_ = KnownPreset(presetId) ? std::string(presetId) : std::string("iw4iris");
        k.bindings_ = PresetBindings(k.preset_);
        return k;
    }

    const std::vector<KeyChord>& Keymap::Bindings(std::string_view action) const
    {
        static const std::vector<KeyChord> none;
        const auto it = bindings_.find(action);
        return it == bindings_.end() ? none : it->second;
    }

    std::vector<std::string> Keymap::ActionsFor(const KeyChord& chord, KeyContext context, std::string_view except) const
    {
        std::vector<std::string> out;
        if (chord.Empty())
            return out;
        for (const auto& [action, chords] : bindings_)
            if (action != except && ContextOf(action) == context &&
                std::find(chords.begin(), chords.end(), chord) != chords.end())
                out.push_back(action);
        return out;
    }

    void Keymap::Bind(std::string_view action, const KeyChord& chord)
    {
        if (!FindKeyAction(action) || chord.Empty())
            return;
        auto& list = bindings_[std::string(action)];
        if (std::find(list.begin(), list.end(), chord) == list.end())
            list.push_back(chord);
    }

    void Keymap::SetBinding(std::string_view action, std::size_t index, const KeyChord& chord)
    {
        if (!FindKeyAction(action) || chord.Empty())
            return;
        auto& list = bindings_[std::string(action)];
        // The same chord elsewhere in the list would be a duplicate.
        const auto existing = std::find(list.begin(), list.end(), chord);
        if (existing != list.end() && static_cast<std::size_t>(existing - list.begin()) != index)
            list.erase(existing);
        if (index < list.size())
            list[index] = chord;
        else
            list.push_back(chord);
    }

    void Keymap::Unbind(std::string_view action, const KeyChord& chord)
    {
        const auto it = bindings_.find(action);
        if (it == bindings_.end())
            return;
        auto& list = it->second;
        list.erase(std::remove(list.begin(), list.end(), chord), list.end());
    }

    void Keymap::TakeChord(std::string_view action, const KeyChord& chord)
    {
        for (const auto& other : ActionsFor(chord, ContextOf(action), action))
            Unbind(other, chord);
    }

    void Keymap::Swap(std::string_view action, std::size_t index, std::string_view otherAction, const KeyChord& chord)
    {
        const auto& mine = Bindings(action);
        const std::optional<KeyChord> old = index < mine.size() ? std::optional<KeyChord>(mine[index]) : std::nullopt;
        auto it = bindings_.find(otherAction);
        if (it != bindings_.end())
        {
            auto& theirs = it->second;
            const auto at = std::find(theirs.begin(), theirs.end(), chord);
            if (at != theirs.end())
            {
                if (old && std::find(theirs.begin(), theirs.end(), *old) == theirs.end())
                    *at = *old;
                else
                    theirs.erase(at);
            }
        }
        SetBinding(action, index, chord);
    }

    void Keymap::ResetAction(std::string_view action)
    {
        const auto defaults = PresetBindings(preset_);
        if (const auto it = defaults.find(action); it != defaults.end())
            bindings_[std::string(action)] = it->second;
    }

    bool Keymap::IsDefault(std::string_view action) const
    {
        const auto defaults = PresetBindings(preset_);
        const auto it = defaults.find(action);
        return it != defaults.end() && it->second == Bindings(action);
    }

    std::vector<std::pair<std::string, std::string>> Keymap::Conflicts() const
    {
        std::vector<std::pair<std::string, std::string>> out;
        for (auto a = bindings_.begin(); a != bindings_.end(); ++a)
            for (auto b = std::next(a); b != bindings_.end(); ++b)
            {
                if (ContextOf(a->first) != ContextOf(b->first))
                    continue;
                const bool shared = std::any_of(a->second.begin(), a->second.end(), [&](const KeyChord& c) {
                    return std::find(b->second.begin(), b->second.end(), c) != b->second.end();
                });
                if (shared)
                    out.emplace_back(a->first, b->first);
            }
        return out;
    }

    std::string Keymap::ToJson() const
    {
        const auto defaults = PresetBindings(preset_);
        json changed = json::object();
        for (const auto& [action, chords] : bindings_)
        {
            const auto it = defaults.find(action);
            if (it != defaults.end() && it->second == chords)
                continue;
            json list = json::array();
            for (const auto& c : chords)
                list.push_back(FormatChord(c));
            changed[action] = list;
        }
        return json{{"format", "iw4iris-keymap"}, {"version", 1}, {"preset", preset_}, {"bindings", changed}}.dump(2);
    }

    Keymap Keymap::FromJson(std::string_view text, std::vector<std::string>& warnings)
    {
        json doc = json::parse(text, nullptr, false);
        if (doc.is_discarded() || !doc.is_object())
        {
            warnings.push_back("The keys are not valid JSON; the IW4Iris keys are used.");
            return Keymap();
        }
        std::string preset = "iw4iris";
        if (const auto it = doc.find("preset"); it != doc.end() && it->is_string())
        {
            preset = it->get<std::string>();
            if (!KnownPreset(preset))
            {
                warnings.push_back("Unknown key preset \"" + preset + "\"; the IW4Iris keys are used.");
                preset = "iw4iris";
            }
        }
        Keymap k = FromPreset(preset);
        if (const auto it = doc.find("bindings"); it != doc.end() && it->is_object())
            for (const auto& [action, list] : it->items())
            {
                if (!FindKeyAction(action))
                {
                    warnings.push_back("Unknown action \"" + action + "\" skipped.");
                    continue;
                }
                if (!list.is_array())
                    continue;
                std::vector<KeyChord> chords;
                for (const auto& c : list)
                {
                    if (!c.is_string())
                        continue;
                    if (const auto chord = ParseChord(c.get<std::string>()))
                    {
                        if (std::find(chords.begin(), chords.end(), *chord) == chords.end())
                            chords.push_back(*chord);
                    }
                    else
                        warnings.push_back("Key \"" + c.get<std::string>() + "\" of " + action + " not understood.");
                }
                k.bindings_[action] = chords;
            }
        return k;
    }
}  // namespace iris
