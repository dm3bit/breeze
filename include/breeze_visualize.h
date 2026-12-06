// SPDX-License-Identifier: MIT
#ifndef BREEZE_VISUALIZE_H
#define BREEZE_VISUALIZE_H

#include "breeze_inspect.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BREEZE_VISUALIZE_TEXT,
    BREEZE_VISUALIZE_DOT,
} breeze_visualize_format_t;

/* Synchronous output chunks, not necessarily NUL-terminated. Return false
 * to stop. The caller must keep the tree/instance quiescent and alive for
 * the whole operation, including writer callbacks. Copy chunks if needed;
 * data is valid only during the callback. Chunks may split UTF-8 sequences.
 * Writers must not tick, abort, mutate or destroy the inspected objects. */
typedef bool (*breeze_visualize_write_fn)(void* context, const char* data, size_t size);

/* No library allocation or behavior callbacks. Output may be partial on
 * error, including BREEZE_ERROR_WRITE_FAILED. Names are escaped. */
breeze_error_t breeze_tree_visualize(
    const breeze_tree_t* tree,
    breeze_visualize_format_t format,
    breeze_visualize_write_fn write,
    void* context
);

/* A snapshot of retained state, not historical evaluation results or live
 * clock readings. Returns BUSY before writing if the instance is busy. */
breeze_error_t breeze_instance_visualize(
    const breeze_instance_t* instance,
    breeze_visualize_format_t format,
    breeze_visualize_write_fn write,
    void* context
);

#ifdef __cplusplus
}
#endif
#endif /* BREEZE_VISUALIZE_H */
