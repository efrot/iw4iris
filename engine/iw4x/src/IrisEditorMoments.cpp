// IW4Iris - Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
//
// The Moments panel: kills (from the game's obituaries), deaths, respawns,
// players joining and leaving (inferred, marked approximate when frames
// were skipped), and trickshot candidates with their evidence and a
// confidence. Moments fill in while the demo plays; "Find all moments"
// plays the whole demo fast once. One click jumps to a moment, makes a
// clip of it (the default margins from the settings, or the moment's own),
// or builds an editable cinematic (in / out, marker, slow motion, chase
// and eyes cuts on the shooter). Moments can be starred and rated (saved
// in the project), filtered, and the filtered ones queued for rendering.
#include "EditorInternal.hpp"
#include "Runtime.hpp"

#include <iris/moments.hpp>

#include <algorithm>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

namespace IW4Iris::Editor
{
  namespace
  {
    struct MomentsUi
    {
      iris::MomentFilter filter;
    } panel;

    iris::ClipRoll Roll(const Session& s)
    {
      return {s.settings.momentPreRoll, s.settings.momentPostRoll};
    }

    const iris::MomentMark* MarkOf(const Session& s, const iris::Moment& m)
    {
      const auto it = s.project.momentMarks.find(iris::MomentKey(m));
      return it == s.project.momentMarks.end() ? nullptr : &it->second;
    }

    void MakeTrickshotCinematic(Session& s, const iris::Moment& m);

    // Drops a mark that no longer notes anything (keeps the file small).
    void Tidy(Session& s, const std::string& key)
    {
      const auto it = s.project.momentMarks.find(key);
      if (it != s.project.momentMarks.end() && it->second == iris::MomentMark{})
        s.project.momentMarks.erase(it);
    }

    const char* IconOf(iris::MomentKind k)
    {
      switch (k)
      {
        case iris::MomentKind::Kill: return Icons::CROSSHAIRS;
        case iris::MomentKind::Death: return Icons::TIMES;
        case iris::MomentKind::Respawn: return Icons::SYNC;
        case iris::MomentKind::Joined:
        case iris::MomentKind::Left: return Icons::USER;
        case iris::MomentKind::Trickshot: return Icons::STAR;
      }
      return Icons::INFO;
    }

    std::string Describe(const iris::Moment& m)
    {
      switch (m.kind)
      {
        case iris::MomentKind::Kill: return m.detail;
        case iris::MomentKind::Death: return m.player + " died";
        case iris::MomentKind::Respawn: return m.player + " spawned";
        case iris::MomentKind::Joined: return m.player + " is in the game";
        case iris::MomentKind::Left: return m.player + " left";
        case iris::MomentKind::Trickshot: return m.detail;
      }
      return m.detail;
    }

    std::optional<double> ToTimeline(const Session& s, int serverTime)
    {
      return MomentTimelineTime(s, serverTime);
    }

    void AddMomentMarker(Session& s, double time, const std::string& name, const char* kind, const char* color)
    {
      iris::Marker m;
      m.id = iris::MakeUniqueId(s.project, "marker");
      m.time = time;
      m.name = name;
      m.kind = kind;
      m.color = color;
      s.project.markers.push_back(m);
      std::sort(s.project.markers.begin(), s.project.markers.end(),
                [](const iris::Marker& a, const iris::Marker& b) { return a.time < b.time; });
    }

    // In / out around the moment (its clip margins) and a marker on it.
    bool MakeClip(Session& s, const iris::Moment& m, bool commit)
    {
      const auto range = iris::MomentClipRange(m, Roll(s), MarkOf(s, m));
      const auto a = ToTimeline(s, range.first), b = ToTimeline(s, range.second), at = ToTimeline(s, m.serverTime);
      if (!a || !b || !at)
      {
        Notify("The demo's start time is not known yet: play the demo for a moment");
        return false;
      }
      auto& tl = s.project.timeline;
      if (*b > tl.end)
      {
        tl.end = *b;
        tl.Normalize();
      }
      tl.inPoint = std::clamp(*a, tl.start, tl.end);
      tl.outPoint = std::clamp(*b, tl.inPoint, tl.end);
      tl.Normalize();
      AddMomentMarker(s, *at, Describe(m), m.kind == iris::MomentKind::Trickshot ? "trickshot" : "kill",
                      m.kind == iris::MomentKind::Trickshot ? "#F2C14E" : "#E5484D");
      if (commit)
      {
        s.Commit("Clip of a moment");
        RequestSeek(s, tl.inPoint);
      }
      return true;
    }

    // One render job per moment, each over its clip (the project's
    // recording settings).
    int QueueMoments(Session& s, const std::vector<const iris::Moment*>& moments)
    {
      int added = 0;
      int n = 0;
      for (const auto* m : moments)
      {
        ++n;
        const auto range = iris::MomentClipRange(*m, Roll(s), MarkOf(s, *m));
        const auto a = ToTimeline(s, range.first), b = ToTimeline(s, range.second);
        if (!a || !b || *b <= *a)
          continue;
        iris::RenderJob job;
        job.id = iris::MakeUniqueId(s.project, "job");
        char number[16];
        std::snprintf(number, sizeof(number), "%02d", n);
        job.name = s.project.name + " moment " + number + ": " + Describe(*m);
        job.cameraId = s.project.useCameraCuts ? std::string() : s.project.activeCameraId;
        job.settings = s.project.recording;
        job.settings.range = iris::RangeMode::Custom;
        job.settings.customStart = std::max(0.0, *a);
        job.settings.customEnd = *b;
        const std::string pattern = job.settings.namePattern.empty() ? std::string("{project}_{pass}") : job.settings.namePattern;
        job.settings.namePattern = pattern + "_moment" + number;
        s.project.renderQueue.push_back(job);
        ++added;
      }
      return added;
    }

    // Star, rating and own clip margins of a moment (its context menu).
    void MarkMenu(Session& s, const iris::Moment& m)
    {
      const std::string key = iris::MomentKey(m);
      auto& mark = s.project.momentMarks[key];
      bool changed = false;
      if (ImGui::MenuItem("Favourite", nullptr, mark.favourite))
      {
        mark.favourite = !mark.favourite;
        changed = true;
      }
      if (ImGui::BeginMenu("Rating"))
      {
        for (int r = 0; r <= 5; ++r)
          if (ImGui::MenuItem(r == 0 ? "None" : std::string(static_cast<std::size_t>(r), '*').c_str(), nullptr, mark.rating == r))
          {
            mark.rating = r;
            changed = true;
          }
        ImGui::EndMenu();
      }
      ImGui::SeparatorText("Clip margins");
      bool own = mark.pre >= 0.0 || mark.post >= 0.0;
      if (ImGui::Checkbox("Own margins for this moment", &own))
      {
        mark.pre = own ? s.settings.momentPreRoll : -1.0;
        mark.post = own ? s.settings.momentPostRoll : -1.0;
        changed = true;
      }
      if (own)
      {
        double pre = mark.pre >= 0.0 ? mark.pre : s.settings.momentPreRoll;
        double post = mark.post >= 0.0 ? mark.post : s.settings.momentPostRoll;
        if (SliderDouble("Before", &pre, 0.0, 20.0, "%.1f s"))
        {
          mark.pre = pre;
          changed = true;
        }
        if (SliderDouble("After", &post, 0.0, 20.0, "%.1f s"))
        {
          mark.post = post;
          changed = true;
        }
      }
      ImGui::Separator();
      if (ImGui::MenuItem("Make clip"))
        MakeClip(s, m, true);
      if (m.kind == iris::MomentKind::Kill || m.kind == iris::MomentKind::Trickshot)
        if (ImGui::MenuItem("Make cinematic"))
          MakeTrickshotCinematic(s, m);
      if (ImGui::MenuItem("Queue for rendering"))
        if (QueueMoments(s, {&m}) > 0)
        {
          s.Commit("Queue a moment");
          Notify("Queued: see the Render Queue panel");
        }
      Tidy(s, key);
      if (changed)
        s.Commit("Mark a moment", true);
    }

    // A star in front of a moment's row: click to (un)star.
    void StarButton(Session& s, const iris::Moment& m)
    {
      const auto* mark = MarkOf(s, m);
      const bool fav = mark && mark->favourite;
      if (ImGui::SmallButton(fav ? Icons::STAR : "-"))
      {
        const std::string key = iris::MomentKey(m);
        s.project.momentMarks[key].favourite = !fav;
        Tidy(s, key);
        s.Commit(fav ? "Unstar a moment" : "Star a moment");
      }
      ImGui::SetItemTooltip(fav ? "A favourite (saved in the project). Click to remove the star."
                                : "Click to star it (saved in the project). Right-click the moment for a rating and "
                                  "its own clip margins.");
      ImGui::SameLine();
    }

    // An editable trickshot cinematic: slow motion around the kill, the
    // clip, a chase camera on the shooter, their eyes for the shot.
    void MakeTrickshotCinematic(Session& s, const iris::Moment& m)
    {
      if (!s.status.demoFirstServerTime)
      {
        Notify("The demo's start time is not known yet: play the demo for a moment");
        return;
      }
      const double scene = (m.serverTime - *s.status.demoFirstServerTime) / 1000.0 + s.status.sceneShift;
      const double kill = iris::AddSlowMotion(s.project.timeRemap, scene, 0.3, 2.0,
                                              std::max(s.project.timeline.end, scene) * 4.0 + 60.0);
      if (!MakeClip(s, m, false))
        return;
      const auto* shooter = s.players.Resolve(m.player, -1);
      const int slot = shooter ? shooter->clientNum : -1;
      const bool recording = shooter && shooter->recording;
      const std::string chase = MakePlayerCamera(s, m.player, slot, recording, iris::CameraMode::Chase);
      const std::string eyes = MakePlayerCamera(s, m.player, slot, recording, iris::CameraMode::PlayerEyes);
      auto& p = s.project;
      p.cuts.AddCut({p.timeline.inPoint, chase, CutAngle(s)});
      p.cuts.AddCut({std::max(p.timeline.inPoint, kill - 0.4), eyes, CutAngle(s)});
      p.cuts.AddCut({std::min(p.timeline.outPoint, kill + 1.0), chase, CutAngle(s)});
      p.useCameraCuts = true;
      ShowShot(s);
      s.Commit("Trickshot cinematic");
      RequestSeek(s, p.timeline.inPoint);
      Notify("Trickshot cinematic: slow motion, chase and eyes cuts on " + m.player +
             ". Everything is editable on the timeline.");
    }
  }  // namespace

  // Server time -> timeline time, through the project's speed curve.
  std::optional<double> MomentTimelineTime(const Session& s, int serverTime)
  {
    if (!s.status.demoFirstServerTime)
      return std::nullopt;
    // An angle's server time, moved onto the main demo's clock.
    const double scene = (serverTime - *s.status.demoFirstServerTime) / 1000.0 + s.status.sceneShift;
    const double end = std::max(s.project.timeline.end, scene) * 4.0 + 60.0;
    return s.project.timeRemap.CinematicTime(std::max(0.0, scene), end);
  }

  void DrawMoments(Session& s)
  {
    if (!BeginPanel(Panel::Moments))
    {
      ImGui::End();
      return;
    }
    const auto& log = s.moments;
    if (!s.status.demoPlaying && log.Moments().empty())
    {
      ImGui::TextWrapped("Load a demo (Demos panel): kills, deaths and trickshot candidates appear here as it plays.");
      ImGui::End();
      return;
    }

    // Coverage and the analysis pass.
    const auto& tl = s.project.timeline;
    if (s.analysis.active)
    {
      const float f = s.status.demoDuration > 0.0
                          ? static_cast<float>(std::clamp((s.status.sceneTime - s.status.sceneShift) / s.status.demoDuration, 0.0, 1.0))
                          : 0.0f;
      ImGui::ProgressBar(f, ImVec2(-90, 0), "Finding moments ...");
      ImGui::SameLine();
      if (ImGui::Button("Stop", ImVec2(-1, 0)))
        s.Post([] { Runtime::StopMomentAnalysis(); });
    }
    else
    {
      if (ImGui::Button((std::string(Icons::SEARCH) + "  Find all moments in this demo").c_str(), ImVec2(-1, 0)))
        s.Post([] { Runtime::StartMomentAnalysis(); });
      ImGui::SetItemTooltip("Plays the whole demo at three times its speed once and comes back here. Moments also "
                            "fill in whenever the demo plays.");
    }
    if (const auto a = log.FirstTime(), b = log.LastTime(); a && b && s.status.demoFirstServerTime)
      ImGui::TextDisabled("Seen so far: %s to %s of the demo",
                          iris::FormatTime((*a - *s.status.demoFirstServerTime) / 1000.0, tl.frameRate, tl.display).c_str(),
                          iris::FormatTime((*b - *s.status.demoFirstServerTime) / 1000.0, tl.frameRate, tl.display).c_str());

    // Clip margins (user settings) and the filter.
    {
      ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5);
      bool changed = DragDouble("##pre", &s.settings.momentPreRoll, 0.05f, 0.0, 60.0, "%.1f s before");
      ImGui::SameLine();
      ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5);
      changed |= DragDouble("##post", &s.settings.momentPostRoll, 0.05f, 0.0, 60.0, "%.1f s after");
      ImGui::SameLine();
      ImGui::TextDisabled("clip margins");
      HelpMarker("How much of the demo a clip of a moment keeps before and after it. Right-click a moment to give it "
                 "its own margins.");
      if (changed)
        SaveSettings(s);
    }
    auto& f = panel.filter;
    ImGui::Checkbox("Kills", &f.kills);
    ImGui::SameLine();
    ImGui::Checkbox("Deaths", &f.deaths);
    ImGui::SameLine();
    ImGui::Checkbox("Spawns", &f.respawns);
    ImGui::SameLine();
    ImGui::Checkbox("Join / leave", &f.joins);
    ImGui::SameLine();
    ImGui::Checkbox("Trickshots", &f.trickshots);
    {
      std::set<std::string> names;
      for (const auto& m : log.Moments())
      {
        if (!m.player.empty())
          names.insert(m.player);
        if (!m.other.empty())
          names.insert(m.other);
      }
      ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
      if (ImGui::BeginCombo("##player", f.player.empty() ? "Any player" : f.player.c_str()))
      {
        if (ImGui::Selectable("Any player", f.player.empty()))
          f.player.clear();
        if (const auto* sel = s.players.Find(s.selectedPlayer); sel && !sel->name.empty())
          if (ImGui::Selectable(("Selected: " + sel->name).c_str(), f.player == sel->name))
            f.player = sel->name;
        ImGui::Separator();
        for (const auto& n : names)
          if (ImGui::Selectable(n.c_str(), f.player == n))
            f.player = n;
        ImGui::EndCombo();
      }
      ImGui::SetItemTooltip("Only moments of this player (as the killer or the one killed).");
    }
    ImGui::SameLine();
    ImGui::Checkbox("Favourites", &f.favouritesOnly);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    const char* ratings[] = {"Any rating", "* or more", "** or more", "*** or more", "**** or more", "*****"};
    ImGui::Combo("##rating", &f.minRating, ratings, 6);
    ImGui::TextDisabled("Weapon filter: planned (demos carry weapon numbers, not names).");

    // Trickshot candidates.
    const auto shots = log.Trickshots();
    std::vector<const iris::Moment*> listed;
    if (f.trickshots)
    {
      ImGui::SeparatorText((std::string(Icons::STAR) + "  Trickshot candidates").c_str());
      if (shots.empty())
        ImGui::TextDisabled("None yet: airborne kills with a turn or a long jump show up here.");
      int shown = 0;
      for (const auto& m : shots)
      {
        if (!iris::MatchesFilter(m, f, s.project.momentMarks))
          continue;
        listed.push_back(&m);
        if (shown++ >= 25)
          continue;
        ImGui::PushID(&m);
        StarButton(s, m);
        char pct[16];
        std::snprintf(pct, sizeof(pct), "%.0f%%", m.confidence * 100.0);
        ImGui::ProgressBar(static_cast<float>(m.confidence), ImVec2(48, 0), pct);
        ImGui::SetItemTooltip("Confidence of this candidate (airborne at the kill, turn in the air, time in the air, "
                              "scope). A local analysis of the recorded movement, not a judgement.");
        ImGui::SameLine();
        ImGui::TextWrapped("%s", m.detail.c_str());
        if (ImGui::BeginPopupContextItem("marks"))
        {
          MarkMenu(s, m);
          ImGui::EndPopup();
        }
        if (ImGui::SmallButton("Go"))
          if (const auto at = ToTimeline(s, m.rangeStart))
            RequestSeek(s, *at);
        ImGui::SameLine();
        if (ImGui::SmallButton("Clip"))
          MakeClip(s, m, true);
        ImGui::SetItemTooltip("In / out around it (its clip margins) and a marker on the kill");
        ImGui::SameLine();
        if (ImGui::SmallButton("Make cinematic"))
          MakeTrickshotCinematic(s, m);
        ImGui::SetItemTooltip("Slow motion around the kill, the clip, and cuts: chase camera on the shooter, their eyes "
                              "for the shot, chase again. All editable.");
        ImGui::PopID();
      }
    }

    // All moments.
    ImGui::SeparatorText("Moments");
    std::vector<const iris::Moment*> rows;
    for (const auto& m : log.Moments())
      if (iris::MatchesFilter(m, f, s.project.momentMarks))
        rows.push_back(&m);
    listed.insert(listed.end(), rows.begin(), rows.end());
    ImGui::BeginDisabled(listed.empty());
    if (ImGui::Button((std::string(Icons::VIDEO) + "  Queue all " + std::to_string(listed.size()) + " for rendering").c_str()))
    {
      const int n = QueueMoments(s, listed);
      if (n > 0)
      {
        s.Commit("Queue moments");
        Notify(std::to_string(n) + " moment(s) queued, each over its clip: see the Render Queue panel");
      }
      else
        Notify("Nothing queued: the demo's start time is not known yet (play the demo for a moment)");
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("One render job per listed moment (trickshots and moments that pass the filter), each over "
                          "its clip, with the project's recording settings.");
    if (ImGui::BeginChild("##moments", ImVec2(0, 0), ImGuiChildFlags_Borders))
    {
      for (const auto* mp : rows)
      {
        const auto& m = *mp;
        const auto at = ToTimeline(s, m.serverTime);
        ImGui::PushID(&m);
        StarButton(s, m);
        const auto* mark = MarkOf(s, m);
        std::string label = (at ? iris::FormatTime(*at, tl.frameRate, tl.display) : std::string("--")) + "  " +
                            IconOf(m.kind) + "  " + Describe(m) + (m.approximate ? "  (time approximate)" : "");
        if (mark && mark->rating > 0)
          label += "  " + std::string(static_cast<std::size_t>(mark->rating), '*');
        if (ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick) && at)
        {
          RequestSeek(s, std::max(tl.start, *at - 2.0));
          if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && m.kind == iris::MomentKind::Kill)
            MakeClip(s, m, true);
        }
        ImGui::SetItemTooltip("%s", m.confirmed ? "From the game's own event. Click: go there (2 s before). "
                                                  "Double-click a kill: clip it. Right-click: rating, own margins, "
                                                  "cinematic, queue."
                                                : "Inferred from what the demo shows between frames. Click: go there. "
                                                  "Right-click: rating, own margins, queue.");
        if (ImGui::BeginPopupContextItem("marks"))
        {
          MarkMenu(s, m);
          ImGui::EndPopup();
        }
        ImGui::PopID();
      }
    }
    ImGui::EndChild();
    ImGui::End();
  }
}
