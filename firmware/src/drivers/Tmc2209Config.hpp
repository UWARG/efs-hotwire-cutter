#pragma once

#include <cstddef>
#include <cstdint>

// Blocking UART configuration
class Tmc2209Config {
public:
    static bool init();

private:
    static constexpr uint8_t GENERAL_CONFIG_ADDRESS = 0x00;
    static constexpr uint8_t UART_WRITE_COUNTER_ADDRESS = 0x02;
    static constexpr uint8_t HOLD_RUN_CURRENT_ADDRESS = 0x10;
    static constexpr uint8_t CHOPPER_CONFIG_ADDRESS = 0x6c;
    static constexpr uint32_t UART_MICROSTEP_CONTROL_BITS = (1u << 6) | (1u << 7);
    static constexpr uint32_t HOLD_RUN_CURRENT_SETTINGS = 0x00001f10;
    static constexpr uint32_t CHOPPER_CONFIG_SETTINGS = 0x04000053;
    static constexpr uint32_t UART_RESPONSE_TIMEOUT_US = 100000;

    static uint8_t crc8(const uint8_t *data, std::size_t length);
    static void beginTransaction();
    static bool receive(uint8_t *data, std::size_t length);
    static bool readRegister(uint8_t address, uint8_t reg, uint32_t &value);
    static void writeRegister(uint8_t address, uint8_t reg, uint32_t value);
    static bool configure(uint8_t address);
};
