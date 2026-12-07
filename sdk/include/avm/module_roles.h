#pragma once

#include <memory>

#include "calibration_types.h"
#include "frame.h"
#include "module_api.h"
#include "ui_types.h"
#include "view_state.h"

namespace avm {

// Role interfaces are intentionally independent from IModule: a concrete module
// class implements IModule plus the role interface it provides.

class IInputSource {
public:
    virtual ~IInputSource() = default;
    virtual Status acquire(FrameSet& out) = 0;
};

class IStateMachine {
public:
    virtual ~IStateMachine() = default;
    virtual void dispatch(const Event& event) = 0;
    virtual ViewState snapshot() const = 0;
};

class ICalibrationProvider {
public:
    virtual ~ICalibrationProvider() = default;
    virtual std::shared_ptr<const RuntimeCalibration> runtime_calibration() const = 0;
};

class IStitcher {
public:
    virtual ~IStitcher() = default;
    virtual Status process(const FrameSet& input, const RuntimeCalibration& calibration, Frame& out) = 0;
};

class IUiOverlay {
public:
    virtual ~IUiOverlay() = default;
    virtual Status build(const ViewState& view, UiDrawList& out) = 0;
};

class IRenderer {
public:
    virtual ~IRenderer() = default;
    virtual Status render(const Frame& scene, const ViewState& view, const UiDrawList& ui) = 0;
};

class IOutputSink {
public:
    virtual ~IOutputSink() = default;
    virtual Status present() = 0;
};

} // namespace avm
