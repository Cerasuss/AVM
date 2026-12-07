#pragma once

#include <cstdint>
#include <vector>

#include "avm/module_roles.h"
#include "avm/status.h"

namespace avm {

class ILogger;
class ModuleManager;

// Single-threaded work loop (README 12.2 debug mode):
//   acquire -> state update -> stitch -> ui build -> render -> output present
class Pipeline {
public:
    Pipeline(ILogger* logger, ModuleManager& modules);

    // Processes one frame set; returns the input status on failure.
    Status run_one_frame();

    std::uint64_t frames_processed() const { return frames_; }

private:
    void log_summary();

    ILogger* logger_ = nullptr;
    IInputSource* input_ = nullptr;
    IStateMachine* state_machine_ = nullptr;
    ICalibrationProvider* calibration_ = nullptr;
    IStitcher* stitcher_ = nullptr;
    IRenderer* renderer_ = nullptr;
    IUiOverlay* ui_ = nullptr;
    std::vector<IOutputSink*> outputs_;

    std::uint64_t frames_ = 0;
    std::uint64_t stitched_ = 0;
    std::uint64_t stitch_skipped_ = 0;
    std::uint64_t input_failures_ = 0;
    std::int64_t max_e2e_ms_ = 0;
    std::int64_t last_summary_ms_ = 0;
    bool warned_missing_calibration_ = false;
    bool warned_missing_input_ = false;
};

} // namespace avm
