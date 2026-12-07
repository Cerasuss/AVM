#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

namespace avm {

enum class CameraId : std::uint8_t { Front, Rear, Left, Right };
inline constexpr std::size_t kCameraCount = 4;

enum class PixelFormat : std::uint8_t { RGBA, BGR, NV12 };

enum class TimestampSource : std::uint8_t {
    Capture,
    Receive,
    Unknown
};

// Reference-counted pixel storage. Frames are read-only once they enter the pipeline.
struct FrameBuffer {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
};

struct Frame {
    CameraId camera_id = CameraId::Front;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::size_t stride = 0;
    PixelFormat pixel_format = PixelFormat::RGBA;
    std::int64_t capture_timestamp = 0;
    std::int64_t received_timestamp = 0;
    TimestampSource timestamp_source = TimestampSource::Unknown;
    bool valid = false;
    std::shared_ptr<const FrameBuffer> buffer;
};

struct FrameSet {
    std::uint64_t frame_set_id = 0;
    char source_id[32] = {};
    std::int64_t capture_timestamp = 0;
    std::int64_t received_timestamp = 0;
    Frame cameras[kCameraCount]{};
    std::uint8_t dropped_camera_mask = 0;
};

} // namespace avm
