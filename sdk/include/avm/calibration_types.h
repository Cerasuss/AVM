#pragma once

#include <cstdint>

namespace avm {

struct CalibrationData {
    std::uint64_t schema_version = 0;
    std::uint64_t calibration_version = 0;
    std::uint64_t calibration_id = 0;
};

struct RuntimeCalibration {
    CalibrationData data;
};

} // namespace avm
