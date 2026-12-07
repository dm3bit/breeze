// SPDX-License-Identifier: MIT
#ifndef BT11P3B_STORAGE_H
#define BT11P3B_STORAGE_H
#include "bt11p3a_storage.h"
/* Combined slots are stable, malloc-backed and must not be moved while live.
 * The tree must have passed bt11p2c_compatible before initialization. */
size_t bt11p3b_slot_size(void);
size_t bt11p3b_slot_alignment(void);
size_t bt11p3b_context_offset(void);
bt11p2d_instance_t* bt11p3b_init(const breeze_tree_t* tree, void* storage, size_t size);
#endif
