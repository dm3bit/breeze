// SPDX-License-Identifier: MIT
#ifndef BREEZE_STD_H
#define BREEZE_STD_H

#include "breeze.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Providers receive the instance context and borrowed provider parameters.
 * Time is finite, nonnegative, nondecreasing simulation seconds. */
typedef double (*breeze_std_clock_fn)(void* context, const void* parameters);
typedef uint32_t (*breeze_std_random_fn)(void* context, const void* parameters);

typedef struct {
    breeze_condition_fn predicate;
    const void* parameters;
} breeze_std_predicate_t;

typedef struct {
    double probability;
    breeze_std_random_fn random;
    const void* parameters;
} breeze_std_random_chance_t;

typedef struct {
    double duration;
    breeze_std_clock_fn clock;
    const void* parameters;
} breeze_std_wait_time_t;

typedef struct {
    double minimum;
    double maximum;
    breeze_std_clock_fn clock;
    const void* clock_parameters;
    breeze_std_random_fn random;
    const void* random_parameters;
} breeze_std_random_wait_time_t;

/* Configurations are copied at append; each finalized tree owns its copy.
 * Nested parameter objects are borrowed and must outlive all references.
 * Invalid configurations set the builder's sticky INVALID_ARGUMENT error.
 * No provider is invoked during construction, cancellation or destruction. */
bool breeze_builder_wait_until(breeze_builder_t* builder, const breeze_std_predicate_t* config);
bool breeze_builder_wait_while(breeze_builder_t* builder, const breeze_std_predicate_t* config);
/* A fresh draw per evaluation, except probabilities 0 and 1 (no draw). */
bool breeze_builder_random_chance(breeze_builder_t* builder, const breeze_std_random_chance_t* config);
/* A fresh interval starts on the first tick of each activation. Zero duration
 * succeeds on that tick. Time advances even between instance ticks. An invalid
 * or backwards clock sample fails the action (ordinary BREEZE_FAILURE). */
bool breeze_builder_wait_time(breeze_builder_t* builder, const breeze_std_wait_time_t* config);
/* One draw per activation, except equal bounds (no draw). The duration is
 * sampled using u = random / 2^32, interpolated between the bounds. */
bool breeze_builder_random_wait_time(breeze_builder_t* builder, const breeze_std_random_wait_time_t* config);

#ifdef __cplusplus
}
#endif

#endif /* BREEZE_STD_H */
