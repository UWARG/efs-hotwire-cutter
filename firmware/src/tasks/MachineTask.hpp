#pragma once

#include "FreeRTOS.h"
#include "queue.h"
#include "motion/MotionTypes.hpp"
#include "protocol/Command.hpp"

class StepEngine;

class MachineController {
public:
    MachineController(QueueHandle_t command_queue, StepEngine &engine);
    void run();
    bool moving() const;
    void completeMove();
    void handle(const Command &command);

private:
    // JOG: relative, MOVE: absolute
    // Positions are signed pulse counts
    bool planMove(const Command &command, MotionSegment &segment) const;
    void startMove(const Command &command);
    void currentPosition(int32_t result[4]) const;
    void updatePosition();
    void acknowledge(const char *name) const;
    void print_status() const;

    QueueHandle_t command_queue_;
    StepEngine &engine_;
    int32_t position_[4] = {};
    AxisMask direction_{};
    CommandType active_command_ = CommandType::Invalid;
    bool zeroed_ = false;
    bool run_active_ = false;
};

void machine_task(void *params);
