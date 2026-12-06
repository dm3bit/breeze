// SPDX-License-Identifier: MIT
#ifndef BREEZE_INTERNAL_TRACE_H
#define BREEZE_INTERNAL_TRACE_H

#include "instance.h"

#ifdef BREEZE_ENABLE_TRACE
static inline void breeze_trace_emit(
    breeze_instance_t* instance,
    breeze_trace_event_t event
)
{
    if (instance->trace_sink) {
        instance->trace_sink(instance, &event, instance->trace_context);
    }
}
#define BREEZE_TRACE(instance, ...) \
    breeze_trace_emit((instance), (breeze_trace_event_t){__VA_ARGS__})
#else
#define BREEZE_TRACE(instance, ...) ((void)0)
#endif

#endif /* BREEZE_INTERNAL_TRACE_H */
