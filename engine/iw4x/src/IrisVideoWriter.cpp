// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
#include "VideoWriter.hpp"
#include "Log.hpp"

#include <iris/recording.hpp>

#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>

#include <cstdio>
#include <limits>
#include <thread>

namespace IW4Iris::VideoWriter
{
  namespace
  {
    // H.264 High profile (eAVEncH264VProfile_High in codecapi.h).
    constexpr UINT32 kProfileHigh = 100;

    template <class T>
    class Com
    {
    public:
      Com() = default;
      Com(const Com&) = delete;
      Com& operator=(const Com&) = delete;
      ~Com() { Reset(); }
      T** operator&() { Reset(); return &p_; }
      T* operator->() const { return p_; }
      T* get() const { return p_; }
      explicit operator bool() const { return p_ != nullptr; }
      void Reset()
      {
        if (p_)
          p_->Release();
        p_ = nullptr;
      }

    private:
      T* p_ = nullptr;
    };

    std::string Hex(HRESULT hr)
    {
      char text[16];
      std::snprintf(text, sizeof(text), "0x%08lX", static_cast<unsigned long>(hr));
      return text;
    }

    // Media Foundation is used from threads of the multithreaded apartment
    // (the game's main thread may be a single-threaded one): the capture's
    // encoder thread joins it once, and Open / Finish run on a short-lived
    // thread of their own.
    void JoinMta()
    {
      struct Apartment
      {
        bool joined = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        ~Apartment()
        {
          if (joined)
            CoUninitialize();
        }
      };
      thread_local Apartment apartment;
    }

    template <class F>
    void OnMtaThread(F&& work)
    {
      std::thread([&] {
        const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        work();
        if (SUCCEEDED(co))
          CoUninitialize();
      }).join();
    }

    // Colour description shared by the input and output types: BT.709,
    // limited range (what iris::BgraToNv12 writes and players assume).
    HRESULT DescribeVideo(IMFMediaType* type, UINT32 width, UINT32 height, UINT32 rateNum, UINT32 rateDen)
    {
      HRESULT hr = type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
      if (SUCCEEDED(hr))
        hr = type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
      if (SUCCEEDED(hr))
        hr = MFSetAttributeSize(type, MF_MT_FRAME_SIZE, width, height);
      if (SUCCEEDED(hr))
        hr = MFSetAttributeRatio(type, MF_MT_FRAME_RATE, rateNum, rateDen);
      if (SUCCEEDED(hr))
        hr = MFSetAttributeRatio(type, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
      if (SUCCEEDED(hr))
        hr = type->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
      if (SUCCEEDED(hr))
        hr = type->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
      if (SUCCEEDED(hr))
        hr = type->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
      if (SUCCEEDED(hr))
        hr = type->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
      return hr;
    }

    class MediaFoundationMp4 final : public Mp4Writer
    {
    public:
      ~MediaFoundationMp4() override
      {
        if (writer_)
          OnMtaThread([&] { writer_.Reset(); });  // not finished: the file stays incomplete
        if (started_)
          MFShutdown();
      }

      bool Open(const std::filesystem::path& file, int width, int height, const iris::FrameRate& rate,
                std::uint32_t bitrate, std::string* error)
      {
        width_ = width;
        height_ = height;
        if (width <= 0 || height <= 0 || width % 2 != 0 || height % 2 != 0)
        {
          *error = "The built-in MP4 writer needs an even width and height.";
          return false;
        }
        if (!rate.Valid() || rate.numerator > std::numeric_limits<UINT32>::max() ||
            rate.denominator > std::numeric_limits<UINT32>::max())
        {
          *error = "The frame rate cannot be written by the built-in MP4 writer.";
          return false;
        }
        rateNum_ = rate.numerator;
        rateDen_ = rate.denominator;

        std::string failure;
        OnMtaThread([&] {
          HRESULT hr = MFStartup(MF_VERSION, MFSTARTUP_LITE);
          if (FAILED(hr))
          {
            failure = "Windows Media Foundation is not available (" + Hex(hr) +
                      "). Windows N editions need Microsoft's Media Feature Pack; or tick 'Encode with FFmpeg'.";
            return;
          }
          started_ = true;

          Com<IMFAttributes> attributes;
          hr = MFCreateAttributes(&attributes, 3);
          if (SUCCEEDED(hr))
            hr = attributes->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, FALSE);
          if (SUCCEEDED(hr))
            hr = attributes->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE);
          if (SUCCEEDED(hr))
            hr = attributes->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4);
          if (SUCCEEDED(hr))
            hr = MFCreateSinkWriterFromURL(file.wstring().c_str(), nullptr, attributes.get(), &writer_);
          if (FAILED(hr))
          {
            failure = "Could not create " + file.string() + " (" + Hex(hr) + "): is the folder writable?";
            return;
          }

          const auto w = static_cast<UINT32>(width), h = static_cast<UINT32>(height);
          const auto num = static_cast<UINT32>(rate.numerator), den = static_cast<UINT32>(rate.denominator);
          Com<IMFMediaType> output;
          hr = MFCreateMediaType(&output);
          if (SUCCEEDED(hr))
            hr = DescribeVideo(output.get(), w, h, num, den);
          if (SUCCEEDED(hr))
            hr = output->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
          if (SUCCEEDED(hr))
            hr = output->SetUINT32(MF_MT_AVG_BITRATE, bitrate);
          if (SUCCEEDED(hr))
            hr = output->SetUINT32(MF_MT_MPEG2_PROFILE, kProfileHigh);
          if (SUCCEEDED(hr))
            hr = writer_->AddStream(output.get(), &stream_);
          if (FAILED(hr))
          {
            failure = "Windows' H.264 encoder does not take " + std::to_string(width) + " x " + std::to_string(height) +
                      " at " + rate.ToString() + " (" + Hex(hr) + "); tick 'Encode with FFmpeg' for this size.";
            return;
          }

          Com<IMFMediaType> input;
          hr = MFCreateMediaType(&input);
          if (SUCCEEDED(hr))
            hr = DescribeVideo(input.get(), w, h, num, den);
          if (SUCCEEDED(hr))
            hr = input->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
          if (SUCCEEDED(hr))
            hr = input->SetUINT32(MF_MT_DEFAULT_STRIDE, w);
          if (SUCCEEDED(hr))
            hr = writer_->SetInputMediaType(stream_, input.get(), nullptr);
          if (SUCCEEDED(hr))
            hr = writer_->BeginWriting();
          if (FAILED(hr))
            failure = "Windows' H.264 encoder could not be set up (" + Hex(hr) + "); tick 'Encode with FFmpeg'.";
        });
        if (!failure.empty())
        {
          *error = failure;
          return false;
        }
        Log::Info("MP4: Windows H.264 encoder, {} x {}, {}, {:.1f} Mbit/s -> {}", width, height, rate.ToString(),
                  bitrate / 1.0e6, file.string());
        return true;
      }

      bool Write(const std::uint8_t* bgra, int width, int height, std::string* error) override
      {
        if (width != width_ || height != height_)
        {
          *error = "The game resolution changed during the recording (" + std::to_string(width) + " x " +
                   std::to_string(height) + " instead of " + std::to_string(width_) + " x " + std::to_string(height_) + ").";
          return false;
        }
        JoinMta();
        const auto size = static_cast<DWORD>(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3 / 2);
        Com<IMFMediaBuffer> buffer;
        HRESULT hr = MFCreateMemoryBuffer(size, &buffer);
        BYTE* data = nullptr;
        if (SUCCEEDED(hr))
          hr = buffer->Lock(&data, nullptr, nullptr);
        if (SUCCEEDED(hr))
        {
          iris::BgraToNv12(bgra, width, height, data);
          buffer->Unlock();
          hr = buffer->SetCurrentLength(size);
        }
        Com<IMFSample> sample;
        if (SUCCEEDED(hr))
          hr = MFCreateSample(&sample);
        if (SUCCEEDED(hr))
          hr = sample->AddBuffer(buffer.get());
        // Times in 100 ns units, exact for any rational frame rate.
        const auto at = [&](std::int64_t frame) { return frame * 10'000'000 * rateDen_ / rateNum_; };
        if (SUCCEEDED(hr))
          hr = sample->SetSampleTime(at(frames_));
        if (SUCCEEDED(hr))
          hr = sample->SetSampleDuration(at(frames_ + 1) - at(frames_));
        if (SUCCEEDED(hr))
          hr = writer_->WriteSample(stream_, sample.get());
        if (FAILED(hr))
        {
          *error = "Windows' H.264 encoder failed at frame " + std::to_string(frames_) + " (" + Hex(hr) +
                   "); tick 'Encode with FFmpeg' and record again.";
          return false;
        }
        ++frames_;
        return true;
      }

      bool Finish(std::string* error) override
      {
        HRESULT hr = S_OK;
        OnMtaThread([&] {
          hr = writer_->Finalize();
          writer_.Reset();
        });
        if (FAILED(hr))
        {
          *error = "The MP4 file could not be finished (" + Hex(hr) + ").";
          return false;
        }
        Log::Info("MP4: {} frames written", frames_);
        return true;
      }

    private:
      Com<IMFSinkWriter> writer_;
      DWORD stream_ = 0;
      bool started_ = false;
      int width_ = 0;
      int height_ = 0;
      std::int64_t rateNum_ = 60;
      std::int64_t rateDen_ = 1;
      std::int64_t frames_ = 0;
    };
  }

  std::unique_ptr<Mp4Writer> OpenMp4(const std::filesystem::path& file, int width, int height, const iris::FrameRate& rate,
                                     std::uint32_t bitrate, std::string* error)
  {
    auto writer = std::make_unique<MediaFoundationMp4>();
    if (!writer->Open(file, width, height, rate, bitrate, error))
      return nullptr;
    return writer;
  }
}
