// SPDX-License-Identifier: MIT
/* Compile the unchanged compact tick and external-slot implementation once. */
#include "bt11p3a_storage.c"
#include "bt11p3b_storage.h"

typedef struct {
    bt11p2d_instance_t instance;
    guard_t context;
} combined_slot_t;

_Static_assert(offsetof(combined_slot_t, instance)==0, "instance must start slot");

size_t bt11p3b_slot_size(void)
{
    return sizeof(combined_slot_t);
}
size_t bt11p3b_slot_alignment(void)
{
    return _Alignof(combined_slot_t);
}
size_t bt11p3b_context_offset(void)
{
    return offsetof(combined_slot_t, context);
}
bt11p2d_instance_t* bt11p3b_init(const breeze_tree_t* tree, void* storage, size_t size)
{
    if (!tree || !storage || size < sizeof(combined_slot_t) ||
        (uintptr_t)storage % _Alignof(combined_slot_t)) return NULL;
    combined_slot_t* slot = storage;
    slot->context = (guard_t){0};
    return bt11p3a_init(tree, &slot->context, &slot->instance, sizeof(slot->instance));
}
