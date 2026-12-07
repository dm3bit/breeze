// SPDX-License-Identifier: MIT
#ifndef BT11P2D_H
#define BT11P2D_H
#include <breeze.h>
#include <breeze_trace.h>
/* Experimental fixed guard. This is NOT a Breeze instance. Validate the
 * immutable tree once with bt11p2c_compatible before creating this population.
 * Tree and context must remain alive; use only these lifecycle APIs. */
typedef struct bt11p2d_instance bt11p2d_instance_t;
typedef void (*bt11p2d_trace_fn)(const bt11p2d_instance_t*, const breeze_trace_event_t*, void*);
size_t bt11p2d_state_size(void);
size_t bt11p2d_instance_size(void);
bt11p2d_instance_t* bt11p2d_create(const breeze_tree_t* validated_tree, void* context);
breeze_error_t bt11p2d_tick(bt11p2d_instance_t* instance, breeze_status_t* status);
breeze_error_t bt11p2d_abort(bt11p2d_instance_t* instance);
void bt11p2d_destroy(bt11p2d_instance_t* instance);
breeze_error_t bt11p2d_set_trace(bt11p2d_instance_t* instance, bt11p2d_trace_fn sink, void* context);
/* Quiescent differential-check helper; reference uses the same validated tree. */
bool bt11p2d_matches(const bt11p2d_instance_t* instance, const breeze_instance_t* reference);
#endif
