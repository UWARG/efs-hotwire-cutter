#include "tasks/SerialTask.hpp"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "pico/stdio.h"
#include "pico/stdlib.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

#include "protocol/Command.hpp"
#include "protocol/CommandParser.hpp"

namespace {

constexpr size_t kLineBufferLength = (1 << 8); // 2^8 = 256

TaskHandle_t serial_task_handle = nullptr;

void on_stdio_chars_available(void *param)
{
    (void)param;

    if (serial_task_handle == nullptr) {
        return;
    }

    BaseType_t higher_priority_task_woken = pdFALSE;
    vTaskNotifyGiveFromISR(serial_task_handle, &higher_priority_task_woken);
    portYIELD_FROM_ISR(higher_priority_task_woken); 
}

void handle_received_char(
    QueueHandle_t command_queue,
    int ch,
    char line_buffer[],
    size_t &line_length,
    bool &line_overflowed
)
{
    if (ch == '\r') {
        return;
    }

    if (ch == '\n') {
        if (line_overflowed) {
            line_overflowed = false;
            line_length = 0;
            return;
        }

        line_buffer[line_length] = '\0';

        Command command;
        if (CommandParser::parse(line_buffer, &command)) {
            // STOP and heat off must not wait behind queued motion.
            const bool stopping = command.type == CommandType::Stop ||
                (command.type == CommandType::Heat && command.data.heat_percent == 0);
            if (stopping) {
                xQueueReset(command_queue);
            }
            const bool urgent = command.type == CommandType::Stop ||
                                command.type == CommandType::Heat ||
                                command.type == CommandType::Status ||
                                command.type == CommandType::Hello;
            const BaseType_t sent = urgent ? xQueueSendToFront(command_queue, &command, 0)
                                          : xQueueSend(command_queue, &command, 0);
            if (sent != pdTRUE) {
                printf("ERR CODE=COMMAND_QUEUE_FULL\n");
            }
        } else {
            printf("INVALID\n");
        }

        line_length = 0;
        return;
    }

    if (line_overflowed) {
        return;
    }

    if (line_length >= kLineBufferLength - 1) {
        printf("ERR: Line too Long\n");
        line_length = 0;
        line_overflowed = true;
        return;
    }

    line_buffer[line_length] = static_cast<char>(ch);
    ++line_length;
}

void drain_available_chars(
    QueueHandle_t command_queue,
    char line_buffer[],
    size_t &line_length,
    bool &line_overflowed
)
{
    int ch;
    while ((ch = getchar_timeout_us(0)) != PICO_ERROR_TIMEOUT) {
        handle_received_char(
            command_queue,
            ch,
            line_buffer,
            line_length,
            line_overflowed
        );
    }
}

} // namespace

void serial_task(void *params)
{
    auto command_queue = static_cast<QueueHandle_t>(params);

    char line_buffer[kLineBufferLength] = {};
    size_t line_length = 0;
    bool line_overflowed = false;

    serial_task_handle = xTaskGetCurrentTaskHandle();
    stdio_set_chars_available_callback(on_stdio_chars_available, nullptr);
    printf("READY\n");

    while (true) {
        drain_available_chars(
            command_queue,
            line_buffer,
            line_length,
            line_overflowed
        );
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }
}
