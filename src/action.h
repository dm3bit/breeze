// SPDX-License-Identifier: MIT
#ifndef BREEZE_ACTION_H
#define BREEZE_ACTION_H

#include "instance.h"
#include "trace.h"

/* Shared action completion logic; keep state transition before the callback. */
static inline void finish_action_prepared(
    breeze_instance_t* instance,
    const breeze_node_t* node,
    breeze_action_state_t* state,
    void* user_state,
    breeze_exit_reason_t reason
)
{
    const breeze_action_definition_t* action = &node->data.action;

    state->active = false;

    if (action->desc.exit) {
        action->desc.exit(
            instance->context,
            action->desc.parameters,
            user_state,
            reason
        );
    }
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_ACTION_EXIT,
        .index = (size_t)(node - instance->tree->nodes), .reason = reason);
}

static inline void finish_action(
    breeze_instance_t* instance,
    const breeze_node_t* node,
    breeze_exit_reason_t reason
)
{
    finish_action_prepared(instance, node,
        breeze_instance_state(instance, node->state_offset),
        breeze_instance_state(instance, node->data.action.user_state_offset), reason);
}

#endif /* BREEZE_ACTION_H */
