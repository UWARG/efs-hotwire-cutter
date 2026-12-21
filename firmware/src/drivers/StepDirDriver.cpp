#include "StepDirDriver.hpp"

#include "hardware/gpio.h"
#include "Tmc2209Config.hpp"
#include "pico/stdlib.h"

#include "../config/BoardPins.hpp"

const StepDirDriver::DriverPins StepDirDriver::DRIVER_PINS[4] = {
    {pins::X_STEP_PIN, pins::X_DIR_PIN, pins::X_ENABLE_PIN},
    {pins::Y_STEP_PIN, pins::Y_DIR_PIN, pins::Y_ENABLE_PIN},
    {pins::A_STEP_PIN, pins::A_DIR_PIN, pins::A_ENABLE_PIN},
    {pins::Z_STEP_PIN, pins::Z_DIR_PIN, pins::Z_ENABLE_PIN},
};

uint32_t StepDirDriver::stepMask(AxisMask axes)
{
    return (axes.xl ? 1u << pins::X_STEP_PIN : 0) |
           (axes.yl ? 1u << pins::Y_STEP_PIN : 0) |
           (axes.xr ? 1u << pins::A_STEP_PIN : 0) |
           (axes.yr ? 1u << pins::Z_STEP_PIN : 0);
}

StepDirDriver::StepDirDriver(bool xl, bool yl, bool xr, bool yr)
    : inverted_{xl, yl, xr, yr}
{
}

bool StepDirDriver::init()
{
    ready_ = false;
    enabled_ = false;
    for (uint8_t i = 0; i < 4; ++i) {
        const DriverPins &driver = DRIVER_PINS[i];
        const uint8_t outputs[] = {driver.enable, driver.step, driver.dir};
        for (uint8_t j = 0; j < 3; ++j) {
            const uint8_t pin = outputs[j];
            gpio_init(pin);
            gpio_put(pin, pin == driver.enable);
            gpio_set_dir(pin, GPIO_OUT);
        }
    }

    if (!Tmc2209Config::init()) return false;
    ready_ = true;
    setDirections({});
    return true;
}

bool StepDirDriver::ready() const { return ready_; }

void StepDirDriver::enableAll()
{
    if (!ready_ || enabled_) return;
    for (const auto &driver : DRIVER_PINS) gpio_put(driver.enable, false);
    busy_wait_us_32(10);
    enabled_ = true;
}

void StepDirDriver::disableAll()
{
    enabled_ = false;
    for (const auto &driver : DRIVER_PINS) gpio_put(driver.enable, true);
    gpio_clr_mask(stepMask({true, true, true, true}));
}

void StepDirDriver::setDirections(AxisMask positive)
{
    if (!ready_) return;
    gpio_put(pins::X_DIR_PIN, positive.xl != inverted_.xl);
    gpio_put(pins::Y_DIR_PIN, positive.yl != inverted_.yl);
    gpio_put(pins::A_DIR_PIN, positive.xr != inverted_.xr);
    gpio_put(pins::Z_DIR_PIN, positive.yr != inverted_.yr);
    busy_wait_us_32(DIRECTION_SETUP_TIME_US);
}

void StepDirDriver::pulse(AxisMask axes)
{
    if (!ready_ || !enabled_) return;
    const uint32_t mask = stepMask(axes);
    if (mask == 0) return;
    gpio_set_mask(mask);
    busy_wait_us_32(STEP_PULSE_WIDTH_US);
    gpio_clr_mask(mask);
}
