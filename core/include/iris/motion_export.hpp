// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
//
// Motion tracks for compositing: the camera of every rendered frame plus
// tracked points (players' eyes and feet, characters, fixed points), for
// After Effects (one .jsx that builds the comp with the footage, the camera
// and the nulls), Blender (camera + empties) and CSV.
//
// After Effects camera: AE's documentation does not settle in which order a
// layer's X, Y and Z Rotation apply, so the export never needs it. The
// camera is a small rig in which every layer turns about one axis only:
//
//   "IW4Iris camera position"  null, 3D: Position (the camera's position)
//     "IW4Iris camera yaw"     null, 3D: Y Rotation only
//       "IW4Iris camera pitch" null, 3D: X Rotation only
//         camera               one-node camera: Z Rotation (roll), Zoom, Focus
//
// so the camera's orientation is Ry(yaw) * Rx(pitch) * Rz(roll) whatever AE's
// own order is. The remaining convention, that a positive rotation follows
// the right-hand rule in AE's frame (X right, Y down, Z away from the
// viewer), is the one AE's Z Rotation shows on screen (clockwise).
//
// Every tracked point is also exported as a 2D track (a 2D null at its
// screen position, computed with the same projection as the game picture),
// which is exact in any compositing program.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "iris/exporters.hpp"
#include "iris/mesh.hpp"  // Vec2

namespace iris
{
    struct TrackFrame
    {
        std::int64_t frame = 0;
        Vec3 world;  // IW4 units
    };

    // One tracked point. Frames where the point is not known (a player not in
    // the snapshot, a dead player ...) are simply missing.
    struct Track
    {
        std::string name;               // shown as the layer / empty name
        std::string kind = "point";     // "player-eyes", "player-feet", "actor", "point"
        std::vector<TrackFrame> frames;  // ascending frame numbers
    };

    struct MotionExport
    {
        ExportInfo info;
        std::vector<CameraSample> camera;  // ascending frames; comp time 0 is the first one
        std::vector<Track> tracks;
        bool tracks3d = true;   // 3D nulls in the camera's world
        bool tracks2d = true;   // 2D nulls on the picture
        // The rendered footage, imported into the comp when set: the first
        // file of an image sequence, or a video file.
        std::string footage;
        bool footageIsSequence = false;
    };

    // The camera rig values of one frame (degrees, pixels).
    struct AeCameraRig
    {
        Vec3 position;       // AE comp space
        double yaw = 0.0;    // the yaw null's Y Rotation
        double pitch = 0.0;  // the pitch null's X Rotation
        double roll = 0.0;   // the camera's Z Rotation
        double zoom = 0.0;
        double focusDistance = 0.0;
    };
    AeCameraRig ToAeRig(const CameraState& state, int compWidth, double unitsPerPixel);

    // The camera's axes in AE space as the rig composes them: columns right,
    // down, forward (for tests).
    Mat3 AeRigAxes(const AeCameraRig& rig);

    // Where a world point is on a w x h picture of the camera (pixels, y down);
    // nothing when it is behind the camera.
    std::optional<Vec2> PictureTrackPoint(const CameraState& camera, const Vec3& world, int width, int height);

    // Is `path` an image of a numbered sequence (name ending in digits)?
    bool LooksLikeImageSequence(const std::string& path);

    std::string ExportMotionJsx(const MotionExport& motion);
    // Blender: the camera document of ExportBlenderJson plus "tracks"
    // (empties with a location per frame, metres).
    std::string ExportMotionBlenderJson(const MotionExport& motion);
    // frame,track,x,y,z,screen_x,screen_y (screen empty when behind the camera)
    std::string ExportTracksCsv(const MotionExport& motion);
}  // namespace iris
