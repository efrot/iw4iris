// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
//
// Rebindable editor shortcuts: stable action IDs, key chords, presets
// (IW4Iris, Blender-like, Premiere-like), conflicts and the user's changes
// as JSON. The editor maps key names to its input library's keys; this
// module only knows names.
#pragma once

#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace iris
{
    // A key and the modifiers that must be held with it (exactly).
    struct KeyChord
    {
        std::string key{};  // canonical name: "A".."Z", "0".."9", "F1".."F12", "Space", "Left", "Equal", ...
        bool ctrl = false;
        bool shift = false;
        bool alt = false;
        bool operator==(const KeyChord&) const = default;
        bool Empty() const { return key.empty(); }
    };

    // Every key name a chord may use, in a stable order.
    std::span<const std::string_view> KeyNames();
    bool IsKnownKey(std::string_view key);

    // "Ctrl+Shift+Z" <-> chord. Parsing is case-insensitive for modifiers
    // and key names and accepts "Control", "Cmd" is not accepted (Windows).
    std::optional<KeyChord> ParseChord(std::string_view text);
    std::string FormatChord(const KeyChord& chord);
    // For people: "Ctrl+=", "[", "Shift+/" ...
    std::string DisplayChord(const KeyChord& chord);

    // Where an action listens. Object actions win over global ones while a
    // scene object is selected; conflicts only count within one context.
    enum class KeyContext
    {
        Global,
        Object,
    };

    struct KeyActionInfo
    {
        std::string_view id{};        // stable: saved in settings
        std::string_view name{};      // for the Controls page and the palette
        std::string_view category{};  // File, Edit, Playback, Timeline, Camera, View, Object
        KeyContext context = KeyContext::Global;
        bool repeat = false;        // fires again while the key is held
    };

    std::span<const KeyActionInfo> KeyActions();
    const KeyActionInfo* FindKeyAction(std::string_view id);

    struct KeymapPreset
    {
        std::string_view id{};
        std::string_view name{};
        std::string_view description{};
    };
    std::span<const KeymapPreset> KeymapPresets();

    class Keymap
    {
       public:
        // The IW4Iris preset.
        Keymap();
        static Keymap FromPreset(std::string_view presetId);

        const std::string& Preset() const { return preset_; }
        const std::vector<KeyChord>& Bindings(std::string_view action) const;

        // The actions of `context` bound to `chord`, except `except`.
        std::vector<std::string> ActionsFor(const KeyChord& chord, KeyContext context,
                                            std::string_view except = {}) const;

        // Adds a binding (nothing if it is already there). Other actions
        // keep the chord: check ActionsFor first and decide.
        void Bind(std::string_view action, const KeyChord& chord);
        // Replaces the binding at `index` (or adds it when index is past the end).
        void SetBinding(std::string_view action, std::size_t index, const KeyChord& chord);
        void Unbind(std::string_view action, const KeyChord& chord);
        // Takes `chord` from every other action of the same context.
        void TakeChord(std::string_view action, const KeyChord& chord);
        // Gives `action` the bindings `chord` had at `otherAction` and the
        // other one the old binding at `index` (a swap of two chords).
        void Swap(std::string_view action, std::size_t index, std::string_view otherAction, const KeyChord& chord);

        void ResetAction(std::string_view action);  // to the preset's bindings
        bool IsDefault(std::string_view action) const;

        // Actions whose chords collide within a context (for a warning).
        std::vector<std::pair<std::string, std::string>> Conflicts() const;

        // {"preset": "...", "bindings": {"action": ["Ctrl+Z", ...]}} with only
        // the actions that differ from the preset.
        std::string ToJson() const;
        // Unknown actions and unparsable chords are skipped with a warning;
        // an unknown preset falls back to IW4Iris.
        static Keymap FromJson(std::string_view text, std::vector<std::string>& warnings);

        bool operator==(const Keymap&) const = default;

       private:
        std::string preset_ = "iw4iris";
        std::map<std::string, std::vector<KeyChord>, std::less<>> bindings_;
    };
}  // namespace iris
