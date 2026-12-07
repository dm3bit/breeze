// SPDX-License-Identifier: MIT
#ifndef BT11P3A_STORAGE_H
#define BT11P3A_STORAGE_H
#include "bt11p2d.h"
/* Experimental caller-owned compact slots. Stable malloc-backed storage;
 * validate the tree once before initialization. Never destroy these slots
 * using bt11p2d_destroy (which frees an individual heap allocation). */
size_t bt11p3a_alignment(void);
bt11p2d_instance_t* bt11p3a_init(const breeze_tree_t* tree, void* context,
    void* storage, size_t size);
breeze_error_t bt11p3a_fini(bt11p2d_instance_t* instance);
#endif
