// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
//
// The built-in MP4 writer: H.264 through Windows' own Media Foundation
// encoder, so a recording becomes a video without FFmpeg. 4:2:0, BT.709,
// the software encoder only (the same file on every PC; hardware encoders
// differ between vendors and drivers).
#pragma once

#include <iris/timeline.hpp>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace IW4Iris::VideoWriter
{
  class Mp4Writer
  {
  public:
    virtual ~Mp4Writer() = default;
    // One frame: BGRA, top-down rows, the size the writer was opened with.
    // Frames arrive in order, from one thread at a time.
    virtual bool Write(const std::uint8_t* bgra, int width, int height, std::string* error) = 0;
    // Writes the file's index; the file is playable after this.
    virtual bool Finish(std::string* error) = 0;
  };

  // Width and height must be even. bitrate in bits per second.
  std::unique_ptr<Mp4Writer> OpenMp4(const std::filesystem::path& file, int width, int height, const iris::FrameRate& rate,
                                     std::uint32_t bitrate, std::string* error);
}
