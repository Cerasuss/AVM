#include "builtin_stubs.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "avm/frame.h"
#include "avm/module_roles.h"
#include "avm/ui_types.h"
#include "avm/view_state.h"
#include "pal/time/time.h"

namespace avm {

namespace {

class StubModule : public IModule {
public:
    StubModule(const std::string& id, ModuleRole role)
        : id_(id)
        , role_(role)
    {
        desc_.api_version = kModuleApiVersion;
        desc_.id = id_.c_str();
        desc_.version = "0.0.0-stub";
        desc_.role = role_;
    }

    const ModuleDescription& description() const override { return desc_; }

    Status configure(ILogger* logger, IConfigView* config) override
    {
        logger_ = logger;
        if (logger_ != nullptr) {
            logger_->log(LogLevel::Debug, id_.c_str(), "placeholder module configured");
        }
        (void)config;
        return Status::Ok;
    }

    Status initialize() override { return Status::Ok; }
    Status start() override { return Status::Ok; }
    Status stop() override { return Status::Ok; }

protected:
    std::string id_;
    ModuleRole role_;
    ILogger* logger_ = nullptr;

private:
    ModuleDescription desc_{};
};

class StubInputSource final : public StubModule, public IInputSource {
public:
    explicit StubInputSource(const std::string& id)
        : StubModule(id, ModuleRole::Input)
    {
    }

    Status configure(ILogger* logger, IConfigView* config) override
    {
        StubModule::configure(logger, config);
        std::int64_t fps = 0;
        if (config != nullptr && config->get_int("repeat_fps", &fps)) {
            if (fps > 0 && fps <= 120) {
                interval_ms_ = static_cast<int>(1000 / fps);
            }
        }
        return Status::Ok;
    }

    Status acquire(FrameSet& out) override
    {
        pal::sleep_ms(interval_ms_);
        out = FrameSet{};
        out.frame_set_id = next_id_++;
        std::snprintf(out.source_id, sizeof(out.source_id), "%s", "stub-input");
        const std::int64_t now = pal::monotonic_ms();
        out.capture_timestamp = now;
        out.received_timestamp = now;
        for (std::size_t i = 0; i < kCameraCount; ++i) {
            out.cameras[i].camera_id = static_cast<CameraId>(i);
            out.cameras[i].timestamp_source = TimestampSource::Unknown;
            out.cameras[i].valid = false;
        }
        return Status::Ok;
    }

private:
    int interval_ms_ = 100;
    std::uint64_t next_id_ = 1;
};

class StubStateMachine final : public StubModule, public IStateMachine {
public:
    explicit StubStateMachine(const std::string& id)
        : StubModule(id, ModuleRole::StateMachine)
    {
    }

    void dispatch(const Event& event) override
    {
        switch (event.type) {
        case EventType::Activate:
            state_ = SystemState::Active;
            break;
        case EventType::Deactivate:
        case EventType::Shutdown:
            state_ = SystemState::Standby;
            break;
        case EventType::CriticalError:
            state_ = SystemState::Fault;
            break;
        default:
            break;
        }
        ++version_;
    }

    ViewState snapshot() const override
    {
        ViewState view;
        view.system_state = state_;
        view.state_version = version_;
        return view;
    }

private:
    SystemState state_ = SystemState::Standby;
    std::uint64_t version_ = 0;
};

class StubCalibrationProvider final : public StubModule, public ICalibrationProvider {
public:
    explicit StubCalibrationProvider(const std::string& id)
        : StubModule(id, ModuleRole::Calibration)
    {
    }

    std::shared_ptr<const RuntimeCalibration> runtime_calibration() const override
    {
        return nullptr; // no validated calibration available yet
    }
};

class StubStitcher final : public StubModule, public IStitcher {
public:
    explicit StubStitcher(const std::string& id)
        : StubModule(id, ModuleRole::Stitcher)
    {
    }

    Status process(const FrameSet& input, const RuntimeCalibration& calibration, Frame& out) override
    {
        (void)input;
        (void)calibration;
        (void)out;
        return Status::NotReady;
    }
};

class StubUiOverlay final : public StubModule, public IUiOverlay {
public:
    explicit StubUiOverlay(const std::string& id)
        : StubModule(id, ModuleRole::UiOverlay)
    {
    }

    Status build(const ViewState& view, UiDrawList& out) override
    {
        (void)view;
        out = UiDrawList{};
        return Status::Ok;
    }
};

class StubRenderer final : public StubModule, public IRenderer {
public:
    explicit StubRenderer(const std::string& id)
        : StubModule(id, ModuleRole::Renderer)
    {
    }

    Status render(const Frame& scene, const ViewState& view, const UiDrawList& ui) override
    {
        (void)scene;
        (void)view;
        (void)ui;
        return Status::NotReady;
    }
};

class StubOutputSink final : public StubModule, public IOutputSink {
public:
    explicit StubOutputSink(const std::string& id)
        : StubModule(id, ModuleRole::Output)
    {
    }

    Status present() override { return Status::Ok; }
};

} // namespace

IModule* create_stub_module(const std::string& id, const std::string& role_name)
{
    ModuleRole role = ModuleRole::Extension;
    if (!parse_module_role(role_name.c_str(), &role)) {
        role = ModuleRole::Extension;
    }
    switch (role) {
    case ModuleRole::Input:
        return new StubInputSource(id);
    case ModuleRole::StateMachine:
        return new StubStateMachine(id);
    case ModuleRole::Calibration:
        return new StubCalibrationProvider(id);
    case ModuleRole::Stitcher:
        return new StubStitcher(id);
    case ModuleRole::Renderer:
        return new StubRenderer(id);
    case ModuleRole::UiOverlay:
        return new StubUiOverlay(id);
    case ModuleRole::Output:
        return new StubOutputSink(id);
    case ModuleRole::Extension:
        break;
    }
    return new StubModule(id, ModuleRole::Extension);
}

} // namespace avm
