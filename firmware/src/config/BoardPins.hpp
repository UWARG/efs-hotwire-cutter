#pragma once

#include <cstdint>

namespace pins {

constexpr uint8_t FAN1_PIN = 17;
constexpr uint8_t HEATER_PIN = 21; // HB output

// BigTreeTech SKR Pico motor driver control pins
constexpr uint8_t X_ENABLE_PIN = 12;
constexpr uint8_t X_STEP_PIN = 11;
constexpr uint8_t X_DIR_PIN = 10;

constexpr uint8_t Y_ENABLE_PIN = 7;
constexpr uint8_t Y_STEP_PIN = 6;
constexpr uint8_t Y_DIR_PIN = 5;

constexpr uint8_t Z_ENABLE_PIN = 2;
constexpr uint8_t Z_STEP_PIN = 19;
constexpr uint8_t Z_DIR_PIN = 28;

// A axis uses the socket labeled E0 on the board
constexpr uint8_t A_ENABLE_PIN = 15;
constexpr uint8_t A_STEP_PIN = 14;
constexpr uint8_t A_DIR_PIN = 13;

constexpr uint8_t MOTOR_UART_RX_PIN = 9;
constexpr uint8_t MOTOR_UART_TX_PIN = 8;

constexpr uint8_t X_UART_ADDRESS = 0;
constexpr uint8_t Y_UART_ADDRESS = 2;
constexpr uint8_t Z_UART_ADDRESS = 1;
constexpr uint8_t A_UART_ADDRESS = 3;

} // namespace pins
