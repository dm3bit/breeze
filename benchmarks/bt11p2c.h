// SPDX-License-Identifier: MIT
#ifndef BT11P2C_H
#define BT11P2C_H
#include <breeze.h>
/* Experimental guard only. Validate once before ticking. */
breeze_tree_t* bt11p2b_create_tree(void);
bool bt11p2b_compatible(const breeze_tree_t* tree);
breeze_error_t bt11p2b_tick_a(breeze_instance_t* instance,breeze_status_t* status);
breeze_error_t bt11p2b_tick_b(breeze_instance_t* instance,breeze_status_t* status);
bool bt11p2c_compatible(const breeze_tree_t* tree);
breeze_error_t bt11p2c_tick(breeze_instance_t* instance,breeze_status_t* status);
#endif
