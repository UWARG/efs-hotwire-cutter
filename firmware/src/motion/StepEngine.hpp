#pragma once

#include "DdaStepper.hpp"
#include "../drivers/StepDirDriver.hpp"
#include "pico/time.h"

enum class StepEngineState {
    Idle,
    Running,
    Faulted,
};

class StepEngine {
public:
    explicit StepEngine(StepDirDriver& driver);

    void init();
    bool start(const MotionSegment& segment);
    void stop();
    void tick();
    StepEngineState state() const;
    AxisStepCounts stepsCompleted() const;

private:
    static bool onTimer(repeating_timer_t *timer);
    void prepareRamp(const MotionSegment& segment);
    double stepTime(uint32_t step) const;
    uint32_t nextInterval();

    StepDirDriver& driver_;
    DdaStepper dda_;
    volatile StepEngineState state_ = StepEngineState::Idle;
    volatile AxisStepCounts completed_{};
    repeating_timer_t timer_{};
    uint32_t totalSteps_ = 0;
    uint32_t tickIndex_ = 0;
    uint32_t cruiseIntervalUs_ = 0;
    double rampSteps_ = 0;
    double peakRate_ = 0;
    double rampTime_ = 0;
    double duration_ = 0;
    double previousStepTime_ = 0;
};
