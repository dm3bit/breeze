// SPDX-License-Identifier: MIT
#include "breeze.h"
#include <stdint.h>

static breeze_error_t tick_batch(
    const breeze_batch_storage_t* storage,
    size_t first,
    const size_t* indices,
    size_t count,
    breeze_batch_result_t* results
)
{
    if (!storage || (count && (!storage->base || !results)) ||
        !storage->stride || storage->slot_count > SIZE_MAX / storage->stride ||
        count > SIZE_MAX / sizeof(*results)) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    if (!indices && (first > storage->slot_count || count > storage->slot_count - first)) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    /* Validate selection before invoking any callbacks. */
    if (indices) {
        if (count > SIZE_MAX / sizeof(*indices)) {
            return BREEZE_ERROR_INVALID_ARGUMENT;
        }
        for (size_t j = 0; j < count; ++j) {
            if (indices[j] >= storage->slot_count) {
                return BREEZE_ERROR_INVALID_ARGUMENT;
            }
        }
    }
    unsigned char* base = storage->base;
    for (size_t j = 0; j < count; ++j) {
        const size_t slot = indices ? indices[j] : first + j;
        breeze_status_t status = BREEZE_FAILURE;
        const breeze_error_t error = breeze_tick((void*)(base + slot * storage->stride), &status);
        results[j] = (breeze_batch_result_t){.error = error, .status = status};
    }
    return BREEZE_ERROR_NONE;
}

breeze_error_t breeze_tick_range(
    const breeze_batch_storage_t* storage, size_t first, size_t count,
    breeze_batch_result_t* results
)
{
    return tick_batch(storage, first, NULL, count, results);
}

breeze_error_t breeze_tick_indexed(
    const breeze_batch_storage_t* storage, const size_t* indices, size_t count,
    breeze_batch_result_t* results
)
{
    if (count && !indices) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    return tick_batch(storage, 0, indices, count, results);
}
