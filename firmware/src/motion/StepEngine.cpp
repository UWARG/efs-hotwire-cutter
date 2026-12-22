

#include "StepEngine.hpp"
#include <algorithm>
#include <cmath>
#include "../config/MotionConfig.hpp"

constexpr double ACCELERATION_STEPS_S2 =
    motion_config::ACCELERATION_MM_S2 * motion_config::STEPS_PER_MM[0];

// Constructor
StepEngine::StepEngine(StepDirDriver& driver)
    : driver_(driver), state_(StepEngineState::Idle) {}

// Initialize driver, disable motor outputs for safety, and set state
void StepEngine::init() {
    const bool initialized = driver_.init();
    driver_.disableAll(); // Disable drivers on startup for safety
    state_ = initialized ? StepEngineState::Idle : StepEngineState::Faulted;
}

// Prepare motor state and start DDA segment execution
bool StepEngine::start(const MotionSegment& segment) {
    if (state_ != StepEngineState::Idle || !driver_.ready()) {
        return false; // Engine is busy
    }

    // 1. Initialize the DDA calculation with the segment
    completed_.xl = completed_.yl = completed_.xr = completed_.yr = 0;
    dda_.start(segment);
    if (dda_.done()) return true;
    if (segment.tickIntervalUs < motion_config::MIN_JOG_INTERVAL_US) return false;
    prepareRamp(segment);

    // 2. Set direction pins from the segment parameter
    driver_.setDirections(segment.directionPositive);

    // 3. Enable motor power outputs
    driver_.enableAll();

    // 4. Update internal state
    state_ = StepEngineState::Running;

    // Call tick() using pico timer
    if (!add_repeating_timer_us(-int64_t(nextInterval()), onTimer, this, &timer_)) {
        driver_.disableAll();
        state_ = StepEngineState::Faulted;
    }
    return state_ == StepEngineState::Running;
}

// Stop execution, disable motor outputs, and return to Idle
void StepEngine::stop() {
    cancel_repeating_timer(&timer_);
    driver_.disableAll();
    if (state_ != StepEngineState::Faulted) state_ = StepEngineState::Idle;
}

// Return current engine state
StepEngineState StepEngine::state() const {
    return state_;
}

// Timer tick function: handles per-step decisions and pulse triggering
void StepEngine::tick() {
    if (state_ != StepEngineState::Running) {
        return;
    }

    // 1. Ask DDA which motors need a step pulse right now
    AxisMask mask = dda_.nextTick();

    // 2. Call the driver to execute the pulse for those motors
    driver_.pulse(mask);
    completed_.xl += mask.xl;
    completed_.yl += mask.yl;
    completed_.xr += mask.xr;
    completed_.yr += mask.yr;
    ++tickIndex_;

    // 3. Ask DDA if the segment is finished; if so, idle the engine
    if (dda_.done()) {
        state_ = StepEngineState::Idle;
    }
}

AxisStepCounts StepEngine::stepsCompleted() const {
    //technically these can be updated during the read so it can be off +- 1 tick
    // but doesnt impact net movement behaviour
    return {completed_.xl, completed_.yl, completed_.xr, completed_.yr};
}

void StepEngine::prepareRamp(const MotionSegment& segment) {
    totalSteps_ = segment.dominantSteps;
    tickIndex_ = 0;
    cruiseIntervalUs_ = segment.tickIntervalUs;
    previousStepTime_ = 0;
    if (ACCELERATION_STEPS_S2 == 0) return;

    const double requestedRate = 1000000.0 / cruiseIntervalUs_;
    rampSteps_ = std::min(totalSteps_ / 2.0,
                         requestedRate * requestedRate / (2.0 * ACCELERATION_STEPS_S2));
    peakRate_ = std::sqrt(2.0 * ACCELERATION_STEPS_S2 * rampSteps_);
    rampTime_ = peakRate_ / ACCELERATION_STEPS_S2;
    duration_ = 2.0 * rampTime_ + (totalSteps_ - 2.0 * rampSteps_) / peakRate_;
}

// Time from rest to this pulse: accelerate, cruise, then decelerate to rest.
double StepEngine::stepTime(uint32_t step) const {
    if (step <= rampSteps_) return std::sqrt(2.0 * step / ACCELERATION_STEPS_S2);
    if (step >= totalSteps_ - rampSteps_)
        return duration_ - std::sqrt(2.0 * (totalSteps_ - step) / ACCELERATION_STEPS_S2);
    return rampTime_ + (step - rampSteps_) / peakRate_;
}

uint32_t StepEngine::nextInterval() {
    if (ACCELERATION_STEPS_S2 == 0) return cruiseIntervalUs_;
    const double nextTime = stepTime(tickIndex_ + 1);
    const double intervalUs = std::ceil((nextTime - previousStepTime_) * 1000000.0);
    previousStepTime_ = nextTime;
    return static_cast<uint32_t>(std::max(double(cruiseIntervalUs_), intervalUs));
}

bool StepEngine::onTimer(repeating_timer_t *timer) {
    auto *engine = static_cast<StepEngine *>(timer->user_data);
    engine->tick();
    if (engine->state() != StepEngineState::Running) return false;
    timer->delay_us = -int64_t(engine->nextInterval());
    return true;
}
