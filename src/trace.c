// SPDX-License-Identifier: MIT
#include "breeze_trace.h"
#include "instance.h"

bool breeze_trace_supported(void)
{
#ifdef BREEZE_ENABLE_TRACE
    return true;
#else
    return false;
#endif
}

breeze_error_t breeze_instance_set_trace(
    breeze_instance_t* instance,
    breeze_trace_fn sink,
    void* context
)
{
    if (!instance) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    if (instance->busy) {
        return BREEZE_ERROR_BUSY;
    }
#ifdef BREEZE_ENABLE_TRACE
    instance->trace_sink = sink;
    instance->trace_context = sink ? context : NULL;
#else
    (void)context;
    if (sink) {
        return BREEZE_ERROR_UNSUPPORTED_FEATURE;
    }
#endif
    return BREEZE_ERROR_NONE;
}
