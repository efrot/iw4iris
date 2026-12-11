// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
#include "Runtime.hpp"
#include "Audio.hpp"
#include "Capture.hpp"
#include "Experiments.hpp"
#include "Director.hpp"
#include "Graphics.hpp"
#include "Clock.hpp"
#include "DemoControl.hpp"
#include "Editor.hpp"
#include "Engine.hpp"
#include "Hooks.hpp"
#include "Log.hpp"
#include "MotionTracks.hpp"
#include "OfflineGuard.hpp"
#include "Session.hpp"
#include "../Window.hpp"

#include <iris/beatsync.hpp>
#include <iris/rig.hpp>
#include <iris/sync.hpp>
#include <iris/version.hpp>

#include <cctype>
#include <cmath>
#include <filesystem>

#include <imgui.h>
#include <imgui_impl_dx9.h>
#include <imgui_impl_win32.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace IW4Iris::Runtime
{
  void FinishMomentAnalysis(Session& s);  // below
  namespace
  {
    void TrackLoadedDemo(Session& s);     // below
    void UpdateMusic(Session& s);         // below
  }

  std::atomic<bool> editorVisible{false};
  std::recursive_mutex uiMutex;

  namespace
  {
    bool initialized = false;      // first main frame done
    bool guardOk = false;
    HWND subclassedWindow = nullptr;
    WNDPROC previousWndProc = nullptr;

    // render thread
    IDirect3DDevice9* uiDevice = nullptr;

    // The finished game frame, copied before the editor draws, for the
    // editor's game view (the game scaled between the panels).
    IDirect3DTexture9* gameTexture = nullptr;
    D3DSURFACE_DESC gameTextureDesc{};

    void ReleaseGameImage()
    {
      if (gameTexture)
        gameTexture->Release();
      gameTexture = nullptr;
      gameTextureDesc = {};
    }

    bool CopyGameImage(IDirect3DDevice9* device)
    {
      IDirect3DSurface9* back = nullptr;
      if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) || !back)
        return false;
      D3DSURFACE_DESC desc{};
      back->GetDesc(&desc);
      if (!gameTexture || desc.Width != gameTextureDesc.Width || desc.Height != gameTextureDesc.Height ||
          desc.Format != gameTextureDesc.Format)
      {
        ReleaseGameImage();
        // The back buffer's own format first (a plain copy), else a common one.
        for (const D3DFORMAT format : {desc.Format, D3DFMT_X8R8G8B8, D3DFMT_A8R8G8B8})
          if (SUCCEEDED(device->CreateTexture(desc.Width, desc.Height, 1, D3DUSAGE_RENDERTARGET, format, D3DPOOL_DEFAULT,
                                              &gameTexture, nullptr)))
            break;
        if (!gameTexture)
        {
          back->Release();
          return false;
        }
        gameTextureDesc = desc;
      }
      IDirect3DSurface9* target = nullptr;
      bool copied = false;
      if (SUCCEEDED(gameTexture->GetSurfaceLevel(0, &target)) && target)
      {
        // Also resolves a multisampled back buffer (same size).
        copied = SUCCEEDED(device->StretchRect(back, nullptr, target, nullptr, D3DTEXF_NONE));
        target->Release();
      }
      back->Release();
      return copied;
    }
    HWND uiWindow = nullptr;
    bool imguiContext = false;

    std::mutex cameraMutex;
    std::optional<iris::CameraState> lastApplied;

    std::chrono::steady_clock::time_point lastFrame = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point lastAutosave = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point lastDvarCheck{};
    double fpsAverage = 0.0;

    // Mouse capture for flying the free camera.
    std::atomic<bool> mouseCaptured{false};
    POINT mouseCenter{};

    bool IsMouseMessage(UINT msg)
    {
      return (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || msg == WM_INPUT || msg == WM_MOUSELEAVE;
    }

    bool IsKeyboardMessage(UINT msg)
    {
      return msg == WM_KEYDOWN || msg == WM_KEYUP || msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP || msg == WM_CHAR ||
             msg == WM_SYSCHAR;
    }

    LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
      if (msg == WM_KEYDOWN && wParam == VK_F1 && !(lParam & (1 << 30)) && guardOk && OfflineGuard::SessionAllowed())
      {
        ToggleEditor();
        return 0;
      }

      if (editorVisible)
      {
        {
          std::lock_guard _(uiMutex);
          if (imguiContext)
            ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam);
        }
        const bool consoleOpen = Game::Key_IsCatcherActive(0, Game::KEYCATCH_CONSOLE);
        if (msg == WM_SETCURSOR && LOWORD(lParam) == HTCLIENT)
          return TRUE;  // the editor draws its own cursor
        if (IsMouseMessage(msg))
          return 0;
        // The console key and an open console go to the game.
        const bool consoleKey = (msg == WM_KEYDOWN || msg == WM_KEYUP) && wParam == VK_OEM_3;
        if (IsKeyboardMessage(msg) && !consoleOpen && !consoleKey)
          return 0;
      }
      return CallWindowProcA(previousWndProc, hwnd, msg, wParam, lParam);
    }

    void Subclass(HWND hwnd)
    {
      if (!hwnd || hwnd == subclassedWindow)
        return;
      previousWndProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrA(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&WndProc)));
      subclassedWindow = hwnd;
      Log::Info("Editor input attached to the game window");
    }

    void FirstFrame()
    {
      auto& s = GetSession();
      {
        std::lock_guard _(s.mutex);
        s.baseDirectory = std::filesystem::path(Engine::BasePath()) / "iw4iris";
      }
      Log::Open(s.baseDirectory / "logs" / "iw4iris.log");
      Log::Info("{} starting (IW4x component); offline guard {}", iris::kVersionString, guardOk ? "active" : "FAILED");
      std::lock_guard _(s.mutex);
      LoadSettings(s);
      std::error_code ec;
      std::filesystem::create_directories(s.ProjectsDirectory(), ec);
      std::filesystem::create_directories(s.RecordingsDirectory(), ec);
      std::filesystem::create_directories(s.ExportsDirectory(), ec);
      if (s.settings.demoFolders.empty())
      {
        const auto base = std::filesystem::path(Engine::BasePath());
        for (const auto& f : {base / "userraw" / "demos", base / "demos", base / "players" / "demos",
                              base / "iw4x" / "demos", base / "mods"})
          if (std::filesystem::is_directory(f, ec))
            s.settings.demoFolders.push_back(f.string());
      }
      s.freeCamera.Settings() = s.settings.freeCamera;
      s.ResetHistory();
      // Open the editor (and its start screen) at once: a first-time user
      // should not have to know about F1. The offline guard still decides
      // (MainFrame hides the editor when the session is not allowed).
      editorVisible = s.settings.showEditorAtStart && guardOk;
      // Crash recovery: an autosave newer than its project is offered by the
      // editor's File menu (Editor::RecoveryPrompt).
    }

    // ---------------------------------------------------------- free camera input

    // XInput is loaded at run time, as IW4x's own controller code does.
    using XInputGetState_t = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
    XInputGetState_t LoadXInput()
    {
      static XInputGetState_t fn = [] {
        for (const char* dll : {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"})
          if (const HMODULE m = LoadLibraryA(dll))
            if (const auto f = reinterpret_cast<XInputGetState_t>(reinterpret_cast<void*>(GetProcAddress(m, "XInputGetState"))))
              return f;
        return static_cast<XInputGetState_t>(nullptr);
      }();
      return fn;
    }

    bool KeyDown(int vk)
    {
      return (GetAsyncKeyState(vk) & 0x8000) != 0;
    }

    void UpdateFlying(Session& s, double dt)
    {
      const HWND window = Components::Window::GetWindow();
      const bool focused = window && GetForegroundWindow() == window;
      // Fly while the right mouse button is held in the viewport, or when
      // fly mode was toggled with F.
      const bool want = focused && editorVisible && (s.flying || (KeyDown(VK_RBUTTON) && (mouseCaptured || Editor::ViewportHovered())));
      if (want != mouseCaptured)
      {
        mouseCaptured = want;
        if (want)
        {
          RECT rc{};
          GetClientRect(window, &rc);
          mouseCenter = {(rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2};
          ClientToScreen(window, &mouseCenter);
          SetCursorPos(mouseCenter.x, mouseCenter.y);
          // Start from wherever the camera is now. Flying looks through the
          // navigation camera; the project's shot cameras stay as they are
          // (audit F-02: flying used to switch the active camera).
          if (const auto cam = LastAppliedCamera())
          {
            s.freeCamera.SetState(*cam);
            s.freeCameraPlaced = true;
          }
          s.freeView = true;
        }
        else
        {
          s.freeCamera.Stop();
        }
      }
      iris::FreeCameraInput in;
      if (mouseCaptured)
      {
        POINT p{};
        GetCursorPos(&p);
        const double sens = s.settings.mouseSensitivity;
        in.lookYaw = -(p.x - mouseCenter.x) * sens;
        in.lookPitch = (p.y - mouseCenter.y) * sens;
        SetCursorPos(mouseCenter.x, mouseCenter.y);
        in.forward = (KeyDown('W') ? 1.0 : 0.0) - (KeyDown('S') ? 1.0 : 0.0);
        in.right = (KeyDown('D') ? 1.0 : 0.0) - (KeyDown('A') ? 1.0 : 0.0);
        in.up = (KeyDown(VK_SPACE) ? 1.0 : 0.0) - (KeyDown(VK_CONTROL) ? 1.0 : 0.0);
        in.roll = (KeyDown('E') ? 1.0 : 0.0) - (KeyDown('Q') ? 1.0 : 0.0);
        in.fast = KeyDown(VK_SHIFT);
        in.slow = KeyDown(VK_MENU);
        in.fovDelta = Editor::TakeWheelFov();
        // Gamepad: the left stick moves, the right stick looks.
        XINPUT_STATE pad{};
        const auto getState = LoadXInput();
        if (getState && getState(0, &pad) == ERROR_SUCCESS)
        {
          auto axis = [](SHORT v) {
            const double f = v / 32767.0;
            return std::abs(f) < 0.18 ? 0.0 : f;
          };
          in.forward += axis(pad.Gamepad.sThumbLY);
          in.right += axis(pad.Gamepad.sThumbLX);
          in.lookYaw -= axis(pad.Gamepad.sThumbRX) * 140.0 * dt;
          in.lookPitch -= axis(pad.Gamepad.sThumbRY) * 110.0 * dt;
          in.up += (pad.Gamepad.bRightTrigger - pad.Gamepad.bLeftTrigger) / 255.0;
          in.fast = in.fast || (pad.Gamepad.wButtons & XINPUT_GAMEPAD_LEFT_THUMB);
        }
      }
      s.freeCamera.Settings() = s.settings.freeCamera;
      s.freeCamera.Update(in, dt);
    }

    // ---------------------------------------------------------- look (dvars)

    void ApplyCameraDvars(bool modCamera, const iris::CameraDef* camera, const iris::VisualSettings& v)
    {
      if (modCamera)
      {
        Engine::OverrideBool("cg_thirdPerson", true);  // draw the followed player's body
        if (v.hideGunInModCameras)
          Engine::OverrideBool("cg_drawGun", false);
        else
          Engine::Restore("cg_drawGun");
        Engine::OverrideFloat("r_lodBiasRigid", -40000.0f);  // the camera is not where the engine picked LODs from
        Engine::OverrideFloat("r_lodBiasSkinned", -40000.0f);
      }
      else if (camera && camera->mode == iris::CameraMode::ThirdPerson)
      {
        Engine::OverrideBool("cg_thirdPerson", true);
        Engine::OverrideFloat("cg_thirdPersonRange", static_cast<float>(camera->orbitDistance));
        Engine::OverrideFloat("cg_thirdPersonAngle", static_cast<float>(camera->orbitStartAngle));
        Engine::Restore("cg_drawGun");
      }
      else
      {
        Engine::Restore("cg_thirdPerson");
        Engine::Restore("cg_thirdPersonRange");
        Engine::Restore("cg_thirdPersonAngle");
        Engine::Restore("cg_drawGun");
        Engine::Restore("r_lodBiasRigid");
        Engine::Restore("r_lodBiasSkinned");
      }
      // HUD hiding applies to cinematic cameras, recordings and film sets
      // (whose own view is a spectator HUD nobody needs); a demo's own view
      // keeps its HUD unless a capture runs.
      const bool clean = modCamera || Capture::IsActive() || Director::InFilmSet();
      if (v.hideHud && clean)
        Engine::OverrideBool("cg_draw2D", false);
      else
        Engine::Restore("cg_draw2D");
      if (v.hideCrosshair && clean)
        Engine::OverrideBool("cg_drawCrosshair", false);
      else
        Engine::Restore("cg_drawCrosshair");
    }

    void ApplyLook(const iris::Project& p, double t, const iris::CameraState* camera)
    {
      const auto& v = p.visuals;
      auto value = [&](const char* property, double fallback) { return p.PropertyValue(property, t, fallback); };

      if (v.filmOverride)
      {
        Engine::OverrideBool("r_filmUseTweaks", true);
        Engine::OverrideBool("r_filmTweakEnable", true);
        Engine::OverrideFloat("r_filmTweakBrightness", static_cast<float>(value("film.brightness", v.filmBrightness)));
        Engine::OverrideFloat("r_filmTweakContrast", static_cast<float>(value("film.contrast", v.filmContrast)));
        Engine::OverrideFloat("r_filmTweakDesaturation", static_cast<float>(value("film.desaturation", v.filmDesaturation)));
        Engine::OverrideVec3("r_filmTweakLightTint", v.filmLightTint);
        Engine::OverrideVec3("r_filmTweakDarkTint", v.filmDarkTint);
        Engine::OverrideBool("r_filmTweakInvert", v.filmInvert);
      }
      else
      {
        for (const char* d : {"r_filmUseTweaks", "r_filmTweakEnable", "r_filmTweakBrightness", "r_filmTweakContrast",
                              "r_filmTweakDesaturation", "r_filmTweakLightTint", "r_filmTweakDarkTint", "r_filmTweakInvert"})
          Engine::Restore(d);
      }

      if (v.dofOverride)
      {
        Engine::OverrideBool("r_dof_tweak", true);
        Engine::OverrideBool("r_dof_enable", true);
        double nearStart = v.dofNearStart, nearEnd = v.dofNearEnd, farStart = v.dofFarStart, farEnd = v.dofFarEnd;
        if (v.dofFromLens && camera)
        {
          // The engine's depth of field is a near and a far blur ramp, not a
          // lens: the ramps are placed at the thin-lens limits of acceptable
          // sharpness for the camera's focal length, aperture and focus.
          const double focal = iris::HorizontalFovToFocalLength(camera->horizontalFov, 36.0);
          const auto dof = iris::ComputeDepthOfField(focal, camera->fNumber, camera->focusDistance);
          nearEnd = std::max(0.0, dof.nearLimit);
          nearStart = std::max(0.0, nearEnd * 0.5);
          farStart = dof.farIsInfinite ? 100000.0 : dof.farLimit;
          farEnd = dof.farIsInfinite ? 100000.0 : dof.farLimit * 2.0;
        }
        Engine::OverrideFloat("r_dof_nearStart", static_cast<float>(nearStart));
        Engine::OverrideFloat("r_dof_nearEnd", static_cast<float>(nearEnd));
        Engine::OverrideFloat("r_dof_farStart", static_cast<float>(farStart));
        Engine::OverrideFloat("r_dof_farEnd", static_cast<float>(farEnd));
        Engine::OverrideFloat("r_dof_nearBlur", static_cast<float>(value("dof.nearBlur", v.dofNearBlur)));
        Engine::OverrideFloat("r_dof_farBlur", static_cast<float>(value("dof.farBlur", v.dofFarBlur)));
        Engine::OverrideFloat("r_dof_bias", static_cast<float>(v.dofBias));
      }
      else
      {
        for (const char* d : {"r_dof_tweak", "r_dof_enable", "r_dof_nearStart", "r_dof_nearEnd", "r_dof_farStart",
                              "r_dof_farEnd", "r_dof_nearBlur", "r_dof_farBlur", "r_dof_bias"})
          Engine::Restore(d);
      }

      if (v.sunOverride)
      {
        const double intensity = value("sun.intensity", v.sunIntensity);
        Engine::OverrideColor("r_lightTweakSunColor", v.sunColor);
        Engine::OverrideFloat("r_lightTweakSunLight", static_cast<float>(intensity));
        Engine::OverrideVec3("r_lightTweakSunDirection", {v.sunAngles.pitch, v.sunAngles.yaw, 0.0});
      }
      else
      {
        for (const char* d : {"r_lightTweakSunColor", "r_lightTweakSunLight", "r_lightTweakSunDirection"})
          Engine::Restore(d);
      }

      if (v.fogOverride)
        Engine::OverrideBool("r_fog", v.fogOpacity > 0.0);
      else
        Engine::Restore("r_fog");
    }

    iris::RigContext MakeRigContextImpl(const Session& s)
    {
      iris::RigContext ctx;
      ctx.gameView = s.status.gameView;
      // Players are resolved by identity (name, then slot): a camera on a
      // player who is not in view, or gone, has no picture (the game's own
      // view is shown for those frames) rather than
      // somebody else in that slot.
      const iris::PlayerRoster* roster = &s.players;
      ctx.resolveTarget = [roster](const iris::TargetRef& t) -> std::optional<iris::Vec3> {
        if (t.kind == iris::TargetKind::Player)
        {
          const auto* p = roster->Resolve(t.name, t.index);
          if (!p || !p->latest || !p->latest->visible)
            return std::nullopt;
          return p->latest->origin + t.offset;
        }
        if (t.kind == iris::TargetKind::Entity)
          if (const auto o = Engine::EntityOrigin(t.index))
            return *o + t.offset;
        return std::nullopt;
      };
      ctx.resolvePlayer = [roster](const iris::TargetRef& t) -> std::optional<iris::PlayerView> {
        if (t.kind != iris::TargetKind::Player)
          return std::nullopt;
        const auto* p = roster->Resolve(t.name, t.index);
        if (!p)
          return std::nullopt;
        const auto eyes = roster->EyesOf(*p);
        if (!eyes)
          return std::nullopt;
        return iris::PlayerView{eyes->position, eyes->angles, eyes->exact};
      };
      // Keyed shake intensity and shake hits on markers (the context is used
      // while the session is locked).
      ctx.project = &s.project;
      return ctx;
    }
  }

  iris::RigContext MakeRigContextFor(const Session& s)
  {
    return MakeRigContextImpl(s);
  }

  void Initialize()
  {
    guardOk = OfflineGuard::Install();
    Clock::Install();
    if (!guardOk)
      Log::Error("IW4Iris stays disabled: the offline guard could not be installed");
  }

  void Shutdown()
  {
    Audio::Shutdown();
    if (Capture::IsActive())
      Capture::Cancel();
    Experiments::Cancel();
    Engine::RestoreAll();
    auto& s = GetSession();
    std::lock_guard _(s.mutex);
    if (!s.baseDirectory.empty())
      SaveSettings(s);
  }

  void ToggleEditor()
  {
    editorVisible = !editorVisible;
    if (!editorVisible)
    {
      auto& s = GetSession();
      std::lock_guard _(s.mutex);
      s.flying = false;
    }
  }

  std::optional<iris::CameraState> LastAppliedCamera()
  {
    std::lock_guard _(cameraMutex);
    return lastApplied;
  }

  void SetLastApplied(const iris::CameraState& camera)
  {
    std::lock_guard _(cameraMutex);
    lastApplied = camera;
  }

  bool IsFlying()
  {
    return mouseCaptured;
  }

  void WindowCreated()
  {
    Subclass(Components::Window::GetWindow());
  }

  void MainFrame()
  {
    if (!initialized)
    {
      if (Engine::BasePath().empty())
        return;
      FirstFrame();
      initialized = true;
    }
    if (!subclassedWindow)
      Subclass(Components::Window::GetWindow());

    OfflineGuard::VerifySession();
    if (!guardOk || !OfflineGuard::SessionAllowed())
    {
      editorVisible = false;
      if (Capture::IsActive())
        Capture::Cancel();
      Experiments::Cancel();
      Engine::RestoreAll();
      return;
    }

    const auto now = std::chrono::steady_clock::now();
    const double dt = std::clamp(std::chrono::duration<double>(now - lastFrame).count(), 0.0, 0.25);
    lastFrame = now;
    fpsAverage = fpsAverage * 0.95 + (dt > 0 ? 1.0 / dt : 0.0) * 0.05;

    auto& s = GetSession();
    for (auto& work : s.TakePosted())
      work();

    DemoControl::Update();
    Capture::MainFrame();

    std::lock_guard _(s.mutex);
    auto& st = s.status;
    st.cgameReady = Engine::IsCgameReady();
    st.demoPlaying = Engine::IsDemoPlaying();
    st.connectionState = Engine::ConnectionState();
    st.demoName = st.demoPlaying ? Engine::DemoName() : std::string();
    st.mapName = st.cgameReady ? Engine::MapName() : std::string();
    st.clientServerTime = Engine::ClientServerTime();
    st.snapshotServerTime = Engine::SnapshotServerTime();
    st.renderWidth = Engine::RenderWidth();
    st.renderHeight = Engine::RenderHeight();
    st.fps = fpsAverage;
    st.seeking = DemoControl::IsSeeking();
    st.paused = DemoControl::IsPaused();
    TrackLoadedDemo(s);
    st.sceneShift = DemoControl::SceneShift();
    st.sceneTime = DemoControl::SceneTime();
    st.demoDuration = s.demoIndex ? s.demoIndex->DurationSeconds() : 0.0;
    if (st.demoDuration <= 0.0)
      s.demoLengthFitted = 0.0;  // the next demo is fitted again
    st.demoFirstServerTime = st.demoPlaying ? DemoControl::FirstServerTime() : std::nullopt;
    if (std::chrono::duration<double>(now - lastDvarCheck).count() > 2.0)
    {
      lastDvarCheck = now;
      static const char* used[] = {"timescale", "com_maxfps", "cg_thirdPerson", "cg_thirdPersonRange", "cg_thirdPersonAngle",
                                   "cg_drawGun", "cg_draw2D", "cg_drawCrosshair", "cg_fov", "r_lodBiasRigid",
                                   "r_lodBiasSkinned", "r_filmUseTweaks", "r_filmTweakEnable", "r_filmTweakBrightness",
                                   "r_filmTweakContrast", "r_filmTweakDesaturation", "r_filmTweakLightTint",
                                   "r_filmTweakDarkTint", "r_filmTweakInvert", "r_dof_tweak", "r_dof_enable",
                                   "r_dof_nearStart", "r_dof_nearEnd", "r_dof_farStart", "r_dof_farEnd", "r_dof_nearBlur",
                                   "r_dof_farBlur", "r_dof_bias", "r_lightTweakSunColor", "r_lightTweakSunLight",
                                   "r_lightTweakSunDirection", "r_fog", "sv_cheats"};
      st.checkedDvars.assign(std::begin(used), std::end(used));
      st.availableDvars.clear();
      for (const char* d : used)
        if (Engine::HasDvar(d))
          st.availableDvars.insert(d);
    }
    if (st.cgameReady)
    {
      st.players.clear();
      for (const auto& p : Engine::Players())
        st.players.emplace_back(p.clientNum, p.name.empty() ? "client " + std::to_string(p.clientNum) : p.name);
    }

    Director::MainFrame(s);
    Graphics::MainFrame(s);
    Experiments::MainFrame(s);

    auto& project = s.project;
    if (s.analysis.active && !st.demoPlaying && !DemoControl::IsSeeking())
    {
      // The demo stopped before the pass reached its end.
      s.analysis.active = false;
      s.notice = "The demo ended during the analysis: moments up to there were found";
    }
    if (!Capture::IsActive())
    {
      if (DemoControl::HasScene())
      {
        // The demo is the clock: the playhead shows where the demo is.
        if (!st.seeking && !s.scrubbing)
        {
          const double end = std::max(project.timeline.end, project.timeRemap.timelineStart + 1.0);
          s.playhead = project.timeRemap.CinematicTime(std::max(0.0, st.sceneTime), end);
          s.playing = !DemoControl::IsPaused();
          if (s.analysis.active)
          {
            // The analysis pass: three times real time keeps one snapshot
            // per frame at common frame rates, so no event is skipped.
            DemoControl::SetSpeed(3.0);
            ++s.analysis.startedFrames;
            const bool ended = st.demoDuration > 0.0 && st.sceneTime - st.sceneShift >= st.demoDuration - 0.15;
            if (ended || (s.analysis.startedFrames > 120 && DemoControl::IsPaused()))
              FinishMomentAnalysis(s);
          }
          else if (s.playing)
            DemoControl::SetSpeed(project.timeRemap.SpeedAt(s.playhead) * s.playbackRate);
          // Loop region: jump back to its start.
          const auto& loop = project.timeline.loop;
          if (s.playing && loop.enabled && loop.end > loop.start && s.playhead >= loop.end)
          {
            DemoControl::Seek(project.timeRemap.SceneTime(loop.start));
            s.playhead = loop.start;
          }
        }
        // Once the demo's length is known the timeline covers all of it
        // (it used to stay at the default 10 s, so most of a demo could not
        // be reached with the playhead).
        // (Only the main demo's length: an angle is another view of it.)
        if (st.demoDuration > 0.0 && s.demoLengthFitted != st.demoDuration && s.loadedAngle && s.loadedAngle->empty())
        {
          s.demoLengthFitted = st.demoDuration;
          const double searchEnd = project.timeRemap.timelineStart + st.demoDuration * 50.0 + 60.0;
          const double length = project.timeRemap.CinematicTime(st.demoDuration, searchEnd) - project.timeline.start;
          if (iris::FitTimelineToSource(project.timeline, length, project.ContentEnd(), s.timelineFitEnd))
          {
            s.Commit("Fit the timeline to the demo");
            Log::Info("Timeline fitted to the demo: {:.2f} s", length);
          }
          // Remembered only while the timeline ends with this demo: one the
          // user made longer is never shortened.
          const double frame = 1.0 / std::max(1.0, project.timeline.frameRate.Fps());
          if (std::abs(project.timeline.end - (project.timeline.start + length)) <= frame)
            s.timelineFitEnd = project.timeline.end;
          else
            s.timelineFitEnd.reset();
          s.timelineFitRequested = true;
        }
      }
      else if (s.playing)
      {
        s.playhead = project.timeline.Advance(s.playhead, dt * s.playbackRate);
      }
    }

    UpdateMusic(s);

    if (editorVisible || s.flying)
      UpdateFlying(s, dt);

    const iris::CameraDef* camera = project.CameraAt(s.playhead);
    const bool modCamera = mouseCaptured || (s.freeView && editorVisible && !Capture::IsActive()) ||
                           (camera && camera->mode != iris::CameraMode::FirstPerson &&
                                             camera->mode != iris::CameraMode::ThirdPerson);
    // An experiment owns the dvars it changes until it has put them back.
    if (st.cgameReady && !Experiments::IsRunning())
    {
      ApplyCameraDvars(modCamera, camera, project.visuals);
      const auto applied = LastAppliedCamera();
      ApplyLook(project, s.playhead, applied ? &*applied : nullptr);
    }

    // Autosave
    if (s.settings.autosave && s.dirty &&
        std::chrono::duration<double>(now - lastAutosave).count() > s.settings.autosaveSeconds)
    {
      lastAutosave = now;
      const auto file = s.projectFile.empty() ? s.ProjectsDirectory() / "untitled.iw4iris" : s.projectFile;
      std::string error;
      if (iris::SaveProjectFile(iris::AutosavePathFor(file), project, &error))
        Log::Debug("Autosaved to {}", iris::AutosavePathFor(file).string());
      else
        Log::Warn("Autosave failed: {}", error);
    }
  }

  void RendererFrame()
  {
    Capture::DrawSyncTag();
  }

  void BackendFrame(IDirect3DDevice9* device)
  {
    if (!device || !guardOk)
      return;
    Graphics::Draw(device);         // world-space graphics are part of the frame
    Capture::BackendFrame(device);  // before the editor: recordings stay clean
    Experiments::BackendFrame(device);  // the same point: experiment pictures are what a recording would get
    if (!editorVisible)
      return;

    std::lock_guard _(uiMutex);
    const HWND window = Components::Window::GetWindow();
    if (!window)
      return;
    if (!imguiContext)
    {
      IMGUI_CHECKVERSION();
      ImGui::CreateContext();
      Editor::Initialize();
      imguiContext = true;
    }
    if (window != uiWindow || device != uiDevice)
    {
      // Loading a demo can recreate the game window and the device (another
      // fs_game). Both backends keep data on the main viewport, and shutting
      // either down destroys the platform windows: restarting only the
      // renderer after the platform left the main viewport without platform
      // data, and the next frame crashed (ImGui_ImplWin32_GetWindowDpiScale).
      // Restart both, in ImGui's order: renderer down first, platform up first.
      if (uiDevice)
        ImGui_ImplDX9_Shutdown();
      if (uiWindow)
        ImGui_ImplWin32_Shutdown();
      ImGui_ImplWin32_Init(window);
      ImGui_ImplDX9_Init(device);
      uiWindow = window;
      uiDevice = device;
    }

    // The game picture for the editor's game view (only when it is used).
    const bool fit = GetSession().settings.fitGameView;  // a bool, read without the lock
    if (fit && CopyGameImage(device))
      Editor::SetGameImage(gameTexture, static_cast<int>(gameTextureDesc.Width), static_cast<int>(gameTextureDesc.Height),
                           device);
    else
    {
      Editor::SetGameImage(nullptr, 0, 0, nullptr);
      if (!fit)
        ReleaseGameImage();
    }

    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    Editor::Draw();
    ImGui::Render();

    IDirect3DSurface9* backBuffer = nullptr;
    IDirect3DSurface9* previousTarget = nullptr;
    device->GetRenderTarget(0, &previousTarget);
    if (SUCCEEDED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &backBuffer)))
      device->SetRenderTarget(0, backBuffer);
    const bool began = SUCCEEDED(device->BeginScene());
    ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
    if (began)
      device->EndScene();
    if (previousTarget)
    {
      device->SetRenderTarget(0, previousTarget);
      previousTarget->Release();
    }
    if (backBuffer)
      backBuffer->Release();
  }

  void DeviceLost()
  {
    std::lock_guard _(uiMutex);
    if (uiDevice)
      ImGui_ImplDX9_InvalidateDeviceObjects();
    ReleaseGameImage();  // D3DPOOL_DEFAULT: must go before the device resets
    Editor::SetGameImage(nullptr, 0, 0, nullptr);
    Capture::OnDeviceLost();
    Graphics::DeviceLost();
  }

  void DeviceRestored()
  {
    std::lock_guard _(uiMutex);
    if (uiDevice)
      ImGui_ImplDX9_CreateDeviceObjects();
  }

  bool SaveProject(const std::string& path, std::string* error)
  {
    auto& s = GetSession();
    std::lock_guard _(s.mutex);
    std::filesystem::path file = path.empty() ? s.projectFile : std::filesystem::path(path);
    if (file.empty())
      file = s.ProjectsDirectory() / (iris::SanitizeFileName(s.project.name) + std::string(iris::kProjectExtension));
    if (file.extension() != iris::kProjectExtension)
      file += iris::kProjectExtension;
    // What is known about the recording that plays (an angle never
    // replaces the main demo).
    StoreKillFeed(s);
    if (s.loadedDemoPath && s.loadedAngle)
      if (auto* ref = SourceRef(s, *s.loadedAngle))
      {
        if (s.status.demoPlaying && s.status.cgameReady && !s.status.mapName.empty())
          ref->mapName = s.status.mapName;
        std::error_code ec;
        if (const auto size = std::filesystem::file_size(*s.loadedDemoPath, ec); !ec)
          ref->fileSize = size;
      }
    if (!iris::SaveProjectFile(file, s.project, error))
      return false;
    s.projectFile = file;
    s.dirty = false;
    s.settings.recentProjects = iris::PushRecent(s.settings.recentProjects, file.string());
    std::error_code ec;
    std::filesystem::remove(iris::AutosavePathFor(file), ec);
    SaveSettings(s);
    Log::Info("Saved project {}", file.string());
    return true;
  }

  bool LoadProject(const std::string& path, std::string* error)
  {
    auto result = iris::LoadProjectFile(path);
    if (!result.project)
    {
      *error = result.error;
      return false;
    }
    auto& s = GetSession();
    std::lock_guard _(s.mutex);
    s.project = std::move(*result.project);
    s.timelineFitEnd.reset();
    s.projectFile = path;
    s.dirty = result.migrated;
    s.selectedKeys.clear();
    s.selectedCamera = s.project.activeCameraId;
    s.ResetHistory();
    for (const auto& w : result.warnings)
      Log::Warn("Project: {}", w);
    for (const auto& m : iris::FindMissingReferences(s.project, path))
      Log::Warn("Project: {}", m);
    s.settings.recentProjects = iris::PushRecent(s.settings.recentProjects, path);
    SaveSettings(s);
    Log::Info("Opened project {}", path);
    if (const auto demo = iris::ResolveDemoPath(s.project, path))
    {
      std::error_code ec;
      if (std::filesystem::exists(*demo, ec))
      {
        const auto demoPath = *demo;
        s.Post([demoPath] {
          std::string e;
          if (!DemoControl::Play(demoPath, &e))
            Log::Error("{}", e);
        });
      }
    }
    return true;
  }

  void NewProject()
  {
    auto& s = GetSession();
    std::lock_guard _(s.mutex);
    s.project = iris::MakeDefaultProject("Untitled");
    s.timelineFitEnd.reset();
    s.projectFile.clear();
    s.dirty = false;
    s.selectedKeys.clear();
    s.selectedCamera = s.project.activeCameraId;
    s.playhead = 0.0;
    s.ResetHistory();
  }

  void ResetLook()
  {
    Engine::RestoreAll();
  }

  namespace
  {
    bool SamePath(const std::filesystem::path& a, const std::filesystem::path& b)
    {
      std::error_code ec;
      if (std::filesystem::equivalent(a, b, ec) && !ec)
        return true;
      auto norm = [](const std::filesystem::path& p) {
        std::error_code e;
        auto full = std::filesystem::weakly_canonical(p, e);
        auto text = (e ? p.lexically_normal() : full).generic_string();
        for (auto& ch : text)
          ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return text;
      };
      return norm(a) == norm(b);
    }

    // The project's recordings, to notice when they change (load, new
    // project, undo, adding or removing an angle).
    std::string SourcesKey(const iris::Project& p)
    {
      std::string key = p.demo ? p.demo->path : std::string("-");
      for (const auto& a : p.angles)
        key += "|" + a.id + ":" + a.demo.path;
      return key;
    }

    // Which recording of the project the loaded demo is. `opened`: the
    // user just opened it (a project without angles then takes it as its
    // main demo, as before); otherwise the project changed under a demo
    // that keeps playing, and only a project without a demo adopts it.
    std::optional<std::string> IdentifyLoadedDemo(Session& s, bool opened)
    {
      if (!s.loadedDemoPath)  // not opened by IW4Iris (the console's "demo" command)
        return s.project.angles.empty() ? std::optional<std::string>(std::string()) : std::nullopt;
      const auto& loaded = *s.loadedDemoPath;
      for (const auto& a : s.project.angles)
        if (const auto p = iris::ResolveDemoRefPath(a.demo, s.projectFile); p && SamePath(*p, loaded))
          return a.id;
      if (s.project.demo)
        if (const auto p = iris::ResolveDemoRefPath(*s.project.demo, s.projectFile); p && SamePath(*p, loaded))
          return std::string();
      // A project with angles keeps its main demo: their sync belongs to it.
      if (s.project.demo && !s.project.demo->path.empty() && (!s.project.angles.empty() || !opened))
        return std::nullopt;
      // Otherwise the demo played becomes the project's (main) demo.
      iris::DemoRef ref;
      ref.path = loaded.string();
      ref.name = loaded.stem().string();
      std::error_code ec;
      ref.fileSize = std::filesystem::file_size(loaded, ec);
      s.project.demo = ref;
      s.dirty = true;
      return std::string();
    }

    // The montage's music: loaded when the project names it, analysed on
    // request, previewed along with the playhead.
    void UpdateMusic(Session& s)
    {
      if (!s.project.audio)
      {
        if (!Audio::GetStatus().loadedPath.empty() || Audio::GetStatus().loading)
          Audio::Unload();
        Audio::Sync(false, 0.0, 0.0);
        return;
      }
      auto& a = *s.project.audio;
      if (const auto path = iris::ResolveAudioPath(s.project, s.projectFile))
      {
        const std::string configured = s.settings.ffmpegPath;
        Audio::Request(*path, [configured] { return Capture::FindFfmpeg(configured).value_or(std::string()); });
      }
      const auto status = Audio::GetStatus();
      if (!status.loading && status.duration > 0.0 && std::abs(a.fileDuration - status.duration) > 1e-6)
      {
        a.fileDuration = status.duration;
        s.dirty = true;
      }
      if (auto analysis = Audio::TakeAnalysis())
      {
        if (a.beatsEdited)
        {
          s.pendingAudioAnalysis = std::move(analysis);
          s.notice = "Beats found. Your corrected beats were kept: replace them in the Music panel if you want";
        }
        else
        {
          iris::ApplyAnalysis(a, *analysis);
          s.Commit("Find beats");
          char text[96];
          std::snprintf(text, sizeof(text), "Beats found: %.1f BPM, %zu beats", a.bpm, a.beats.size());
          s.notice = text;
        }
      }
      const bool inSpan = s.playhead >= a.start && s.playhead < iris::AudioTimelineEnd(a);
      const bool audible = !a.muted && s.playing && inSpan && !s.status.seeking && !s.scrubbing &&
                           !Capture::IsActive() && !s.analysis.active && std::abs(s.playbackRate - 1.0) < 1e-3;
      Audio::Sync(audible, iris::TimelineToAudio(a, s.playhead), a.volume);
    }

    // Once per frame: which recording plays, its clock, what is learnt
    // about it, and a seek waiting for a demo that was just opened.
    void TrackLoadedDemo(Session& s)
    {
      auto& st = s.status;
      const bool opened = s.loadedAngleGeneration != s.demoGeneration;
      if (opened || SourcesKey(s.project) != s.loadedAngleKey)
      {
        const auto before = s.loadedAngle;
        s.loadedAngleGeneration = s.demoGeneration;
        s.loadedAngle = IdentifyLoadedDemo(s, opened);
        s.loadedAngleKey = SourcesKey(s.project);
        // The project changed under a demo that keeps playing: the moments
        // gathered so far are this demo's. (A demo just opened keeps the
        // previous source until its first frame resets the moments.)
        if (!opened)
          s.momentsSource = st.demoPlaying ? s.loadedAngle : std::nullopt;
        if (s.loadedAngle != before || opened)
        {
          if (!s.loadedAngle)
            Log::Info("The demo playing is not part of the project");
          else if (!s.loadedAngle->empty())
            Log::Info("Angle {} is playing", *s.loadedAngle);
        }
      }

      // An angle follows the main demo's clock.
      const iris::DemoAngle* angle =
          s.loadedAngle && !s.loadedAngle->empty() ? s.project.FindAngle(*s.loadedAngle) : nullptr;
      if (angle && s.project.demo && s.project.demo->firstServerTime)
        DemoControl::SetClock(*s.project.demo->firstServerTime, angle->offsetMs);
      else
        DemoControl::ClearClock();

      if (st.demoPlaying && s.loadedAngle)
        if (auto* ref = SourceRef(s, *s.loadedAngle))
        {
          if (const auto first = DemoControl::FirstServerTime(); first && ref->firstServerTime != first)
          {
            ref->firstServerTime = first;
            s.dirty = true;
          }
          // Its length, from the index of this demo (the scan of an older
          // demo is dropped, see DemoControl).
          if (s.demoIndex && s.loadedAngleGeneration == s.demoGeneration)
            if (const double length = s.demoIndex->DurationSeconds();
                length > 0.0 && (!ref->durationSeconds || std::abs(*ref->durationSeconds - length) > 1e-6))
            {
              ref->durationSeconds = length;
              s.dirty = true;
            }
          if (ref->mapName.empty() && st.cgameReady && !st.mapName.empty())
          {
            ref->mapName = st.mapName;
            s.dirty = true;
          }
        }

      // Who recorded an angle: the player whose view the demo is (once the
      // roster belongs to this demo).
      if (st.demoPlaying && s.loadedAngle && !s.loadedAngle->empty() && s.momentsSource == s.loadedAngle)
        if (auto* a = s.project.FindAngle(*s.loadedAngle))
          for (const auto& pl : s.players.Players())
            if (pl.recording && !pl.name.empty())
            {
              if (a->recorder != pl.name)
              {
                if (a->name.empty() || a->name == a->demo.name)
                  a->name = pl.name + "'s view";
                a->recorder = pl.name;
                s.dirty = true;
              }
              break;
            }

      if (s.pendingSeek && s.demoGeneration > s.pendingSeek->afterGeneration && DemoControl::HasScene())
      {
        DemoControl::Seek(s.pendingSeek->scene);
        s.pendingSeek.reset();
      }
    }

    void FinishMomentAnalysisImpl(Session& s)
    {
      if (!s.analysis.active)
        return;
      s.analysis.active = false;
      DemoControl::SetPaused(s.analysis.wasPaused);
      DemoControl::Seek(s.project.timeRemap.SceneTime(s.analysis.returnTo));
      s.playhead = s.analysis.returnTo;
      const auto shots = s.moments.Trickshots();
      s.notice = "Analysis finished: " + std::to_string(s.moments.Moments().size()) + " moments, " +
                 std::to_string(shots.size()) + " trickshot candidate(s) (Moments panel)";
      Log::Info("Moments: analysis finished, {} moments, {} trickshot candidates, {} frames observed",
                s.moments.Moments().size(), shots.size(), s.moments.FrameCount());
      StoreKillFeed(s);
    }
  }

  iris::DemoRef* SourceRef(Session& s, const std::string& angleId)
  {
    if (angleId.empty())
      return s.project.demo ? &*s.project.demo : nullptr;
    auto* a = s.project.FindAngle(angleId);
    return a ? &a->demo : nullptr;
  }

  void StoreKillFeed(Session& s)
  {
    if (!s.momentsSource)
      return;
    auto* ref = SourceRef(s, *s.momentsSource);
    if (!ref)
      return;
    auto feed = iris::KillFeedOf(s.moments);
    if (feed.seen.empty())
      return;
    auto merged = ref->killFeed ? iris::MergeKillFeeds(*ref->killFeed, feed) : feed;
    if (!ref->killFeed || *ref->killFeed != merged)
    {
      ref->killFeed = std::move(merged);
      s.dirty = true;
    }
  }

  void OpenAngle(Session& s, const std::string& angleId)
  {
    StoreKillFeed(s);
    const auto* ref = SourceRef(s, angleId);
    const auto* angle = angleId.empty() ? nullptr : s.project.FindAngle(angleId);
    if (!ref || ref->path.empty())
    {
      s.notice = "That recording is not part of the project any more";
      return;
    }
    if (angle && !(s.project.demo && s.project.demo->firstServerTime))
    {
      s.notice = "Open the main demo once first (a moment of playback is enough): an angle follows the main demo's "
                 "clock, and its start is not known yet";
      return;
    }
    const auto path = iris::ResolveDemoRefPath(*ref, s.projectFile);
    if (!path)
      return;
    s.pendingSeek = Session::PendingSeek{s.project.timeRemap.SceneTime(s.playhead), s.demoGeneration};
    s.notice = "Opening " + (angle ? angle->name : std::string("the main demo")) + " at the same moment of the match ...";
    const auto file = *path;
    s.Post([file] {
      std::string error;
      if (!DemoControl::Play(file, &error))
      {
        auto& session = GetSession();
        std::lock_guard _(session.mutex);
        session.notice = error;
        session.pendingSeek.reset();
      }
    });
  }

  void FinishMomentAnalysis(Session& s)
  {
    FinishMomentAnalysisImpl(s);
  }

  void StartMomentAnalysis()
  {
    auto& s = GetSession();
    std::lock_guard _(s.mutex);
    if (s.analysis.active || !s.status.demoPlaying)
      return;
    if (!s.demoIndex)
    {
      s.notice = "Wait a moment: the demo is still being read (its length is needed for the analysis)";
      return;
    }
    s.analysis.active = true;
    s.analysis.returnTo = s.playhead;
    s.analysis.wasPaused = DemoControl::IsPaused();
    s.analysis.startedFrames = 0;
    DemoControl::Seek(DemoControl::SceneShift());  // the demo's own start (an angle's may be off the main clock's 0)
    DemoControl::SetPaused(false);
    DemoControl::SetSpeed(3.0);
    Log::Info("Moments: analysis pass started");
  }

  void StopMomentAnalysis()
  {
    auto& s = GetSession();
    std::lock_guard _(s.mutex);
    FinishMomentAnalysisImpl(s);
  }

  void AddKeyFromView()
  {
    auto& s = GetSession();
    std::lock_guard _(s.mutex);
    std::optional<iris::CameraState> view = s.freeCamera.State();
    if (!mouseCaptured)
      view = LastAppliedCamera();
    if (!view && s.status.gameView)
      view = s.status.gameView;
    if (!view)
      return;
    auto& dolly = s.EditTargetDolly();
    iris::CameraKey key;
    key.time = s.project.timeline.snapToFrames ? s.project.timeline.frameRate.SnapSeconds(s.playhead) : s.playhead;
    key.position = view->position;
    key.angles = view->angles;
    key.horizontalFov = view->horizontalFov;
    key.focusDistance = dolly.lens.focusDistance;
    key.fNumber = dolly.lens.fNumber;
    // New keys take the interpolation of the key before them.
    for (const auto& k : dolly.path.Keys())
      if (k.time < key.time)
        key.interpolation = k.interpolation;
    const auto index = dolly.path.AddKey(key);
    s.selectedCamera = dolly.id;
    s.selectedKeys = {index};
    // The first key of a dolly while the game's own view is the shot: the
    // user is building this camera, so it becomes the shot (part of the
    // same undo step, and said so).
    const auto* active = s.project.ActiveCamera();
    const bool gameView = !active || active->mode == iris::CameraMode::FirstPerson ||
                          active->mode == iris::CameraMode::ThirdPerson;
    if (gameView && !s.project.useCameraCuts && dolly.path.Size() == 1)
    {
      s.project.activeCameraId = dolly.id;
      s.notice = "First key of " + dolly.name + ": it is now the active camera. Add keys at other times, then press Space.";
    }
    else
    {
      s.notice = "Key " + std::to_string(index + 1) + " of " + dolly.name + " at " +
                 iris::FormatTime(key.time, s.project.timeline.frameRate, s.project.timeline.display);
      if (s.project.CameraAt(s.playhead) != &dolly)
        s.notice += " (not the camera shown now: pick it in the toolbar's camera box to watch it)";
    }
    s.Commit("Add camera key");
  }
}

namespace IW4Iris::Hooks
{
  using Runtime::MakeRigContextFor;
  void OnViewReady(int localClientNum)
  {
    if (localClientNum != 0 || !OfflineGuard::SessionAllowed())
      return;
    auto& s = GetSession();
    std::lock_guard _(s.mutex);
    const auto view = Engine::ReadView(localClientNum);
    if (!view)
      return;
    const auto gameView = Engine::ToCameraState(*view);
    s.status.gameView = gameView;

    // The players of this demo / film set, followed by identity, read at
    // the same point of the frame the cameras are evaluated at; and the
    // demo's moments (kills, deaths ...) from the same observations.
    {
      const auto& st = s.status;
      const std::string key = st.demoPlaying ? "demo:" + st.demoName : "map:" + st.mapName;
      if (key != s.playersKey)
      {
        Runtime::StoreKillFeed(s);  // what the previous recording showed
        s.players.Reset();
        s.moments.Reset();
        s.playersKey = key;
        s.selectedPlayer.clear();
        s.momentsSource = st.demoPlaying && s.loadedAngleGeneration == s.demoGeneration ? s.loadedAngle : std::nullopt;
      }
      iris::FrameObservation frame;
      frame.serverTime = Engine::ClientServerTime();
      frame.players = Engine::ObservePlayers();
      s.players.Update(Engine::SnapshotServerTime(), frame.players);
      if (st.demoPlaying)
      {
        frame.kills = Engine::ObserveKills();
        s.moments.Add(frame);
      }
    }

    // While a capture runs, the frame's time comes from the scene time it
    // shows; otherwise from the playhead. A hidden editor keeps previewing
    // the project's cameras, so the shot can be watched clean.
    const auto captureTime = Capture::FrameTime();
    // During a capture the frame's time is the authority for everything
    // that reads the playhead (Director poses, effects, graphics, the UI).
    if (captureTime)
      s.playhead = *captureTime;
    const double t = captureTime.value_or(s.playhead);
    const iris::CameraDef* def = s.project.CameraAt(t);
    // A cut in another recording of the match than the one loaded: its
    // picture cannot be shown here (the editor offers to open it).
    s.status.angleNeeded.clear();
    s.status.angleNeededName.clear();
    if (s.status.demoPlaying && s.project.useCameraCuts && !s.project.angles.empty())
      if (const auto* cut = s.project.cuts.CutAt(t); cut && (!s.loadedAngle || *s.loadedAngle != cut->angle))
        if (cut->angle.empty() ? s.project.demo.has_value() : s.project.FindAngle(cut->angle) != nullptr)
        {
          s.status.angleNeeded = cut->angle;
          const auto* a = s.project.FindAngle(cut->angle);
          s.status.angleNeededName = a ? a->name : std::string("the main demo");
        }
    // The navigation camera: while flying, and in free view with the editor
    // shown. Never in a capture.
    const bool flying = !captureTime && (Runtime::IsFlying() || (s.freeView && Runtime::editorVisible.load()));

    std::optional<iris::CameraState> camera;
    if (!s.freeCameraPlaced)
    {
      // A free camera chosen before it was ever flown starts at the view.
      s.freeCamera.SetState(gameView);
      s.freeCameraPlaced = true;
    }
    if (flying || (def && def->mode == iris::CameraMode::Free))
      camera = s.freeCamera.State();
    else if (def && def->mode != iris::CameraMode::FirstPerson && def->mode != iris::CameraMode::ThirdPerson)
      camera = iris::EvaluateCamera(*def, t, MakeRigContextFor(s));

    // Say so when the shot camera has no picture (a player who is not in
    // the demo at this moment, a dolly without keys ...): the game's own
    // view is shown instead, and a recording counts those frames.
    static bool wasCapturing = false;
    if (captureTime && !wasCapturing)
      s.status.captureFramesWithoutPicture = 0;  // a new recording
    wasCapturing = captureTime.has_value();
    const bool noPicture = !flying && def && !camera && def->mode != iris::CameraMode::FirstPerson &&
                           def->mode != iris::CameraMode::ThirdPerson && def->mode != iris::CameraMode::Free;
    s.status.cameraWithoutPicture = noPicture ? def->name : std::string();
    if (captureTime && noPicture && s.status.captureFramesWithoutPicture++ == 0)
      Log::Warn("Recording: camera \"{}\" has no picture at {:.3f} s (its target is not available); the game's own "
                "view is recorded for those frames", def->name, t);

    if (camera)
    {
      Engine::WriteView(localClientNum, *camera);
      Runtime::SetLastApplied(*camera);
    }
    else
    {
      Runtime::SetLastApplied(gameView);
    }
    // A recording's motion tracks: exactly the camera this frame shows.
    MotionTracks::OnFrame(s, captureTime, camera.value_or(gameView));
    // Motion graphics for this frame, tagged with its scene time.
    Graphics::OnView(s, t, camera.value_or(gameView), Engine::ClientServerTime());
  }

  bool BlocksGameMouse()
  {
    return Runtime::editorVisible.load();
  }
}
