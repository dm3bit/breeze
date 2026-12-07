// SPDX-License-Identifier: MIT
#include <breeze_inspect.h>
#include <breeze_visualize.h>
#include <breeze_trace.h>
#include <stdlib.h>
#include <stdio.h>
#include "ubench.h"

#define BATCH 4096u
#define WIDTH 128u
#define FORMATS 32u
static breeze_tree_t *plain, *named;
static breeze_instance_t* instance;
static volatile size_t result_sink;
static size_t written;
static bool yes(void* context, const void* parameters)
{
    (void)context; (void)parameters; return true;
}
static breeze_tree_t* make_tree(bool names)
{
    breeze_builder_t* b = breeze_builder_create();
    if (!b) abort();
    if (!breeze_builder_sequence(b, BREEZE_COMPOSITE_MEMORY)) abort();
    for (size_t i = 0; i < WIDTH; ++i) {
        if (!breeze_builder_condition(b, yes, NULL)) abort();
        if (names && (!breeze_builder_set_node_name(b, "Visible target") ||
                      !breeze_builder_set_node_id(b, i + 1))) abort();
    }
    if (!breeze_builder_end(b)) abort();
    breeze_tree_t* t = breeze_builder_build(b);
    breeze_builder_destroy(b);
    if (!t) abort();
    return t;
}
static void inspect(const breeze_tree_t* t)
{
    for (size_t i = 0; i < BATCH; ++i) {
        breeze_node_info_t info;
        if (breeze_tree_inspect_node(t, 1 + i % WIDTH, &info)) abort();
        result_sink = info.subtree_end + info.id;
    }
}
UBENCH(observe, plain_lookup) { inspect(plain); }
UBENCH(observe, named_lookup) { inspect(named); }
UBENCH(observe, instance_lookup) {
    for (size_t i = 0; i < BATCH; ++i) {
        breeze_node_state_info_t info;
        if (breeze_instance_inspect_node(instance, i % (WIDTH + 1), &info)) abort();
        result_sink = (size_t)info.kind;
    }
}
static bool writer(void* context, const char* data, size_t size)
{
    (void)context;
    written += size;
    if (size) result_sink = (unsigned char)data[0];
    return true;
}
static void format(breeze_visualize_format_t kind)
{
    for (size_t i = 0; i < FORMATS; ++i) {
        written = 0;
        if (breeze_instance_visualize(instance, kind, writer, NULL) || !written) abort();
    }
}
UBENCH(observe, text) { format(BREEZE_VISUALIZE_TEXT); }
UBENCH(observe, dot) { format(BREEZE_VISUALIZE_DOT); }
UBENCH(observe, construct_plain) {
    for (size_t i = 0; i < FORMATS; ++i) breeze_tree_destroy(make_tree(false));
}
UBENCH(observe, construct_named) {
    for (size_t i = 0; i < FORMATS; ++i) breeze_tree_destroy(make_tree(true));
}
UBENCH_STATE();
int main(int argc, const char* const argv[])
{
    plain = make_tree(false); named = make_tree(true);
    instance = breeze_instance_create(named, NULL);
    if (!instance) abort();
    breeze_status_t status;
    if (breeze_tick(instance, &status) || status != BREEZE_SUCCESS) abort();
    int rc = ubench_main(argc, argv);
    breeze_instance_destroy(instance); breeze_tree_destroy(named); breeze_tree_destroy(plain);
    return rc;
}
