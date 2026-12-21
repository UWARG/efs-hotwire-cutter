#pragma once

#include "../motion/MotionTypes.hpp"

class StepDirDriver {
public:
    StepDirDriver(
        bool xlDirInverted,
        bool ylDirInverted,
        bool xrDirInverted,
        bool yrDirInverted
    );

    // XL=X, YL=Y, XR=A, YR=Z.
    bool init();
    bool ready() const;
    void enableAll();
    void disableAll();
    void setDirections(AxisMask directionPositive);
    void pulse(AxisMask axesToStep);

private:
    struct DriverPins {
        uint8_t step;
        uint8_t dir;
        uint8_t enable;
    };

    static const DriverPins DRIVER_PINS[4];
    static constexpr uint32_t STEP_PULSE_WIDTH_US = 2;
    static constexpr uint32_t DIRECTION_SETUP_TIME_US = 2;

    static uint32_t stepMask(AxisMask axes);

    AxisMask inverted_;
    bool ready_ = false;
    bool enabled_ = false;
};
