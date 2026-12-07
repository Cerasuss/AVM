#include "pipeline.h"

#include "avm/services.h"
#include "pal/time/time.h"
#include "runtime/module_manager/module_manager.h"

namespace avm {

Pipeline::Pipeline(ILogger* logger, ModuleManager& modules)
    : logger_(logger)
{
    input_ = modules.input_source();
    state_machine_ = modules.state_machine();
    calibration_ = modules.calibration_provider();
    stitcher_ = modules.stitcher();
    renderer_ = modules.renderer();
    ui_ = modules.ui_overlay();
    outputs_ = modules.output_sinks();

    if (input_ == nullptr && logger_ != nullptr) {
        logger_->log(LogLevel::Error, "pipeline", "no input source available");
    }
    if (outputs_.empty() && logger_ != nullptr) {
        logger_->log(LogLevel::Warn, "pipeline", "no output sink configured");
    }
}

Status Pipeline::run_one_frame()
{
    if (input_ == nullptr) {
        if (!warned_missing_input_) {
            warned_missing_input_ = true;
            if (logger_ != nullptr) {
                logger_->log(LogLevel::Error, "pipeline", "input source missing, pipeline halted");
            }
        }
        return Status::Failed;
    }

    const std::int64_t started_ms = pal::monotonic_ms();

    FrameSet frame_set;
    Status status = input_->acquire(frame_set);
    if (status != Status::Ok) {
        ++input_failures_;
        if (state_machine_ != nullptr) {
            state_machine_->dispatch(Event{EventType::InputTimeout, 0});
        }
        return status;
    }

    if (state_machine_ != nullptr) {
        state_machine_->dispatch(Event{EventType::InputReady, 0});
    }
    const ViewState view = state_machine_ != nullptr ? state_machine_->snapshot() : ViewState{};

    auto runtime_calibration = calibration_ != nullptr ? calibration_->runtime_calibration() : nullptr;
    if (runtime_calibration == nullptr && !warned_missing_calibration_) {
        warned_missing_calibration_ = true;
        if (logger_ != nullptr) {
            logger_->log(LogLevel::Warn, "pipeline", "calibration not ready, stitch/render skipped");
        }
    }

    Frame scene;
    Status stitch_status = Status::NotReady;
    if (stitcher_ != nullptr && runtime_calibration != nullptr) {
        stitch_status = stitcher_->process(frame_set, *runtime_calibration, scene);
    }
    if (stitch_status == Status::Ok) {
        ++stitched_;
    } else {
        ++stitch_skipped_;
        if (state_machine_ != nullptr) {
            state_machine_->dispatch(Event{EventType::CalibInvalid, 0});
        }
    }

    UiDrawList draw_list;
    if (ui_ != nullptr) {
        ui_->build(view, draw_list);
    }

    if (stitch_status == Status::Ok && renderer_ != nullptr) {
        renderer_->render(scene, view, draw_list);
    }

    for (IOutputSink* sink : outputs_) {
        if (sink != nullptr) {
            sink->present();
        }
    }

    ++frames_;

    const std::int64_t e2e_ms = pal::monotonic_ms() - started_ms;
    if (e2e_ms > max_e2e_ms_) {
        max_e2e_ms_ = e2e_ms;
    }

    if (started_ms - last_summary_ms_ >= 1000) {
        last_summary_ms_ = started_ms;
        log_summary();
    }
    return Status::Ok;
}

void Pipeline::log_summary()
{
    if (logger_ == nullptr) {
        return;
    }
    logger_->log(LogLevel::Info, "pipeline",
                  "frames=%llu stitched=%llu stitch_skipped=%llu input_failures=%llu e2e_max_ms=%lld",
                  static_cast<unsigned long long>(frames_),
                  static_cast<unsigned long long>(stitched_),
                  static_cast<unsigned long long>(stitch_skipped_),
                  static_cast<unsigned long long>(input_failures_),
                  static_cast<long long>(max_e2e_ms_));
}

} // namespace avm
