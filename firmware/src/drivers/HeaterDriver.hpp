#pragma once

#include <cstdint>

class HeaterDriver {
public:
    void init();
    void setPercent(uint8_t percent);
    void off();
    uint8_t percent() const;

private:
    static constexpr uint32_t PWM_FREQUENCY_HZ = 1000;
    static constexpr uint16_t PWM_PERIOD_COUNTS = 10000;

    uint8_t percent_ = 0;
};
