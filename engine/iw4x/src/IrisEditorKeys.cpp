// IW4Iris - Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
//
// Rebindable shortcuts: key names (iris/keymap) to Dear ImGui keys, the
// check every shortcut goes through, Settings -> Controls (search, press
// to bind, conflicts with swap / replace, reset, presets, copy / paste as
// JSON) and the keyboard shortcuts window, which lists the keymap.
#include "EditorInternal.hpp"

#include <iris/keymap.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <utility>

namespace IW4Iris::Editor
{
  namespace
  {
    const std::vector<std::pair<std::string_view, ImGuiKey>>& KeyTable()
    {
      static const auto table = [] {
        std::vector<std::pair<std::string_view, ImGuiKey>> t;
        for (const auto name : iris::KeyNames())
        {
          ImGuiKey key = ImGuiKey_None;
          if (name.size() == 1 && name[0] >= 'A' && name[0] <= 'Z')
            key = static_cast<ImGuiKey>(ImGuiKey_A + (name[0] - 'A'));
          else if (name.size() == 1 && name[0] >= '0' && name[0] <= '9')
            key = static_cast<ImGuiKey>(ImGuiKey_0 + (name[0] - '0'));
          else if (name.size() >= 2 && name[0] == 'F' && std::isdigit(static_cast<unsigned char>(name[1])))
            key = static_cast<ImGuiKey>(ImGuiKey_F1 + (std::atoi(std::string(name.substr(1)).c_str()) - 1));
          else if (name.size() == 7 && name.starts_with("Keypad") && std::isdigit(static_cast<unsigned char>(name[6])))
            key = static_cast<ImGuiKey>(ImGuiKey_Keypad0 + (name[6] - '0'));
          else
          {
            static const std::pair<std::string_view, ImGuiKey> named[] = {
              {"Space", ImGuiKey_Space}, {"Enter", ImGuiKey_Enter}, {"Escape", ImGuiKey_Escape}, {"Tab", ImGuiKey_Tab},
              {"Backspace", ImGuiKey_Backspace}, {"Delete", ImGuiKey_Delete}, {"Insert", ImGuiKey_Insert},
              {"Home", ImGuiKey_Home}, {"End", ImGuiKey_End}, {"PageUp", ImGuiKey_PageUp}, {"PageDown", ImGuiKey_PageDown},
              {"Left", ImGuiKey_LeftArrow}, {"Right", ImGuiKey_RightArrow}, {"Up", ImGuiKey_UpArrow},
              {"Down", ImGuiKey_DownArrow}, {"Minus", ImGuiKey_Minus}, {"Equal", ImGuiKey_Equal},
              {"LeftBracket", ImGuiKey_LeftBracket}, {"RightBracket", ImGuiKey_RightBracket},
              {"Backslash", ImGuiKey_Backslash}, {"Slash", ImGuiKey_Slash}, {"Semicolon", ImGuiKey_Semicolon},
              {"Apostrophe", ImGuiKey_Apostrophe}, {"Comma", ImGuiKey_Comma}, {"Period", ImGuiKey_Period},
              {"GraveAccent", ImGuiKey_GraveAccent}, {"KeypadAdd", ImGuiKey_KeypadAdd},
              {"KeypadSubtract", ImGuiKey_KeypadSubtract}, {"KeypadMultiply", ImGuiKey_KeypadMultiply},
              {"KeypadDivide", ImGuiKey_KeypadDivide}, {"KeypadDecimal", ImGuiKey_KeypadDecimal},
              {"KeypadEnter", ImGuiKey_KeypadEnter},
            };
            for (const auto& [n, k] : named)
              if (n == name)
                key = k;
          }
          if (key != ImGuiKey_None)
            t.emplace_back(name, key);
        }
        return t;
      }();
      return table;
    }

    ImGuiKey KeyFromName(std::string_view name)
    {
      for (const auto& [n, k] : KeyTable())
        if (n == name)
          return k;
      return ImGuiKey_None;
    }

    // Settings -> Controls state.
    struct KeyCapture
    {
      std::string action;       // waiting for a key for this action ...
      std::size_t index = 0;    // ... at this binding (past the end: a new one)
      iris::KeyChord pending;   // pressed, but used by other actions
      std::vector<std::string> conflicts;
      bool open = false;
    } capture;

    int captureFrame = -10;     // the last frame the "press a key" window was open
    std::string search;
    std::string pendingPreset;  // a preset switch waiting for "replace my keys?"

    std::string ActionName(std::string_view id)
    {
      const auto* a = iris::FindKeyAction(id);
      return a ? std::string(a->name) : std::string(id);
    }

    bool Matches(const iris::Keymap& map, const iris::KeyActionInfo& a, const std::string& query)
    {
      if (query.empty())
        return true;
      auto lower = [](std::string_view text) {
        std::string out(text);
        for (auto& ch : out)
          ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return out;
      };
      const std::string q = lower(query);
      if (lower(a.name).find(q) != std::string::npos || lower(a.id).find(q) != std::string::npos ||
          lower(a.category).find(q) != std::string::npos)
        return true;
      for (const auto& c : map.Bindings(a.id))
        if (lower(iris::DisplayChord(c)) == q || lower(iris::FormatChord(c)) == q)
          return true;
      return false;
    }

    // The chord being pressed now (a non-modifier key with the modifiers
    // held), if any.
    std::optional<iris::KeyChord> PressedChord()
    {
      const auto& io = ImGui::GetIO();
      for (const auto& [name, key] : KeyTable())
        if (ImGui::IsKeyPressed(key, false))
        {
          iris::KeyChord c;
          c.key = std::string(name);
          c.ctrl = io.KeyCtrl;
          c.shift = io.KeyShift;
          c.alt = io.KeyAlt;
          return c;
        }
      return std::nullopt;
    }

    void Changed(Session& s, const std::string& what)
    {
      SaveSettings(s);
      Notify(what);
    }

    // The "press a key" window and, when the key is taken, the choice.
    void DrawCapture(Session& s)
    {
      auto& map = s.settings.keymap;
      if (capture.open)
      {
        ImGui::OpenPopup("Press a key###keycapture");
        capture.open = false;
      }
      ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 26, 0));
      if (!ImGui::BeginPopupModal("Press a key###keycapture", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
      {
        // Closed some other way (the panel went away): stop waiting, or
        // every shortcut would stay off.
        capture = {};
        return;
      }
      captureFrame = ImGui::GetFrameCount();
      const auto* info = iris::FindKeyAction(capture.action);
      if (capture.conflicts.empty())
      {
        ImGui::TextWrapped("Press the key (with Ctrl, Shift or Alt if you like) for: %s", ActionName(capture.action).c_str());
        ImGui::TextDisabled("Esc cancels.");
        const auto chord = PressedChord();
        if (chord && chord->key == "Escape" && !chord->ctrl && !chord->shift && !chord->alt)
        {
          capture.action.clear();
          ImGui::CloseCurrentPopup();
        }
        else if (chord && info)
        {
          const auto others = map.ActionsFor(*chord, info->context, capture.action);
          if (others.empty())
          {
            map.SetBinding(capture.action, capture.index, *chord);
            Changed(s, ActionName(capture.action) + ": " + iris::DisplayChord(*chord));
            capture.action.clear();
            ImGui::CloseCurrentPopup();
          }
          else
          {
            capture.pending = *chord;
            capture.conflicts = others;
          }
        }
        if (ImGui::Button("Cancel"))
        {
          capture.action.clear();
          ImGui::CloseCurrentPopup();
        }
      }
      else
      {
        std::string users;
        for (const auto& o : capture.conflicts)
          users += (users.empty() ? "" : ", ") + ActionName(o);
        ImGui::TextWrapped("%s is already used by: %s.", iris::DisplayChord(capture.pending).c_str(), users.c_str());
        const auto& mine = map.Bindings(capture.action);
        const bool canSwap = capture.conflicts.size() == 1 && capture.index < mine.size();
        if (canSwap)
        {
          if (ImGui::Button("Swap"))
          {
            map.Swap(capture.action, capture.index, capture.conflicts.front(), capture.pending);
            Changed(s, "Swapped: " + ActionName(capture.action) + " and " + ActionName(capture.conflicts.front()));
            capture = {};
            ImGui::CloseCurrentPopup();
          }
          ImGui::SetItemTooltip("%s gets %s; %s gets %s.", ActionName(capture.action).c_str(),
                                iris::DisplayChord(capture.pending).c_str(), ActionName(capture.conflicts.front()).c_str(),
                                iris::DisplayChord(mine[capture.index]).c_str());
          ImGui::SameLine();
        }
        if (ImGui::Button("Replace"))
        {
          map.TakeChord(capture.action, capture.pending);
          map.SetBinding(capture.action, capture.index, capture.pending);
          Changed(s, ActionName(capture.action) + ": " + iris::DisplayChord(capture.pending) + " (taken from " + users + ")");
          capture = {};
          ImGui::CloseCurrentPopup();
        }
        ImGui::SetItemTooltip("The other action(s) lose this key.");
        ImGui::SameLine();
        if (ImGui::Button("Try another key"))
          capture.conflicts.clear();
        ImGui::SameLine();
        if (ImGui::Button("Cancel"))
        {
          capture = {};
          ImGui::CloseCurrentPopup();
        }
      }
      ImGui::EndPopup();
    }
  }  // namespace

  bool ActionPressed(const Session& s, std::string_view action)
  {
    if (CapturingKey())
      return false;
    const auto& io = ImGui::GetIO();
    const auto* info = iris::FindKeyAction(action);
    const bool repeat = info && info->repeat;
    for (const auto& c : s.settings.keymap.Bindings(action))
    {
      if (io.KeyCtrl != c.ctrl || io.KeyShift != c.shift || io.KeyAlt != c.alt)
        continue;
      const ImGuiKey key = KeyFromName(c.key);
      if (key != ImGuiKey_None && ImGui::IsKeyPressed(key, repeat))
        return true;
    }
    return false;
  }

  std::string ShortcutText(const Session& s, std::string_view action)
  {
    const auto& b = s.settings.keymap.Bindings(action);
    return b.empty() ? std::string() : iris::DisplayChord(b.front());
  }

  void ShowControls()
  {
    Shown(Panel::Settings) = true;
    Ui().openControls = true;
    Ui().focusNext.push_back(Panel::Settings);
  }

  bool CapturingKey()
  {
    // Only while the window is actually on screen.
    return !capture.action.empty() && ImGui::GetFrameCount() - captureFrame <= 2;
  }

  void DrawControlsSettings(Session& s)
  {
    auto& map = s.settings.keymap;
    ImGui::PushID("controls");
    // Preset.
    const auto presets = iris::KeymapPresets();
    const auto current = std::find_if(presets.begin(), presets.end(), [&](const iris::KeymapPreset& p) { return p.id == map.Preset(); });
    if (ImGui::BeginCombo("Keys like", current != presets.end() ? std::string(current->name).c_str() : "IW4Iris"))
    {
      for (const auto& p : presets)
      {
        if (ImGui::Selectable(std::string(p.name).c_str(), p.id == map.Preset()) && p.id != map.Preset())
          pendingPreset = std::string(p.id);
        ImGui::SetItemTooltip("%s", std::string(p.description).c_str());
      }
      ImGui::EndCombo();
    }
    bool changed = false;
    for (const auto& a : iris::KeyActions())
      changed |= !map.IsDefault(a.id);
    if (!pendingPreset.empty())
    {
      if (!changed)
      {
        map = iris::Keymap::FromPreset(pendingPreset);
        pendingPreset.clear();
        Changed(s, "Keys: " + std::string(map.Preset()));
      }
      else
        ImGui::OpenPopup("Replace your keys?");
    }
    if (ImGui::BeginPopupModal("Replace your keys?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
      ImGui::TextUnformatted("Switching the preset replaces the keys you changed.");
      if (ImGui::Button("Switch"))
      {
        map = iris::Keymap::FromPreset(pendingPreset);
        pendingPreset.clear();
        Changed(s, "Keys: " + std::string(map.Preset()));
        ImGui::CloseCurrentPopup();
      }
      ImGui::SameLine();
      if (ImGui::Button("Cancel"))
      {
        pendingPreset.clear();
        ImGui::CloseCurrentPopup();
      }
      ImGui::EndPopup();
    }

    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##search", "Search an action or a key (for example: marker, Ctrl+K)", &search);
    if (ImGui::Button("Reset all"))
    {
      map = iris::Keymap::FromPreset(map.Preset());
      Changed(s, "Keys reset");
    }
    ImGui::SameLine();
    if (ImGui::Button("Copy keys"))
    {
      ImGui::SetClipboardText(map.ToJson().c_str());
      Notify("Keys copied as JSON (only your changes and the preset)");
    }
    ImGui::SetItemTooltip("Copies your keys as JSON, to keep them or give them to someone.");
    ImGui::SameLine();
    if (ImGui::Button("Paste keys"))
    {
      const char* text = ImGui::GetClipboardText();
      const std::string clip = text ? text : "";
      // Only something copied with "Copy keys": anything else would reset
      // the keys to a preset.
      if (!nlohmann::json::accept(clip) || clip.find("iw4iris-keymap") == std::string::npos)
        Notify("The clipboard holds no keys copied with Copy keys");
      else
      {
        std::vector<std::string> warnings;
        map = iris::Keymap::FromJson(clip, warnings);
        SaveSettings(s);
        Notify(warnings.empty() ? std::string("Keys pasted") : "Keys pasted; " + warnings.front());
      }
    }
    ImGui::SetItemTooltip("Reads keys copied with Copy keys (from the clipboard).");

    if (const auto conflicts = map.Conflicts(); !conflicts.empty())
    {
      ImGui::PushTextWrapPos(0.0f);
      for (const auto& [a, b] : conflicts)
        ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.35f, 1.0f), "%s and %s share a key: only one of them works.",
                           ActionName(a).c_str(), ActionName(b).c_str());
      ImGui::PopTextWrapPos();
    }

    if (ImGui::BeginTable("##keymap", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
    {
      ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch, 2.0f);
      ImGui::TableSetupColumn("Keys", ImGuiTableColumnFlags_WidthStretch, 2.0f);
      ImGui::TableSetupColumn("##reset", ImGuiTableColumnFlags_WidthFixed);
      std::string_view category;
      for (const auto& a : iris::KeyActions())
      {
        if (!Matches(map, a, search))
          continue;
        if (a.category != category)
        {
          category = a.category;
          ImGui::TableNextRow();
          ImGui::TableNextColumn();
          ImGui::TextDisabled("%s", std::string(category).c_str());
        }
        ImGui::PushID(a.id.data(), a.id.data() + a.id.size());
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(std::string(a.name).c_str());
        if (a.context == iris::KeyContext::Object)
          ImGui::SetItemTooltip("While a scene object is selected (it wins over the same key elsewhere).");
        ImGui::TableNextColumn();
        const auto& chords = map.Bindings(a.id);
        for (std::size_t i = 0; i < chords.size(); ++i)
        {
          ImGui::PushID(static_cast<int>(i));
          if (ImGui::SmallButton(iris::DisplayChord(chords[i]).c_str()))
          {
            capture = {};
            capture.action = std::string(a.id);
            capture.index = i;
            capture.open = true;
          }
          ImGui::SetItemTooltip("Click and press a new key. Right-click to remove it.");
          if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
          {
            const auto chord = chords[i];
            map.Unbind(a.id, chord);
            Changed(s, std::string(a.name) + ": " + iris::DisplayChord(chord) + " removed");
            ImGui::PopID();
            break;
          }
          ImGui::SameLine();
          ImGui::PopID();
        }
        if (ImGui::SmallButton("+"))
        {
          capture = {};
          capture.action = std::string(a.id);
          capture.index = chords.size();
          capture.open = true;
        }
        ImGui::SetItemTooltip("Add another key");
        ImGui::TableNextColumn();
        if (!map.IsDefault(a.id))
        {
          if (ImGui::SmallButton("Reset"))
          {
            map.ResetAction(a.id);
            Changed(s, std::string(a.name) + ": reset");
          }
        }
        ImGui::PopID();
      }
      ImGui::EndTable();
    }
    ImGui::TextDisabled("Flying (W A S D, Q / E, Space / Ctrl, Shift / Alt) and F1 are not rebindable yet.");
    DrawCapture(s);
    ImGui::PopID();
  }

  void DrawShortcutsList(Session& s)
  {
    const auto& map = s.settings.keymap;
    auto row = [](const std::string& keys, const char* what) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::TextColored(CurrentPalette().accent, "%s", keys.c_str());
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(what);
    };
    if (ImGui::Button("Change the keys ..."))
      ShowControls();
    ImGui::SameLine();
    ImGui::TextDisabled("Keys: %s", map.Preset().c_str());
    if (ImGui::BeginTable("##keys", 2, ImGuiTableFlags_RowBg))
    {
      row("F1", "Show / hide the editor");
      std::string_view category;
      for (const auto& a : iris::KeyActions())
      {
        const auto& chords = map.Bindings(a.id);
        if (chords.empty())
          continue;
        if (a.category != category)
        {
          category = a.category;
          ImGui::TableNextRow();
          ImGui::TableNextColumn();
          ImGui::TextDisabled("%s", std::string(category).c_str());
        }
        std::string keys;
        for (const auto& c : chords)
          keys += (keys.empty() ? "" : " / ") + iris::DisplayChord(c);
        row(keys, std::string(a.name).c_str());
      }
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::TextDisabled("Mouse and flying");
      row("Timeline: click / drag", "Move the playhead (ruler or empty rows)");
      row("Timeline: wheel", "Zoom (Shift: scroll sideways, Ctrl or over names: scroll rows)");
      row("Timeline: middle drag", "Scroll the timeline");
      row("Alt while dragging", "Ignore the magnet (move freely)");
      row("Right mouse", "Hold to fly the free camera (Esc also stops flying)");
      row("W A S D", "Move (Space up, Ctrl down)");
      row("Q / E", "Roll");
      row("Shift / Alt", "Faster / slower");
      row("Wheel (flying)", "Zoom (field of view)");
      ImGui::EndTable();
    }
  }
}
