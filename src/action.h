// SPDX-License-Identifier: MIT
#ifndef BREEZE_ACTION_H
#define BREEZE_ACTION_H

#include "instance.h"
#include "trace.h"

/* Shared action completion logic; keep state transition before the callback. */
static void finish_action(
    breeze_instance_t* instance,
    const breeze_node_t* node,
    breeze_exit_reason_t reason
)
{
    breeze_action_state_t* state =
        breeze_instance_state(instance, node->state_offset);
    const breeze_action_definition_t* action = &node->data.action;

    state->active = false;

    if (action->desc.exit) {
        action->desc.exit(
            instance->context,
            action->desc.parameters,
            breeze_instance_state(instance, action->user_state_offset),
            reason
        );
    }
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_ACTION_EXIT,
        .index = (size_t)(node - instance->tree->nodes), .reason = reason);
}

#endif /* BREEZE_ACTION_H */
