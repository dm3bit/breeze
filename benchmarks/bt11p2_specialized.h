// SPDX-License-Identifier: MIT
#ifndef BT11P2_SPECIALIZED_H
#define BT11P2_SPECIALIZED_H
#include <breeze.h>
/* Check once before using the experimental fixed-topology executor. */
bool bt11p2_compatible(const breeze_tree_t* tree);
breeze_error_t bt11p2_tick(breeze_instance_t* instance, breeze_status_t* status);
#endif
