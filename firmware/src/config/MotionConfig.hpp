#pragma once

#include <cstdint>

namespace motion_config {

constexpr double STEPS_PER_REVOLUTION = 200.0 * 16.0;
constexpr double LEADSCREW_MM_PER_REVOLUTION = 1.5875;
constexpr double STEPS_PER_MM[4] = {
    STEPS_PER_REVOLUTION / LEADSCREW_MM_PER_REVOLUTION,
    STEPS_PER_REVOLUTION / LEADSCREW_MM_PER_REVOLUTION,
    STEPS_PER_REVOLUTION / LEADSCREW_MM_PER_REVOLUTION,
    STEPS_PER_REVOLUTION / LEADSCREW_MM_PER_REVOLUTION,
};

constexpr double MAX_AXIS_SPEED_MM_MIN = 120.0;
constexpr double MAX_JOG_SPEED_MM_MIN = 400.0;
constexpr double ACCELERATION_MM_S2 = 10.0;

constexpr uint32_t MIN_CUT_STEP_INTERVAL_US = (60.0 * 1000000) / (MAX_AXIS_SPEED_MM_MIN * STEPS_PER_MM[0]);
constexpr uint32_t MIN_JOG_INTERVAL_US = (60.0 * 1000000) / (MAX_JOG_SPEED_MM_MIN * STEPS_PER_MM[0]) + 1;

} // namespace motion_config
