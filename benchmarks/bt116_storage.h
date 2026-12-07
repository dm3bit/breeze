// SPDX-License-Identifier: MIT
#ifndef BT116_STORAGE_H
#define BT116_STORAGE_H
#include "bt106_helpers.h"
#include <string.h>
static unsigned char* backing;
static size_t stride;
static const char* storage_mode;
#ifdef BT116_ALLOCATOR
static breeze_allocator_t adapter;
#endif
/* Select once outside timed loops. All modes, including BT10, use the same
 * function-pointer dispatch, avoiding a per-instance mode-string comparison. */
typedef breeze_instance_t* (*instance_factory_t)(const breeze_tree_t*, void*, size_t);
static breeze_instance_t* default_instance(const breeze_tree_t* tree, void* context, size_t index)
{
    (void)index;
    return breeze_instance_create(tree, context);
}
#ifdef BT116_ALLOCATOR
static breeze_instance_t* custom_instance(const breeze_tree_t* tree, void* context, size_t index)
{
    (void)index;
    return breeze_instance_create_with_allocator(tree, context, &adapter);
}
static breeze_instance_t* external_instance(const breeze_tree_t* tree, void* context, size_t index)
{
    return breeze_instance_init(tree, context, backing + index * stride, stride);
}
#endif
static instance_factory_t make_instance = default_instance;
static inline void prepare_storage(const breeze_tree_t* tree, size_t count)
{
    storage_mode = getenv("BREEZE_BENCH_STORAGE");
    if (!storage_mode) storage_mode = "default";
#ifdef BT116_ALLOCATOR
    adapter = breeze_allocator_default();
    if (!strcmp(storage_mode, "external")) {
        size_t size = breeze_instance_get_storage_size(tree);
        size_t align = breeze_instance_get_storage_alignment(tree);
        require(size && align && size <= SIZE_MAX - (align - 1));
        stride = size + (align - size % align) % align;
        require(count <= SIZE_MAX / stride);
        backing = malloc(count * stride);
        require(backing != NULL);
        make_instance = external_instance;
        return;
    }
    if (!strcmp(storage_mode, "custom")) {
        make_instance = custom_instance;
        return;
    }
#else
    (void)tree; (void)count;
#endif
    require(!strcmp(storage_mode, "default"));
    make_instance = default_instance;
}
#endif
