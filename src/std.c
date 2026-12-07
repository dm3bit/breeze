// SPDX-License-Identifier: MIT
#include "breeze_std.h"
#include "builder.h"

#include <math.h>

typedef struct {
    double started;
    double previous;
} wait_state_t;

typedef struct {
    wait_state_t time;
    double duration;
} random_wait_state_t;

static bool valid_number(double value)
{
    return isfinite(value) && value >= 0.0;
}

static double unit_random(breeze_std_random_fn random, void* context, const void* parameters)
{
    return (double)random(context, parameters) * 0x1p-32;
}

static breeze_status_t wait_until(void* context, const void* parameters, void* state)
{
    (void)state;
    const breeze_std_predicate_t* config = parameters;
    return config->predicate(context, config->parameters) ? BREEZE_SUCCESS : BREEZE_RUNNING;
}

static breeze_status_t wait_while(void* context, const void* parameters, void* state)
{
    (void)state;
    const breeze_std_predicate_t* config = parameters;
    return config->predicate(context, config->parameters) ? BREEZE_RUNNING : BREEZE_SUCCESS;
}

static bool random_chance(void* context, const void* parameters)
{
    const breeze_std_random_chance_t* config = parameters;
    if (config->probability == 0.0) {
        return false;
    }
    if (config->probability == 1.0) {
        return true;
    }
    return unit_random(config->random, context, config->parameters) < config->probability;
}

/* Valid clock values are finite and nonnegative. A negative previous
 * time denotes a newly entered wait, including clocks starting at zero. */
static void enter_wait(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    *(wait_state_t*)state = (wait_state_t){.previous = -1.0};
}

static void enter_random_wait(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    *(random_wait_state_t*)state = (random_wait_state_t){.time = {.previous = -1.0}};
}

static breeze_status_t advance_wait(wait_state_t* state, double now, double duration)
{
    if (!valid_number(now) || now < state->previous) {
        return BREEZE_FAILURE;
    }
    state->previous = now;
    return now - state->started >= duration ? BREEZE_SUCCESS : BREEZE_RUNNING;
}

static breeze_status_t wait_time(void* context, const void* parameters, void* memory)
{
    const breeze_std_wait_time_t* config = parameters;
    wait_state_t* state = memory;
    const double now = config->clock(context, config->parameters);
    if (state->previous < 0.0) {
        if (!valid_number(now)) {
            return BREEZE_FAILURE;
        }
        *state = (wait_state_t){.started = now, .previous = now};
    }
    return advance_wait(state, now, config->duration);
}

static breeze_status_t random_wait_time(void* context, const void* parameters, void* memory)
{
    const breeze_std_random_wait_time_t* config = parameters;
    random_wait_state_t* state = memory;
    const double now = config->clock(context, config->clock_parameters);
    if (state->time.previous < 0.0) {
        if (!valid_number(now)) {
            return BREEZE_FAILURE;
        }
        double duration = config->minimum;
        if (config->minimum != config->maximum) {
            const double u = unit_random(config->random, context, config->random_parameters);
            duration += (config->maximum - config->minimum) * u;
            if (duration > config->maximum) {
                duration = config->maximum;
            }
        }
        *state = (random_wait_state_t){.time = {.started = now, .previous = now},
            .duration = duration};
    }
    return advance_wait(&state->time, now, state->duration);
}

static bool append_wait_predicate(
    breeze_builder_t* builder,
    const breeze_std_predicate_t* config,
    breeze_action_tick_fn tick
)
{
    if (!config || !config->predicate) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    const breeze_action_desc_t desc = {.tick = tick, .parameters = config};
    return breeze_builder_action_copy(builder, &desc, sizeof(*config));
}

bool breeze_builder_wait_until(breeze_builder_t* builder, const breeze_std_predicate_t* config)
{
    return append_wait_predicate(builder, config, wait_until);
}

bool breeze_builder_wait_while(breeze_builder_t* builder, const breeze_std_predicate_t* config)
{
    return append_wait_predicate(builder, config, wait_while);
}

bool breeze_builder_random_chance(breeze_builder_t* builder, const breeze_std_random_chance_t* config)
{
    if (!config || !config->random || !valid_number(config->probability) || config->probability > 1.0) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    return breeze_builder_condition_copy(builder, random_chance, config, sizeof(*config));
}

static bool append_timed_wait(breeze_builder_t* builder, const void* config, size_t size, bool random)
{
    const breeze_action_desc_t desc = {
        .enter = random ? enter_random_wait : enter_wait,
        .tick = random ? random_wait_time : wait_time,
        .parameters = config,
        .state_size = random ? sizeof(random_wait_state_t) : sizeof(wait_state_t),
        .state_alignment = random ? _Alignof(random_wait_state_t) : _Alignof(wait_state_t),
    };
    return breeze_builder_action_copy(builder, &desc, size);
}

bool breeze_builder_wait_time(breeze_builder_t* builder, const breeze_std_wait_time_t* config)
{
    if (!config || !config->clock || !valid_number(config->duration)) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    return append_timed_wait(builder, config, sizeof(*config), false);
}

bool breeze_builder_random_wait_time(breeze_builder_t* builder, const breeze_std_random_wait_time_t* config)
{
    if (!config || !config->clock || !config->random || !valid_number(config->minimum) ||
        !valid_number(config->maximum) || config->minimum > config->maximum) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    return append_timed_wait(builder, config, sizeof(*config), true);
}
