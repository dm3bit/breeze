// SPDX-License-Identifier: MIT
#ifndef BT11P3E2B_STORAGE_H
#define BT11P3E2B_STORAGE_H
#include "bt11p2d.h"
size_t bt11p3a_alignment(void);
size_t bt11p3e2b_cold_size(void);
size_t bt11p3e2b_cold_alignment(void);
/* Both storage regions must be stable, disjoint and caller-owned. */
bt11p2d_instance_t* bt11p3e2b_init(const breeze_tree_t* tree, void* context,
    void* storage, size_t size, void* cold, size_t cold_size);
breeze_error_t bt11p3a_fini(bt11p2d_instance_t* instance);
#endif
