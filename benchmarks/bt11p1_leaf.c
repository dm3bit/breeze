// SPDX-License-Identifier: MIT
#include "bt11p1_leaf.h"
bool ceiling_condition(void* context, const void* parameters)
{
    (void)parameters;
    return ((ceiling_agent_t*)context)->phase < 16u;
}
breeze_condition_fn ceiling_callback(void)
{
    return ceiling_condition;
}
breeze_status_t ceiling_running(void* context, const void* parameters, void* state)
{
    (void)parameters;
    (void)state;
    ++((ceiling_agent_t*)context)->ticks;
    return BREEZE_RUNNING;
}
