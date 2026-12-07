#pragma once

#include <cstdint>

namespace avm {

enum class SystemState : std::uint8_t { Boot, Standby, Active, Degraded, Fault };
enum class ViewMode : std::uint8_t { BirdEye };
enum class WarningLevel : std::uint8_t { None, Info, Warning, Critical };

enum class EventType : std::uint8_t {
    CalibReady,
    CalibInvalid,
    InputReady,
    InputTimeout,
    InputRecovered,
    SynchronizationLost,
    Activate,
    Deactivate,
    UserSwitchView,
    RendererReady,
    RendererFailed,
    CriticalError,
    Shutdown
};

struct Event {
    EventType type = EventType::Shutdown;
    std::uint32_t payload = 0;
};

struct ViewState {
    SystemState system_state = SystemState::Boot;
    ViewMode view_mode = ViewMode::BirdEye;
    std::uint8_t active_camera = 0;
    bool show_guidelines = true;
    WarningLevel warning_level = WarningLevel::None;
    std::uint64_t calibration_id = 0;
    std::uint64_t state_version = 0;
};

} // namespace avm
