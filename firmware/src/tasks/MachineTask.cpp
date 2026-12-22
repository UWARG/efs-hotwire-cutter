#include "tasks/MachineTask.hpp"

#include <stdio.h>
#include <algorithm>
#include <cmath>

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

#include "protocol/Command.hpp"
#include "config/MotionConfig.hpp"
#include "motion/StepEngine.hpp"
#include "drivers/HeaterDriver.hpp"

constexpr uint8_t NUMBER_OF_AXES = 4;
constexpr uint32_t MICROSECONDS_PER_MINUTE = 60 * 1000000;
constexpr TickType_t CONNECTION_TIMEOUT_TICKS = pdMS_TO_TICKS(3000);
constexpr TickType_t CONNECTION_CHECK_TICKS = pdMS_TO_TICKS(20);
constexpr TickType_t PREHEAT_DURATION_TICKS = pdMS_TO_TICKS(5000);

MachineController::MachineController(QueueHandle_t command_queue, StepEngine &engine, HeaterDriver &heater)
    : command_queue_(command_queue), engine_(engine), heater_(heater)
{
}

bool MachineController::moving() const
{
    return active_command_ != CommandType::Invalid;
}

void MachineController::completeMove()
{
    if (!moving() || engine_.state() == StepEngineState::Running) return;
    const CommandType completed = active_command_;
    updatePosition();
    active_command_ = CommandType::Invalid;
    acknowledge(completed == CommandType::Jog ? "JOG" : "MOVE4");
}

void MachineController::handle(const Command &command)
{
    switch (command.type) {
    case CommandType::Hello:
        printf("ACK\n");
        return;

    case CommandType::Status:
        last_status_tick_ = xTaskGetTickCount();
        print_status();
        return;

    case CommandType::Heat:
        if (command.data.heat_percent == 0 || (!moving() && job_state_ == JobState::Idle)) {
            if (command.data.heat_percent == 0) {
                shutdown();
            } else {
                heater_.setPercent(command.data.heat_percent);
                last_status_tick_ = xTaskGetTickCount();
            }
            acknowledge("HEAT");
        } else {
            printf("INVALID\n");
        }
        return;

    case CommandType::SetZero:
        if (moving() || job_state_ != JobState::Idle) break;
        for (uint8_t i = 0; i < NUMBER_OF_AXES; ++i) position_[i] = 0;
        zeroed_ = true;
        acknowledge("SET_ZERO");
        return;

    case CommandType::RunBegin:
        if (zeroed_ && !moving() && job_state_ == JobState::Idle) {
            heater_.setPercent(command.data.heat_percent);
            last_status_tick_ = xTaskGetTickCount();
            preheat_started_tick_ = last_status_tick_;
            job_state_ = command.data.heat_percent != 0 ? JobState::Preheating : JobState::Running;
            if (job_state_ == JobState::Running) acknowledge("RUN_BEGIN");
        } else {
            printf("INVALID\n");
        }
        return;

    case CommandType::RunEnd:
        if (job_state_ == JobState::Running && !moving()) {
            shutdown();
            acknowledge("RUN_END");
        } else {
            printf("INVALID\n");
        }
        return;

    case CommandType::Stop:
        shutdown();
        acknowledge("STOP");
        return;

    case CommandType::Jog:
    case CommandType::Move4:
        if (zeroed_ && !moving() && job_state_ != JobState::Preheating &&
            (command.type != CommandType::Jog || job_state_ == JobState::Idle)) {
            startMove(command);
            return;
        }
        break;

    case CommandType::Invalid:
        break;
    }
    printf("INVALID\n");
}

bool MachineController::planMove(const Command &command, MotionSegment &segment) const
{   

    
    double target_mm[NUMBER_OF_AXES];
    for (uint8_t i = 0; i < NUMBER_OF_AXES; ++i)
        target_mm[i] = position_[i] / motion_config::STEPS_PER_MM[i];

    double feedrate;
    // determine the target position when given a displacement or a final position
    if (command.type == CommandType::Jog) {
        const uint8_t axis = static_cast<uint8_t>(command.data.jog.axis);
        target_mm[axis] += command.data.jog.distance_mm;
        feedrate = command.data.jog.feedrate_mm_min;
    } else if (command.type == CommandType::Move4) {
        const auto &move = command.data.move4;
        target_mm[0] = move.xl_mm;
        target_mm[1] = move.yl_mm;
        target_mm[2] = move.xr_mm;
        target_mm[3] = move.yr_mm;
        feedrate = move.feedrate_mm_min;
    } else {
        return false;
    }
    if (feedrate <= 0) return false;

    uint32_t steps[NUMBER_OF_AXES];
    bool positive[NUMBER_OF_AXES];
    double distance_mm[NUMBER_OF_AXES];
    segment = {};
    // fill the movements for XL, YL, XR, YR in that order
    for (uint8_t i = 0; i < NUMBER_OF_AXES; ++i) {
        const double target_steps = std::round(target_mm[i] * motion_config::STEPS_PER_MM[i]);
        if (target_steps < INT32_MIN || target_steps > INT32_MAX)
            return false;
        const int64_t delta = static_cast<int64_t>(target_steps) - position_[i];
        const int64_t count = delta < 0 ? -delta : delta;
        // DDA uses signed 32-bit doubled error terms.
        if (count > INT32_MAX / 2) return false;
        steps[i] = static_cast<uint32_t>(count);
        positive[i] = delta > 0;
        distance_mm[i] = delta / motion_config::STEPS_PER_MM[i];
        // dda needs largest pulse counts to coordinate axes
        segment.dominantSteps = std::max(segment.dominantSteps, steps[i]);
    }

    //copy pulse counts and directions into the segment
    segment.steps = {steps[0], steps[1], steps[2], steps[3]};
    segment.directionPositive = {positive[0], positive[1], positive[2], positive[3]};
    if (segment.dominantSteps == 0) return true;

    // how fast to execute the move 
    const double path_mm = std::max(std::hypot(distance_mm[0], distance_mm[1]),
                                    std::hypot(distance_mm[2], distance_mm[3]));
    const uint32_t minimum_interval = command.type == CommandType::Jog
        ? motion_config::MIN_JOG_INTERVAL_US : motion_config::MIN_CUT_STEP_INTERVAL_US;
    const double interval_us = std::max(double(minimum_interval),
        std::ceil(path_mm * MICROSECONDS_PER_MINUTE / feedrate / segment.dominantSteps));
    if (interval_us > UINT32_MAX) return false;
    segment.tickIntervalUs = static_cast<uint32_t>(interval_us);
    return true;
}

void MachineController::startMove(const Command &command)
{
    MotionSegment segment;
    if (!planMove(command, segment) || !engine_.start(segment)) {
        printf("INVALID\n");
        return;
    }
    direction_ = segment.directionPositive;
    if (job_state_ == JobState::Idle && heater_.percent() == 0) last_status_tick_ = xTaskGetTickCount();
    active_command_ = command.type;
    // Includes moves that round to zero pulses.
    completeMove();
}

void MachineController::currentPosition(int32_t result[NUMBER_OF_AXES]) const
{
    for (uint8_t i = 0; i < NUMBER_OF_AXES; ++i) result[i] = position_[i];
    if (!moving()) return;
    const AxisStepCounts counts = engine_.stepsCompleted();
    const uint32_t completed[] = {counts.xl, counts.yl, counts.xr, counts.yr};
    const bool positive[] = {direction_.xl, direction_.yl, direction_.xr, direction_.yr};
    for (uint8_t i = 0; i < NUMBER_OF_AXES; ++i) {
        const int32_t steps = static_cast<int32_t>(completed[i]);
        result[i] += positive[i] ? steps : -steps;
    }
}

void MachineController::updatePosition()
{
    int32_t current[NUMBER_OF_AXES];
    currentPosition(current);
    for (uint8_t i = 0; i < NUMBER_OF_AXES; ++i) position_[i] = current[i];
}

void MachineController::shutdown()
{
    heater_.off();
    engine_.stop();
    updatePosition();
    active_command_ = CommandType::Invalid;
    job_state_ = JobState::Idle;
    xQueueReset(command_queue_);
}

void MachineController::checkConnection()
{
    if (!moving() && job_state_ == JobState::Idle && heater_.percent() == 0) return;
    if (static_cast<TickType_t>(xTaskGetTickCount() - last_status_tick_) < CONNECTION_TIMEOUT_TICKS)
        return;
    shutdown();
    printf("ERR CODE=CONNECTION_TIMEOUT\n");
}

void MachineController::completePreheat()
{
    if (job_state_ == JobState::Preheating &&
        static_cast<TickType_t>(xTaskGetTickCount() - preheat_started_tick_) >= PREHEAT_DURATION_TICKS) {
        job_state_ = JobState::Running;
        acknowledge("RUN_BEGIN");
    }
}

void MachineController::acknowledge(const char *name) const
{
    printf("OK CMD=%s BUFFER_FREE=%u\n", name,
           static_cast<uint32_t>(uxQueueSpacesAvailable(command_queue_)));
}

// all these prints being in machine controller is problematic, to be fixed
void MachineController::print_status() const
{
    int32_t current[NUMBER_OF_AXES];
    currentPosition(current);
    const char *state = !zeroed_ ? "NEED_ZERO" :
                        (moving() || job_state_ != JobState::Idle) ? "RUNNING" : "IDLE";
    const UBaseType_t used = uxQueueMessagesWaiting(command_queue_);
    const UBaseType_t free = uxQueueSpacesAvailable(command_queue_);
    const uint32_t zeroed = zeroed_ ? 1U : 0U;

    printf(
        "STATUS STATE=%s ZEROED=%u XL=%.3f YL=%.3f XR=%.3f YR=%.3f "
        "BUFFER_FREE=%u BUFFER_USED=%u HEAT=%u\n",
        state,
        zeroed,
        current[0] / motion_config::STEPS_PER_MM[0],
        current[1] / motion_config::STEPS_PER_MM[1],
        current[2] / motion_config::STEPS_PER_MM[2],
        current[3] / motion_config::STEPS_PER_MM[3],
        static_cast<unsigned>(free),
        static_cast<unsigned>(used),
        static_cast<unsigned>(heater_.percent())
    );
}

void MachineController::run()
{
    Command command;

    while (true) {
        checkConnection();
        completePreheat();
        completeMove();
        TickType_t wait = portMAX_DELAY;
        if (moving()) {
            wait = 0;
        } else if (job_state_ != JobState::Idle || heater_.percent() != 0) {
            wait = CONNECTION_CHECK_TICKS;
        }
        if (xQueuePeek(command_queue_, &command, wait) == pdTRUE) {
            const bool control = command.type == CommandType::Stop ||
                                 command.type == CommandType::Status ||
                                 command.type == CommandType::Heat ||
                                 command.type == CommandType::Hello;
            // Leave queued moves in order until preheating and the active move complete.
            if ((!moving() && job_state_ != JobState::Preheating) || control) {
                if (xQueueReceive(command_queue_, &command, 0) == pdTRUE) handle(command);
            }
        }
        if (moving() || job_state_ == JobState::Preheating) vTaskDelay(1);
    }
}

void machine_task(void *params)
{
    static_cast<MachineController *>(params)->run();
}
