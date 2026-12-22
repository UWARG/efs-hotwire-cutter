#include "pico/stdlib.h"
#include <stdio.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

#include "protocol/Command.hpp"
#include "config/BoardPins.hpp"
#include "drivers/HeaterDriver.hpp"
#include "drivers/StepDirDriver.hpp"
#include "motion/StepEngine.hpp"
#include "tasks/MachineTask.hpp"
#include "tasks/SerialTask.hpp"

namespace {

constexpr UBaseType_t kCommandQueueDepth = 16;

} // namespace

extern "C" void vApplicationTickHook(void)
{
}

extern "C" void vApplicationMallocFailedHook(void)
{
    taskDISABLE_INTERRUPTS();
    while (true) {
    }
}

extern "C" void vApplicationStackOverflowHook(TaskHandle_t task, char *task_name)
{
    (void)task;
    (void)task_name;

    taskDISABLE_INTERRUPTS();
    while (true) {
    }
}

int main()
{
    static HeaterDriver heater;
    heater.init();

    gpio_init(pins::FAN1_PIN);
    gpio_put(pins::FAN1_PIN, true);
    gpio_set_dir(pins::FAN1_PIN, GPIO_OUT);

    stdio_init_all();

    // positive X/Y is high; positive Z/A is low.
    static StepDirDriver driver(false, false, true, true);
    static StepEngine step_engine(driver);
    step_engine.init();
    if (step_engine.state() == StepEngineState::Faulted) {
        while (true) {
            printf("Driver initialization failed\n");
            sleep_ms(1000);
        }
    }

    QueueHandle_t command_queue =
        xQueueCreate(kCommandQueueDepth, sizeof(Command));
    configASSERT(command_queue != nullptr);
    static MachineController machine(command_queue, step_engine, heater);

    xTaskCreate(
        machine_task,
        "machine",
        1024,
        &machine,
        tskIDLE_PRIORITY + 2,
        NULL
    );
    xTaskCreate(
        serial_task,
        "serial",
        1024,
        command_queue,
        tskIDLE_PRIORITY + 1,
        NULL
    );
    vTaskStartScheduler();

    while (true) {
    }
}
