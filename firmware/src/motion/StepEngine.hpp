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

    StepDirDriver& driver_;
    DdaStepper dda_;
    volatile StepEngineState state_ = StepEngineState::Idle;
    volatile AxisStepCounts completed_{};
    repeating_timer_t timer_{};
};
