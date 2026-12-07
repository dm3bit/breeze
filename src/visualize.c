// SPDX-License-Identifier: MIT
#include "breeze_visualize.h"
#include "tree.h"

#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    const breeze_tree_t* tree;
    const breeze_instance_t* instance;
    breeze_visualize_format_t format;
    breeze_visualize_write_fn write;
    void* context;
    breeze_error_t error;
} visualizer_t;

static void emit(visualizer_t* v, const char* text, size_t size)
{
    if (v->error == BREEZE_ERROR_NONE && size != 0 && !v->write(v->context, text, size)) {
        v->error = BREEZE_ERROR_WRITE_FAILED;
    }
}

static void literal(visualizer_t* v, const char* text)
{
    emit(v, text, strlen(text));
}

static void format(visualizer_t* v, const char* fmt, ...)
{
    if (v->error != BREEZE_ERROR_NONE) {
        return;
    }
    char buffer[256];
    va_list args;
    va_start(args, fmt);
    const int n = vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    if (n < 0 || (size_t)n >= sizeof(buffer)) {
        v->error = BREEZE_ERROR_OVERFLOW;
        return;
    }
    emit(v, buffer, (size_t)n);
}

/* Quote names as text or as content within a DOT quoted label. Control
 * characters are rendered literally as escape notation, not raw bytes. */
static void name(visualizer_t* v, const char* text)
{
    for (; *text && v->error == BREEZE_ERROR_NONE; ++text) {
        const unsigned char c = (unsigned char)*text;
        if (c == '"' || c == '\\') {
            literal(v, "\\");
            emit(v, text, 1);
        } else if (c < 32u || c == 127u) {
            literal(v, v->format == BREEZE_VISUALIZE_DOT ? "\\\\" : "\\");
            format(v, "x%02X", (unsigned)c);
        } else {
            emit(v, text, 1);
        }
    }
}

static const char* kind_name(const breeze_node_info_t* info)
{
    switch (info->kind) {
        case BREEZE_INSPECT_ACTION: return "Action";
        case BREEZE_INSPECT_CONDITION: return "Condition";
        case BREEZE_INSPECT_SEQUENCE:
            return info->config.composite_policy == BREEZE_COMPOSITE_MEMORY
                ? "MemorySequence" : "ReactiveSequence";
        case BREEZE_INSPECT_SELECTOR:
            return info->config.composite_policy == BREEZE_COMPOSITE_MEMORY
                ? "MemorySelector" : "ReactiveSelector";
        case BREEZE_INSPECT_RANDOM_SELECTOR: return "RandomSelector";
        case BREEZE_INSPECT_WEIGHTED_SELECTOR: return "WeightedRandomSelector";
        case BREEZE_INSPECT_UTILITY_SELECTOR:
            return info->config.composite_policy == BREEZE_COMPOSITE_MEMORY
                ? "MemoryUtilitySelector" : "ReactiveUtilitySelector";
        case BREEZE_INSPECT_PARALLEL:
            return info->config.parallel_policy == BREEZE_PARALLEL_ALL
                ? "Parallel ALL" : "Parallel ANY";
        case BREEZE_INSPECT_INVERTER: return "Inverter";
        case BREEZE_INSPECT_SUCCEEDER: return "Succeeder";
        case BREEZE_INSPECT_FAILER: return "Failer";
        case BREEZE_INSPECT_REPEAT: return "Repeat";
        case BREEZE_INSPECT_RETRY: return "Retry";
        case BREEZE_INSPECT_TIMEOUT: return "Timeout";
        case BREEZE_INSPECT_TIMEOUT_TIME: return "TimeoutTime";
        case BREEZE_INSPECT_COOLDOWN: return "Cooldown";
        case BREEZE_INSPECT_COOLDOWN_TIME: return "CooldownTime";
        case BREEZE_INSPECT_REPEAT_FOREVER: return "RepeatForever";
        case BREEZE_INSPECT_REPEAT_UNTIL_FAILURE: return "RepeatUntilFailure";
        case BREEZE_INSPECT_RETRY_UNTIL_SUCCESS: return "RetryUntilSuccess";
    }
    return "Unknown";
}

static void configuration(visualizer_t* v, const breeze_node_info_t* info)
{
    switch (info->kind) {
        case BREEZE_INSPECT_ACTION:
            if (info->config.action.state_size != 0) {
                format(v, "(state=%zu, align=%zu)",
                    info->config.action.state_size, info->config.action.state_alignment);
            }
            break;
        case BREEZE_INSPECT_REPEAT:
        case BREEZE_INSPECT_RETRY:
        case BREEZE_INSPECT_TIMEOUT:
        case BREEZE_INSPECT_COOLDOWN:
            format(v, "(%zu)", info->config.count);
            break;
        case BREEZE_INSPECT_TIMEOUT_TIME:
        case BREEZE_INSPECT_COOLDOWN_TIME:
            format(v, "(%.17g s)", info->config.duration);
            break;
        default:
            break;
    }
}

static void state_label(visualizer_t* v, const breeze_node_state_info_t* s)
{
    switch (s->kind) {
        case BREEZE_INSPECT_STATE_NONE: break;
        case BREEZE_INSPECT_STATE_ACTION:
            literal(v, s->state.action_active ? "active" : "inactive");
            break;
        case BREEZE_INSPECT_STATE_COMPOSITE:
            if (s->state.running_child == SIZE_MAX) {
                literal(v, "no running child");
            } else {
                format(v, "running child=%zu", s->state.running_child);
            }
            break;
        case BREEZE_INSPECT_STATE_PARALLEL:
            format(v, "children=%zu", s->state.parallel_child_count);
            break;
        case BREEZE_INSPECT_STATE_REPETITION:
            format(v, "completed=%zu", s->state.completed);
            break;
        case BREEZE_INSPECT_STATE_TIMEOUT:
            format(v, "evaluated=%zu", s->state.evaluated);
            break;
        case BREEZE_INSPECT_STATE_TIMEOUT_TIME:
            if (s->state.timeout_time.active) {
                format(v, "active; observed elapsed=%.17g s",
                    s->state.timeout_time.previous - s->state.timeout_time.started);
            } else {
                literal(v, "inactive");
            }
            break;
        case BREEZE_INSPECT_STATE_COOLDOWN:
            format(v, "blocked visits remaining=%zu", s->state.remaining);
            break;
        case BREEZE_INSPECT_STATE_COOLDOWN_TIME:
            if (s->state.cooldown_time.cooling) {
                format(v, "cooldown retained; observed elapsed=%.17g s",
                    s->state.cooldown_time.previous - s->state.cooldown_time.started);
            } else {
                literal(v, s->state.cooldown_time.running ? "child running" : "no retained cooldown");
            }
            break;
    }
}

static const char* cached_label(breeze_inspect_child_state_t state)
{
    switch (state) {
        case BREEZE_INSPECT_CHILD_PENDING: return "cached PENDING";
        case BREEZE_INSPECT_CHILD_RUNNING: return "cached RUNNING";
        case BREEZE_INSPECT_CHILD_SUCCESS: return "cached SUCCESS";
        case BREEZE_INSPECT_CHILD_FAILURE: return "cached FAILURE";
    }
    return "unknown cache";
}

/* Return exclusive subtree end, so a complete walk inspects each node once. */
static size_t visit(visualizer_t* v, size_t index, size_t depth, const char* incoming, double weight)
{
    breeze_node_info_t info;
    breeze_node_state_info_t state = {0};
    v->error = breeze_tree_inspect_node(v->tree, index, &info);
    if (v->error == BREEZE_ERROR_NONE && v->instance) {
        v->error = breeze_instance_inspect_node(v->instance, index, &state);
    }
    if (v->error != BREEZE_ERROR_NONE) {
        return index;
    }
    const bool dot = v->format == BREEZE_VISUALIZE_DOT;
    if (dot) {
        format(v, "  n%zu [label=\"", index);
    } else {
        for (size_t i = 0; i < depth; ++i) {
            literal(v, "  ");
        }
    }
    format(v, "[%zu] %s", index, kind_name(&info));
    configuration(v, &info);
    if (weight >= 0.0) {
        format(v, " [weight=%.17g]", weight);
    }
    if (info.name) {
        literal(v, dot ? "\\n\\\"" : " \"");
        name(v, info.name);
        literal(v, dot ? "\\\"" : "\"");
    }
    if (info.id) {
        format(v, " id=%" PRIu64, info.id);
    }
    if (v->instance && state.kind != BREEZE_INSPECT_STATE_NONE) {
        literal(v, dot ? "\\n" : " | ");
        state_label(v, &state);
    }
    if (dot) {
        literal(v, "\"");
        if (v->instance && state.kind == BREEZE_INSPECT_STATE_ACTION && state.state.action_active) {
            literal(v, ", style=filled, fillcolor=\"palegreen\"");
        }
        literal(v, "];\n");
    } else {
        if (incoming) {
            format(v, " [%s]", incoming);
        }
        literal(v, "\n");
    }
    size_t ordinal = 0;
    for (size_t child = index + 1; child < info.subtree_end && v->error == BREEZE_ERROR_NONE; ++ordinal) {
        const char* edge = NULL;
        if (v->instance && state.kind == BREEZE_INSPECT_STATE_COMPOSITE && state.state.running_child == child) {
            edge = "current child";
        } else if (v->instance && state.kind == BREEZE_INSPECT_STATE_PARALLEL) {
            breeze_inspect_child_state_t cached;
            v->error = breeze_instance_inspect_parallel_child(v->instance, index, ordinal, &cached);
            if (v->error != BREEZE_ERROR_NONE) {
                break;
            }
            edge = cached_label(cached);
        }
        if (dot) {
            format(v, "  n%zu -> n%zu", index, child);
            if (edge) {
                format(v, " [label=\"%s\"]", edge);
            }
            literal(v, ";\n");
        }
        if (v->error == BREEZE_ERROR_NONE) {
            const double child_weight = info.kind == BREEZE_INSPECT_WEIGHTED_SELECTOR
                ? (v->tree->weights ? v->tree->weights[child] : 1.0) : -1.0;
            child = visit(v, child, depth + 1, edge, child_weight);
        }
    }
    return info.subtree_end;
}

static breeze_error_t visualize(
    const breeze_tree_t* tree,
    const breeze_instance_t* instance,
    breeze_visualize_format_t output_format,
    breeze_visualize_write_fn write,
    void* context
)
{
    if (!tree || !write || (output_format != BREEZE_VISUALIZE_TEXT && output_format != BREEZE_VISUALIZE_DOT)) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    if (instance) {
        breeze_node_state_info_t root;
        const breeze_error_t error = breeze_instance_inspect_node(instance, 0, &root);
        if (error != BREEZE_ERROR_NONE) {
            return error;
        }
    }
    visualizer_t v = {tree, instance, output_format, write, context, BREEZE_ERROR_NONE};
    if (output_format == BREEZE_VISUALIZE_DOT) {
        literal(&v, "digraph Breeze {\n  graph [ordering=out];\n  node [shape=box];\n");
    }
    if (v.error == BREEZE_ERROR_NONE) {
        (void)visit(&v, 0, 0, NULL, -1.0);
    }
    if (output_format == BREEZE_VISUALIZE_DOT) {
        literal(&v, "}\n");
    }
    return v.error;
}

breeze_error_t breeze_tree_visualize(
    const breeze_tree_t* tree,
    breeze_visualize_format_t output_format,
    breeze_visualize_write_fn write,
    void* context
)
{
    return visualize(tree, NULL, output_format, write, context);
}

breeze_error_t breeze_instance_visualize(
    const breeze_instance_t* instance,
    breeze_visualize_format_t output_format,
    breeze_visualize_write_fn write,
    void* context
)
{
    if (!instance) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    return visualize(breeze_instance_get_tree(instance), instance, output_format, write, context);
}
