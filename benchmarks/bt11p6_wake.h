// SPDX-License-Identifier: MIT
#ifndef BT11P6_WAKE_H
#define BT11P6_WAKE_H
#include "bt11p5_4_dynamic.h"
/* Fixed population, serialized calls between collections. Sleep suppresses periodic
 * evaluation, not explicit requests. Resume enables periodic evaluation but does
 * not itself request a tick. Requests are consumed by the next successful collect.
 * No missed evaluations are replayed on resume; current slot applies to interval
 * since last global collection, exactly as BT11P.5.4. */
typedef struct {
    bt54_dynamic_t periodic;
    uint64_t* awake;
    uint64_t* requested;
} bt6_wake_t;
bool bt6_init(bt6_wake_t* s, const bt51_slot_t* slots, size_t count);
void bt6_destroy(bt6_wake_t* s);
bool bt6_set_awake(bt6_wake_t* s, size_t agent, bool awake);
bool bt6_request(bt6_wake_t* s, size_t agent);
bool bt6_set(bt6_wake_t* s, size_t agent, bt51_slot_t slot);
bool bt6_collect(bt6_wake_t* s, uint64_t frame, size_t* due, size_t capacity, size_t* written);
#endif
