#include "Tmc2209Config.hpp"

#include "hardware/gpio.h"
#include "hardware/uart.h"
#include "pico/stdlib.h"

#include "../config/BoardPins.hpp"

//8 bit cyclic redundancy check
uint8_t Tmc2209Config::crc8(const uint8_t *data, std::size_t length)
{
    uint8_t crc = 0;
    for (std::size_t i = 0; i < length; ++i) {
        uint8_t byte = data[i];
        for (uint8_t bit = 0; bit < 8; ++bit) {
            crc = ((crc >> 7) ^ (byte & 1)) ? (crc << 1) ^ 0x07 : crc << 1;
            byte >>= 1;
        }
    }
    return crc;
}

void Tmc2209Config::beginTransaction() //only run during driver init so blocking doesnt matter
{
    sleep_us(1000);
    while (uart_is_readable(uart1)) (void)uart_getc(uart1);
}

bool Tmc2209Config::receive(uint8_t *data, std::size_t length)
{
    const uint32_t start = time_us_32();
    std::size_t received = 0;
    while (received < length) {
        if (static_cast<uint32_t>(time_us_32() - start) >= UART_RESPONSE_TIMEOUT_US) return false;
        if (uart_is_readable(uart1)) data[received++] = uart_getc(uart1);
    }
    return true;
}

bool Tmc2209Config::readRegister(uint8_t address, uint8_t reg, uint32_t &value)
{
    uint8_t request[] = {0x05, address, reg, 0};
    uint8_t response[12]; // Four request bytes followed by eight reply bytes
    request[3] = crc8(request, 3);
    beginTransaction();
    uart_write_blocking(uart1, request, sizeof(request));
    if (!receive(response, sizeof(response))) return false;
    const uint8_t *reply = response + sizeof(request);
    if (reply[0] != 0x05 || reply[1] != 0xff || reply[2] != reg ||
        crc8(reply, 7) != reply[7]) return false;
    value = (uint32_t(reply[3]) << 24) | (uint32_t(reply[4]) << 16) |
            (uint32_t(reply[5]) << 8) | uint32_t(reply[6]);
    return true;
}

void Tmc2209Config::writeRegister(uint8_t address, uint8_t reg, uint32_t value)
{
    uint8_t packet[] = {0x05, address, uint8_t(reg | 0x80),
                        uint8_t(value >> 24), uint8_t(value >> 16),
                        uint8_t(value >> 8), uint8_t(value), 0};
    packet[7] = crc8(packet, 7);
    beginTransaction();
    uart_write_blocking(uart1, packet, sizeof(packet));
}

bool Tmc2209Config::configure(uint8_t address)
{
    uint32_t before, after, gconf;
    if (!readRegister(address, UART_WRITE_COUNTER_ADDRESS, before) || !readRegister(address, GENERAL_CONFIG_ADDRESS, gconf))
        return false;
    writeRegister(address, GENERAL_CONFIG_ADDRESS, gconf | UART_MICROSTEP_CONTROL_BITS);
    writeRegister(address, HOLD_RUN_CURRENT_ADDRESS, HOLD_RUN_CURRENT_SETTINGS);
    writeRegister(address, CHOPPER_CONFIG_ADDRESS, CHOPPER_CONFIG_SETTINGS);
    return readRegister(address, UART_WRITE_COUNTER_ADDRESS, after) && uint8_t(after - before) == 3;
}

bool Tmc2209Config::init()
{
    uart_init(uart1, 115200);
    gpio_set_function(pins::MOTOR_UART_TX_PIN, GPIO_FUNC_UART);
    gpio_set_function(pins::MOTOR_UART_RX_PIN, GPIO_FUNC_UART);
    uart_set_format(uart1, 8, 1, UART_PARITY_NONE);
    uart_set_hw_flow(uart1, false, false);
    const uint8_t addresses[] = {
        pins::X_UART_ADDRESS, pins::Y_UART_ADDRESS,
        pins::Z_UART_ADDRESS, pins::A_UART_ADDRESS,
    };
    for (uint8_t address : addresses) {
        if (!configure(address)) return false;
    }
    return true;
}
