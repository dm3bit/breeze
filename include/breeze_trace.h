// SPDX-License-Identifier: MIT
#ifndef BREEZE_TRACE_H
#define BREEZE_TRACE_H

#include "breeze.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BREEZE_TRACE_NO_NODE SIZE_MAX

typedef enum {
    BREEZE_TRACE_TICK_BEGIN,
    BREEZE_TRACE_TICK_END,
    BREEZE_TRACE_NODE_ENTER,
    BREEZE_TRACE_NODE_RESULT,
    BREEZE_TRACE_ACTION_ENTER,
    BREEZE_TRACE_ACTION_EXIT,
    BREEZE_TRACE_SUBTREE_ABORT,
    BREEZE_TRACE_INSTANCE_RESET,
} breeze_trace_kind_t;

typedef struct {
    breeze_trace_kind_t kind;
    size_t index;
    /* Only NODE_RESULT and TICK_END: status valid when error == NONE. */
    breeze_error_t error;
    breeze_status_t status;
    /* Only ACTION_EXIT. */
    breeze_exit_reason_t reason;
} breeze_trace_event_t;

/* Synchronous notification. Event pointer is valid only during the call.
 * Instance is busy; do not mutate/destroy it or retain the event pointer. */
typedef void (*breeze_trace_fn)(
    const breeze_instance_t* instance,
    const breeze_trace_event_t* event,
    void* context
);

bool breeze_trace_supported(void);
/* NULL sink detaches. Context is borrowed. Unsupported builds reject non-NULL sinks. */
breeze_error_t breeze_instance_set_trace(
    breeze_instance_t* instance,
    breeze_trace_fn sink,
    void* context
);

#ifdef __cplusplus
}
#endif
#endif /* BREEZE_TRACE_H */
