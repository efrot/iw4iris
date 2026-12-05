// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
#include "iris/motion_export.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <sstream>

#include <nlohmann/json.hpp>

#include "iris/projection.hpp"
#include "iris/version.hpp"

namespace iris
{
    namespace
    {
        std::string Num(double v)
        {
            char buf[40];
            std::snprintf(buf, sizeof(buf), "%.6f", std::isfinite(v) ? v : 0.0);
            std::string s(buf);
            if (s.find('.') != std::string::npos)
            {
                while (!s.empty() && s.back() == '0')
                    s.pop_back();
                if (!s.empty() && s.back() == '.')
                    s.pop_back();
            }
            if (s == "-0")
                s = "0";
            return s;
        }

        std::string Js(const std::string& s) { return nlohmann::json(s).dump(); }

        // Right-handed rotations in AE's frame (X right, Y down, Z away).
        Mat3 RotX(double deg)
        {
            const double a = deg * kDegToRad, c = std::cos(a), s = std::sin(a);
            Mat3 m;
            m.col[0] = {1, 0, 0};
            m.col[1] = {0, c, s};
            m.col[2] = {0, -s, c};
            return m;
        }
        Mat3 RotY(double deg)
        {
            const double a = deg * kDegToRad, c = std::cos(a), s = std::sin(a);
            Mat3 m;
            m.col[0] = {c, 0, -s};
            m.col[1] = {0, 1, 0};
            m.col[2] = {s, 0, c};
            return m;
        }
        Mat3 RotZ(double deg)
        {
            const double a = deg * kDegToRad, c = std::cos(a), s = std::sin(a);
            Mat3 m;
            m.col[0] = {c, s, 0};
            m.col[1] = {-s, c, 0};
            m.col[2] = {0, 0, 1};
            return m;
        }
        Vec3 Mul(const Mat3& m, const Vec3& v) { return m.col[0] * v.x + m.col[1] * v.y + m.col[2] * v.z; }
        Mat3 Mul(const Mat3& a, const Mat3& b)
        {
            Mat3 m;
            for (int i = 0; i < 3; ++i)
                m.col[i] = Mul(a, b.col[i]);
            return m;
        }

        std::string Vec3Js(const Vec3& v) { return "[" + Num(v.x) + "," + Num(v.y) + "," + Num(v.z) + "]"; }
        std::string Vec2Js(const Vec2& v) { return "[" + Num(v.x) + "," + Num(v.y) + "]"; }

        // A JS array literal of the items, comma separated.
        template <typename T, typename F>
        std::string JsArray(const std::vector<T>& items, F&& format)
        {
            std::string out = "[";
            for (std::size_t i = 0; i < items.size(); ++i)
            {
                if (i)
                    out += ',';
                out += format(items[i]);
            }
            return out + "]";
        }
    }  // namespace

    AeCameraRig ToAeRig(const CameraState& state, int compWidth, double unitsPerPixel)
    {
        AeCameraRig rig;
        const Mat3 axis = AnglesToAxis(state.angles);
        rig.position = ToAeSpace(state.position, unitsPerPixel);
        const Vec3 forward = Normalize(ToAeSpace(axis.col[0], 1.0));
        const Vec3 right = Normalize(ToAeSpace(-axis.col[1], 1.0));
        // forward = Ry(yaw) Rx(pitch) (0, 0, 1) = (cos p sin y, -sin p, cos p cos y)
        const double pitch = std::asin(Clamp(-forward.y, -1.0, 1.0));
        const double yaw = std::atan2(forward.x, forward.z);
        rig.pitch = pitch * kRadToDeg;
        rig.yaw = yaw * kRadToDeg;
        // Roll: what is left after yaw and pitch, about the camera's Z.
        const Mat3 r0 = Mul(RotY(rig.yaw), RotX(rig.pitch));
        rig.roll = std::atan2(Dot(r0.col[1], right), Dot(r0.col[0], right)) * kRadToDeg;
        const double half = Clamp(state.horizontalFov, 1.0, 179.0) * 0.5 * kDegToRad;
        rig.zoom = (compWidth * 0.5) / std::tan(half);
        rig.focusDistance = state.focusDistance / unitsPerPixel;
        return rig;
    }

    Mat3 AeRigAxes(const AeCameraRig& rig) { return Mul(Mul(RotY(rig.yaw), RotX(rig.pitch)), RotZ(rig.roll)); }

    std::optional<Vec2> PictureTrackPoint(const CameraState& camera, const Vec3& world, int width, int height)
    {
        const auto view = MakeViewParams(camera, height > 0 ? static_cast<double>(width) / height : 16.0 / 9.0, 1.0);
        const auto p = ProjectToScreen(view, world, width, height);
        if (!p)
            return std::nullopt;
        return Vec2{p->x, p->y};
    }

    bool LooksLikeImageSequence(const std::string& path)
    {
        const auto dot = path.find_last_of('.');
        const auto slash = path.find_last_of("/\\");
        if (dot == std::string::npos || (slash != std::string::npos && dot < slash) || dot == 0)
            return false;
        return std::isdigit(static_cast<unsigned char>(path[dot - 1])) != 0;
    }

    std::string ExportMotionJsx(const MotionExport& m)
    {
        const auto& info = m.info;
        const double fps = info.frameRate.Fps();
        const std::int64_t first = m.camera.empty() ? 0 : m.camera.front().frame;
        auto timeOf = [&](std::int64_t frame) { return static_cast<double>(frame - first) / fps; };
        const std::int64_t frameCount = m.camera.empty() ? 1 : m.camera.back().frame - first + 1;
        const double duration = std::max(1.0, static_cast<double>(frameCount)) / fps;

        // Camera rig, unwrapped so neighbouring frames never jump by 360.
        std::vector<double> times;
        std::vector<AeCameraRig> rigs;
        for (std::size_t i = 0; i < m.camera.size(); ++i)
        {
            auto rig = ToAeRig(m.camera[i].state, info.width, info.unitsPerPixel);
            if (!rigs.empty())
            {
                rig.yaw = UnwrapDegreesNear(rig.yaw, rigs.back().yaw);
                rig.roll = UnwrapDegreesNear(rig.roll, rigs.back().roll);
            }
            rigs.push_back(rig);
            times.push_back(timeOf(m.camera[i].frame));
        }

        std::ostringstream js;
        js << "// " << kVersionString << " - After Effects motion tracks\n"
           << "// Project: " << info.projectName << "  Map: " << info.mapName << "\n"
           << "// File > Scripts > Run Script File... builds a composition with the recorded footage (when it is\n"
           << "// found), the camera of every frame and a null for every tracked point.\n"
           << "// The camera is a rig of nulls that each turn about one axis (position > yaw > pitch > camera roll);\n"
           << "// \"(2D)\" nulls hold the exact picture position of each point.\n"
           << "// IW4 (x, y, z) maps to AE (x, -z, y) / " << Num(info.unitsPerPixel) << " px.\n"
           << "(function () {\n"
           << "  var name = " << Js(info.name) << ";\n"
           << "  var width = " << info.width << ", height = " << info.height << ", fps = " << Num(fps)
           << ", duration = " << Num(duration) << ", firstFrame = " << first << ";\n"
           << "  var footage = " << Js(m.footage) << ", footageIsSequence = " << (m.footageIsSequence ? "true" : "false")
           << ";\n"
           << "  var times = " << JsArray(times, Num) << ";\n"
           << "  var camPosition = " << JsArray(rigs, [](const AeCameraRig& r) { return Vec3Js(r.position); }) << ";\n"
           << "  var camYaw = " << JsArray(rigs, [](const AeCameraRig& r) { return Num(r.yaw); }) << ";\n"
           << "  var camPitch = " << JsArray(rigs, [](const AeCameraRig& r) { return Num(r.pitch); }) << ";\n"
           << "  var camRoll = " << JsArray(rigs, [](const AeCameraRig& r) { return Num(r.roll); }) << ";\n"
           << "  var camZoom = " << JsArray(rigs, [](const AeCameraRig& r) { return Num(r.zoom); }) << ";\n"
           << "  var camFocus = " << JsArray(rigs, [](const AeCameraRig& r) { return Num(r.focusDistance); }) << ";\n";

        // Tracks: 3D positions and 2D picture positions at their frames.
        js << "  var tracks = [\n";
        bool firstTrack = true;
        for (const auto& t : m.tracks)
        {
            std::vector<double> t3, t2;
            std::vector<Vec3> p3;
            std::vector<Vec2> p2;
            std::size_t c = 0;
            for (const auto& f : t.frames)
            {
                while (c < m.camera.size() && m.camera[c].frame < f.frame)
                    ++c;
                if (c >= m.camera.size() || m.camera[c].frame != f.frame)
                    continue;  // no camera at that frame
                t3.push_back(timeOf(f.frame));
                p3.push_back(ToAeSpace(f.world, info.unitsPerPixel));
                if (const auto s = PictureTrackPoint(m.camera[c].state, f.world, info.width, info.height))
                {
                    t2.push_back(timeOf(f.frame));
                    p2.push_back(*s);
                }
            }
            if (t3.empty())
                continue;
            js << (firstTrack ? "    " : "   ,") << "{name: " << Js(t.name) << ", kind: " << Js(t.kind)
               << ", times3d: " << JsArray(t3, Num) << ", positions3d: " << JsArray(p3, Vec3Js)
               << ", times2d: " << JsArray(t2, Num) << ", positions2d: " << JsArray(p2, Vec2Js) << "}\n";
            firstTrack = false;
        }
        js << "  ];\n"
           << "  var with3d = " << (m.tracks3d ? "true" : "false") << ", with2d = " << (m.tracks2d ? "true" : "false")
           << ";\n";

        js << R"JS(  if (times.length === 0) { alert('IW4Iris: the export contains no frames.'); return; }
  app.beginUndoGroup('Import IW4Iris motion tracks');
  var comp = app.project.items.addComp(name, width, height, 1.0, duration, fps);
  try { comp.displayStartFrame = firstFrame; } catch (e) {}
  var problems = [];

  // The recorded footage, at the bottom.
  if (footage !== '') {
    var file = new File(footage);
    if (file.exists) {
      try {
        var io = new ImportOptions(file);
        if (footageIsSequence) { io.sequence = true; io.forceAlphabetical = true; }
        var item = app.project.importFile(io);
        if (item.mainSource && item.mainSource.conformFrameRate !== undefined) item.mainSource.conformFrameRate = fps;
        var plate = comp.layers.add(item);
        plate.startTime = 0;
        plate.moveToEnd();
      } catch (e) { problems.push('The footage could not be imported: ' + e.toString()); }
    } else {
      problems.push('The footage was not found: ' + footage);
    }
  }

  function setKeys(layer, matchName, values, keyTimes) {
    var group = matchName.indexOf('ADBE Camera') === 0 ? layer.property('ADBE Camera Options Group')
                                                       : layer.property('ADBE Transform Group');
    var prop = group.property(matchName);
    prop.setValuesAtTimes(keyTimes || times, values);
    return prop;
  }
  function rigNull(layerName, parent) {
    var n = comp.layers.addNull(duration);
    n.name = layerName;
    n.threeDLayer = true;
    n.label = 9;
    n.property('ADBE Transform Group').property('ADBE Anchor Point').setValue([0, 0, 0]);
    if (parent) {
      n.parent = parent;
      n.property('ADBE Transform Group').property('ADBE Position').setValue([0, 0, 0]);
    }
    return n;
  }

  // The camera rig: position > yaw (Y) > pitch (X) > camera (roll on Z).
  var rigPosition = rigNull('IW4Iris camera position', null);
  setKeys(rigPosition, 'ADBE Position', camPosition);
  var rigYaw = rigNull('IW4Iris camera yaw', rigPosition);
  setKeys(rigYaw, 'ADBE Rotate Y', camYaw);
  var rigPitch = rigNull('IW4Iris camera pitch', rigYaw);
  setKeys(rigPitch, 'ADBE Rotate X', camPitch);
  var cam = comp.layers.addCamera(name, [width / 2, height / 2]);
  cam.autoOrient = AutoOrientType.NO_AUTO_ORIENT;
  cam.parent = rigPitch;
  var camTr = cam.property('ADBE Transform Group');
  camTr.property('ADBE Position').setValue([0, 0, 0]);
  camTr.property('ADBE Orientation').setValue([0, 0, 0]);
  camTr.property('ADBE Rotate X').setValue(0);
  camTr.property('ADBE Rotate Y').setValue(0);
  setKeys(cam, 'ADBE Rotate Z', camRoll);
  setKeys(cam, 'ADBE Camera Zoom', camZoom);
  setKeys(cam, 'ADBE Camera Focus Distance', camFocus);

  // Tracked points.
  for (var i = 0; i < tracks.length; ++i) {
    var t = tracks[i];
    if (with3d && t.times3d.length > 0) {
      var n3 = comp.layers.addNull(duration);
      n3.name = t.name;
      n3.threeDLayer = true;
      n3.label = 11;
      setKeys(n3, 'ADBE Position', t.positions3d, t.times3d);
    }
    if (with2d && t.times2d.length > 0) {
      var n2 = comp.layers.addNull(duration);
      n2.name = t.name + ' (2D)';
      n2.label = 14;
      setKeys(n2, 'ADBE Position', t.positions2d, t.times2d);
    }
  }
  rigPosition.locked = true; rigYaw.locked = true; rigPitch.locked = true;
  comp.openInViewer();
  app.endUndoGroup();
  if (problems.length > 0) alert('IW4Iris:\n' + problems.join('\n'));
})();
)JS";
        return js.str();
    }

    std::string ExportMotionBlenderJson(const MotionExport& m)
    {
        auto doc = nlohmann::json::parse(ExportBlenderJson(m.info, m.camera));
        nlohmann::json tracks = nlohmann::json::array();
        for (const auto& t : m.tracks)
        {
            nlohmann::json frames = nlohmann::json::array();
            for (const auto& f : t.frames)
            {
                const Vec3 l = f.world / m.info.unitsPerMetre;
                frames.push_back({{"frame", f.frame}, {"location", {l.x, l.y, l.z}}});
            }
            if (!frames.empty())
                tracks.push_back({{"name", t.name}, {"kind", t.kind}, {"frames", frames}});
        }
        doc["tracks"] = tracks;
        if (!m.footage.empty())
            doc["footage"] = m.footage;
        return doc.dump(1);
    }

    std::string ExportTracksCsv(const MotionExport& m)
    {
        std::ostringstream out;
        out << "frame,track,x,y,z,screen_x,screen_y\n";
        for (const auto& t : m.tracks)
        {
            std::size_t c = 0;
            for (const auto& f : t.frames)
            {
                while (c < m.camera.size() && m.camera[c].frame < f.frame)
                    ++c;
                std::optional<Vec2> s;
                if (c < m.camera.size() && m.camera[c].frame == f.frame)
                    s = PictureTrackPoint(m.camera[c].state, f.world, m.info.width, m.info.height);
                out << f.frame << ',' << nlohmann::json(t.name).dump() << ',' << Num(f.world.x) << ',' << Num(f.world.y)
                    << ',' << Num(f.world.z) << ',' << (s ? Num(s->x) : std::string()) << ','
                    << (s ? Num(s->y) : std::string()) << '\n';
            }
        }
        return out.str();
    }
}  // namespace iris
