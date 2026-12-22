#include "drivers/HeaterDriver.hpp"

#include "config/BoardPins.hpp"
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/pwm.h"

void HeaterDriver::init()
{
    gpio_init(pins::HEATER_PIN);
    gpio_put(pins::HEATER_PIN, false);
    gpio_set_dir(pins::HEATER_PIN, GPIO_OUT);

    const uint8_t slice = pwm_gpio_to_slice_num(pins::HEATER_PIN);
    pwm_config config = pwm_get_default_config();
    pwm_config_set_wrap(&config, PWM_PERIOD_COUNTS - 1);
    pwm_config_set_clkdiv(&config,
        static_cast<float>(clock_get_hz(clk_sys)) / (PWM_FREQUENCY_HZ * PWM_PERIOD_COUNTS));
    pwm_init(slice, &config, false);
    off();
    gpio_set_function(pins::HEATER_PIN, GPIO_FUNC_PWM);
    pwm_set_enabled(slice, true);
}

void HeaterDriver::setPercent(uint8_t percent)
{
    percent_ = percent > 100 ? 100 : percent;
    pwm_set_gpio_level(pins::HEATER_PIN,
        static_cast<uint16_t>(percent_ * PWM_PERIOD_COUNTS / 100));
}

void HeaterDriver::off()
{
    setPercent(0);
}

uint8_t HeaterDriver::percent() const
{
    return percent_;
}
