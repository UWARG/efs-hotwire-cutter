

#include "StepEngine.hpp"
#include "../config/MotionConfig.hpp"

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
    if (segment.tickIntervalUs < motion_config::MIN_STEP_INTERVAL_US) return false;

    // 2. Set direction pins from the segment parameter
    driver_.setDirections(segment.directionPositive);

    // 3. Enable motor power outputs
    driver_.enableAll();

    // 4. Update internal state
    state_ = StepEngineState::Running;

    // Call tick() using pico timer
    if (!add_repeating_timer_us(-int64_t(segment.tickIntervalUs), onTimer, this, &timer_)) {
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

bool StepEngine::onTimer(repeating_timer_t *timer) {
    auto *engine = static_cast<StepEngine *>(timer->user_data);
    engine->tick();
    return engine->state() == StepEngineState::Running;
}
