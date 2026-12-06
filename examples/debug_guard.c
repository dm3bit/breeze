// SPDX-License-Identifier: MIT
#include "advanced_guard_model.h"
#include <breeze_trace.h>
#include <breeze_visualize.h>
#include <errno.h>
#include <string.h>

#define NODE_COUNT 32u
#define TRACE_CAPACITY 128u

typedef struct {
    bool evaluated;
    size_t evaluated_at;
    breeze_status_t status;
    breeze_error_t error;
    bool interrupted;
    size_t interrupted_at;
    bool exited;
    breeze_exit_reason_t reason;
    size_t exited_at;
} node_history_t;

typedef struct {
    size_t operation;
    breeze_trace_event_t event;
} trace_record_t;

typedef struct {
    guard_t guard;
    breeze_instance_t* instance;
    node_history_t nodes[NODE_COUNT];
    trace_record_t events[TRACE_CAPACITY];
    size_t head, count, dropped, operation;
    size_t enters, results;
    bool trace_error, has_tick;
    breeze_status_t root_status;
} debug_guard_t;

typedef struct {
    double time;
    bool critical, visible, blocked, animation_done, remember;
} frame_t;

/* The same deterministic inputs as advanced_guard; abort is user-controlled. */
static const frame_t frames[] = {
    {0, false, false, true, false, false},
    {1, false, false, true, false, false},
    {2, false, false, true, false, false},
    {3, false, false, true, false, false},
    {4, false, false, true, false, false},
    {5, false, false, false, false, false},
    {6, false, false, false, false, false},
    {7, false, false, false, false, false},
    {8, false, true, false, false, false},
    {9, false, true, false, true, false},
    {10, false, true, false, false, false},
    {11, true, true, false, false, false},
    {12, true, false, false, false, true},
    {13, false, false, false, false, false},
    {13.5, false, true, false, false, false},
    {14, false, true, false, false, false},
    {15, false, false, false, false, false},
    {16, false, true, false, false, false},
    {17, false, true, false, true, false},
    {17.5, false, true, false, false, false},
};
#define FRAME_COUNT (sizeof(frames) / sizeof(frames[0]))

typedef struct {
    breeze_tree_t* tree;
    debug_guard_t agents[2];
    size_t next, selected;
} debugger_t;

static const char* status_name(breeze_status_t status)
{
    switch (status) {
    case BREEZE_SUCCESS: return "SUCCESS";
    case BREEZE_FAILURE: return "FAILURE";
    case BREEZE_RUNNING: return "RUNNING";
    default: return "INVALID";
    }
}

static const char* reason_name(breeze_exit_reason_t reason)
{
    switch (reason) {
    case BREEZE_EXIT_SUCCESS: return "SUCCESS";
    case BREEZE_EXIT_FAILURE: return "FAILURE";
    case BREEZE_EXIT_ABORTED: return "ABORTED";
    default: return "INVALID";
    }
}

static const char* event_name(breeze_trace_kind_t kind)
{
    switch (kind) {
    case BREEZE_TRACE_TICK_BEGIN: return "TICK_BEGIN";
    case BREEZE_TRACE_TICK_END: return "TICK_END";
    case BREEZE_TRACE_NODE_ENTER: return "NODE_ENTER";
    case BREEZE_TRACE_NODE_RESULT: return "NODE_RESULT";
    case BREEZE_TRACE_ACTION_ENTER: return "ACTION_ENTER";
    case BREEZE_TRACE_ACTION_EXIT: return "ACTION_EXIT";
    case BREEZE_TRACE_SUBTREE_ABORT: return "SUBTREE_ABORT";
    case BREEZE_TRACE_INSTANCE_RESET: return "INSTANCE_RESET";
    default: return "UNKNOWN";
    }
}

static void on_event(const breeze_instance_t* instance, const breeze_trace_event_t* event,
                     void* context)
{
    debug_guard_t* g = context;
    if (g->instance != instance) {
        g->trace_error = true;
        return;
    }
    g->events[g->head] = (trace_record_t){.operation = g->operation, .event = *event};
    g->head = (g->head + 1u) % TRACE_CAPACITY;
    if (g->count < TRACE_CAPACITY) ++g->count;
    else ++g->dropped;

    if (event->kind == BREEZE_TRACE_INSTANCE_RESET) {
        for (size_t i = 0; i < NODE_COUNT; ++i) {
            g->nodes[i].interrupted = true;
            g->nodes[i].interrupted_at = g->operation;
        }
        return;
    }
    if (event->index == BREEZE_TRACE_NO_NODE) return;
    if (event->index >= NODE_COUNT) {
        g->trace_error = true;
        return;
    }
    node_history_t* history = &g->nodes[event->index];
    switch (event->kind) {
    case BREEZE_TRACE_NODE_ENTER:
        ++g->enters;
        break;
    case BREEZE_TRACE_NODE_RESULT:
        ++g->results;
        history->evaluated = true;
        history->evaluated_at = g->operation;
        history->status = event->status;
        history->error = event->error;
        break;
    case BREEZE_TRACE_ACTION_EXIT:
        history->exited = true;
        history->reason = event->reason;
        history->exited_at = g->operation;
        break;
    case BREEZE_TRACE_SUBTREE_ABORT: {
        breeze_node_info_t info;
        if (breeze_tree_inspect_node(breeze_instance_get_tree(instance), event->index, &info)
                != BREEZE_ERROR_NONE || info.subtree_end > NODE_COUNT) {
            g->trace_error = true;
            return;
        }
        /* Affected range is not synonymous with active or aborted action. */
        for (size_t i = event->index; i < info.subtree_end; ++i) {
            g->nodes[i].interrupted = true;
            g->nodes[i].interrupted_at = g->operation;
        }
        break;
    }
    default: break;
    }
}

static bool initialize(debugger_t* d)
{
    d->tree = create_tree(true);
    if (!d->tree || breeze_tree_get_node_count(d->tree) != NODE_COUNT) return false;
    d->agents[0].guard = (guard_t){.name = "alpha", .chance_sample = 0,
                                 .wait_sample = UINT32_C(0x80000000)};
    d->agents[1].guard = (guard_t){.name = "beta", .chance_sample = UINT32_MAX,
                                 .wait_sample = UINT32_C(0xc0000000)};
    for (size_t i = 0; i < 2; ++i) {
        debug_guard_t* g = &d->agents[i];
        g->instance = breeze_instance_create(d->tree, &g->guard);
        if (!g->instance) return false;
        if (breeze_trace_supported() && breeze_instance_set_trace(g->instance, on_event, g)
                != BREEZE_ERROR_NONE) return false;
    }
    return true;
}

static bool advance(debugger_t* d)
{
    if (d->next == FRAME_COUNT) return false;
    const frame_t* f = &frames[d->next];
    for (size_t i = 0; i < 2; ++i) {
        debug_guard_t* g = &d->agents[i];
        g->guard.time = f->time;
        g->guard.critical = f->critical;
        g->guard.visible = f->visible;
        g->guard.blocked = f->blocked;
        g->guard.animation_done = f->animation_done;
        if (f->remember) g->guard.remembered = true;
        ++g->operation;
        if (breeze_tick(g->instance, &g->root_status) != BREEZE_ERROR_NONE ||
                g->trace_error || g->guard.lifecycle_error || g->enters != g->results) return false;
        g->has_tick = true;
    }
    ++d->next;
    printf("Frame %zu/%zu at %.1f s: alpha=%s beta=%s\n", d->next, FRAME_COUNT,
           f->time, status_name(d->agents[0].root_status), status_name(d->agents[1].root_status));
    return true;
}

static bool reset_guard(debug_guard_t* g)
{
    ++g->operation;
    g->has_tick = false;
    return breeze_instance_abort(g->instance) == BREEZE_ERROR_NONE && !g->trace_error;
}

static bool write_file(void* context, const char* data, size_t size)
{
    return fwrite(data, 1, size, context) == size;
}

static bool print_node(const debugger_t* d, const debug_guard_t* g, size_t index, unsigned depth)
{
    breeze_node_info_t info;
    breeze_node_state_info_t state;
    if (breeze_tree_inspect_node(d->tree, index, &info) != BREEZE_ERROR_NONE ||
        breeze_instance_inspect_node(g->instance, index, &state) != BREEZE_ERROR_NONE) return false;
    const node_history_t* h = &g->nodes[index];
    printf("%*s[%zu] %s", (int)(depth * 2u), "", index, info.name ? info.name : "<unnamed>");
    if (breeze_trace_supported()) {
        if (h->evaluated) printf(" | last=%s (%s)", h->error == BREEZE_ERROR_NONE ?
            status_name(h->status) : breeze_error_string(h->error),
            h->evaluated_at == g->operation ? "this operation" : "earlier");
        else printf(" | never evaluated");
        if (h->interrupted && h->interrupted_at == g->operation) printf(" | reset range");
        if (h->exited) printf(" | last exit=%s (%s)", reason_name(h->reason),
            h->exited_at == g->operation ? "this operation" : "earlier");
    }
    switch (state.kind) {
    case BREEZE_INSPECT_STATE_ACTION:
        printf(" | %s", state.state.action_active ? "active" : "inactive"); break;
    case BREEZE_INSPECT_STATE_COMPOSITE:
        if (state.state.running_child != SIZE_MAX) printf(" | child=%zu", state.state.running_child);
        break;
    case BREEZE_INSPECT_STATE_COOLDOWN_TIME:
        if (state.state.cooldown_time.cooling) {
            const double elapsed = g->guard.time - state.state.cooldown_time.started;
            const double remaining = info.config.duration - elapsed;
            printf(" | cooldown retained; estimated remaining=%.2f s", remaining > 0 ? remaining : 0);
        }
        break;
    case BREEZE_INSPECT_STATE_TIMEOUT_TIME:
        if (state.state.timeout_time.active) printf(" | observed elapsed=%.2f s",
            state.state.timeout_time.previous - state.state.timeout_time.started);
        break;
    default: break;
    }
    puts("");
    for (size_t child = index + 1u; child < info.subtree_end;) {
        breeze_node_info_t child_info;
        if (!print_node(d, g, child, depth + 1u) ||
            breeze_tree_inspect_node(d->tree, child, &child_info) != BREEZE_ERROR_NONE) return false;
        child = child_info.subtree_end;
    }
    return true;
}

static bool print_tree(const debugger_t* d)
{
    const debug_guard_t* g = &d->agents[d->selected];
    printf("Guard %s at %.1f s | operation %zu | root=%s\n", g->guard.name, g->guard.time,
           g->operation, g->has_tick ? status_name(g->root_status) : "not ticked since reset");
    return print_node(d, g, 0, 0);
}

static void print_trace(const debugger_t* d)
{
    const debug_guard_t* g = &d->agents[d->selected];
    if (!breeze_trace_supported()) { puts("Tracing disabled in this build."); return; }
    printf("%s: %zu retained events, %zu overwritten\n", g->guard.name, g->count, g->dropped);
    const size_t first = (g->head + TRACE_CAPACITY - g->count) % TRACE_CAPACITY;
    for (size_t i = 0; i < g->count; ++i) {
        const trace_record_t* record = &g->events[(first + i) % TRACE_CAPACITY];
        const breeze_trace_event_t* event = &record->event;
        printf("op=%zu %-15s", record->operation, event_name(event->kind));
        if (event->index != BREEZE_TRACE_NO_NODE) {
            breeze_node_info_t info;
            if (breeze_tree_inspect_node(d->tree, event->index, &info) == BREEZE_ERROR_NONE)
                printf(" [%zu] %s", event->index, info.name ? info.name : "<unnamed>");
        }
        if (event->kind == BREEZE_TRACE_NODE_RESULT || event->kind == BREEZE_TRACE_TICK_END)
            printf(" %s", event->error == BREEZE_ERROR_NONE ? status_name(event->status) :
                   breeze_error_string(event->error));
        if (event->kind == BREEZE_TRACE_ACTION_EXIT) printf(" %s", reason_name(event->reason));
        puts("");
    }
}

static bool export_dot(const debugger_t* d, const char* path)
{
    FILE* file = fopen(path, "w");
    if (!file) { perror(path); return false; }
    const breeze_error_t error = breeze_instance_visualize(d->agents[d->selected].instance,
        BREEZE_VISUALIZE_DOT, write_file, file);
    const int closed = fclose(file);
    return error == BREEZE_ERROR_NONE && closed == 0;
}

static void help(void)
{
    puts("step | run N | select alpha|beta | tree | state | trace | abort | export PATH | help | quit");
    puts("Both agents advance together; select changes only the inspected/aborted/exported agent.");
}

static bool interactive(debugger_t* d)
{
    char line[1024];
    help();
    while (fputs("debug> ", stdout) >= 0 && fflush(stdout) == 0 && fgets(line, sizeof(line), stdin)) {
        if (!strchr(line, '\n') && !feof(stdin)) {
            int c; while ((c = getchar()) != '\n' && c != EOF) {}
            puts("Command too long."); continue;
        }
        line[strcspn(line, "\r\n")] = '\0';
        if (!strcmp(line, "quit")) return true;
        if (!strcmp(line, "help")) help();
        else if (!strcmp(line, "step") || !strncmp(line, "run ", 4)) {
            unsigned long n = 1;
            if (line[0] == 'r') {
                char* end;
                errno = 0;
                const char* number = line + 4;
                n = strtoul(number, &end, 10);
                if (*number < '0' || *number > '9' || *end || errno || n == 0 || n > FRAME_COUNT) {
                    puts("Use run N with 1 <= N <= 20."); continue;
                }
            }
            while (n-- && d->next < FRAME_COUNT) if (!advance(d)) return false;
            if (d->next == FRAME_COUNT) puts("End of scripted scenario. Restart to replay.");
        } else if (!strcmp(line, "select alpha")) d->selected = 0;
        else if (!strcmp(line, "select beta")) d->selected = 1;
        else if (!strcmp(line, "tree")) { if (!print_tree(d)) return false; }
        else if (!strcmp(line, "state")) {
            if (breeze_instance_visualize(d->agents[d->selected].instance, BREEZE_VISUALIZE_TEXT,
                    write_file, stdout) != BREEZE_ERROR_NONE) return false;
        } else if (!strcmp(line, "trace")) print_trace(d);
        else if (!strcmp(line, "abort")) { if (!reset_guard(&d->agents[d->selected])) return false; }
        else if (!strncmp(line, "export ", 7) && line[7]) {
            puts(export_dot(d, line + 7) ? "Exported." : "Export failed.");
        } else if (*line) puts("Unknown command. Type help.");
    }
    return feof(stdin) && !ferror(stdin) && !ferror(stdout);
}

#define REQUIRE(expr) do { if (!(expr)) { fprintf(stderr, "Self-test line %d: %s\n", \
    __LINE__, #expr); return false; } } while (0)

static bool self_test(debugger_t* d)
{
    debug_guard_t* a = &d->agents[0];
    debug_guard_t* b = &d->agents[1];
    while (d->next < 8) REQUIRE(advance(d));
    REQUIRE(a->guard.ticks[PATROL_DONE] == 1 && b->guard.ticks[PATROL_DONE] == 0);
    REQUIRE(advance(d)); /* special attack begins, beta takes normal attack */
    REQUIRE(a->guard.ticks[SPECIAL_START] == 1 && b->guard.ticks[NORMAL] == 1);
    if (breeze_trace_supported()) {
        REQUIRE(a->nodes[12].evaluated && a->nodes[12].status == BREEZE_RUNNING);
        REQUIRE(!b->nodes[12].evaluated);
        REQUIRE(a->count == TRACE_CAPACITY && a->dropped > 0);
    }
    while (d->next < 15) REQUIRE(advance(d));
    REQUIRE(a->guard.chance_draws == 1 && a->guard.aborts[RETREAT] == 1);
    breeze_node_state_info_t state;
    REQUIRE(breeze_instance_inspect_node(a->instance, 8, &state) == BREEZE_ERROR_NONE);
    REQUIRE(state.kind == BREEZE_INSPECT_STATE_COOLDOWN_TIME && state.state.cooldown_time.cooling);
    if (breeze_trace_supported()) {
        REQUIRE(a->nodes[8].evaluated_at == a->operation && a->nodes[8].status == BREEZE_FAILURE);
        REQUIRE(a->nodes[12].evaluated_at < a->operation);
        REQUIRE(a->nodes[4].exited && a->nodes[4].reason == BREEZE_EXIT_ABORTED);
        REQUIRE(a->nodes[17].interrupted_at == a->operation);
        const size_t first = (a->head + TRACE_CAPACITY - a->count) % TRACE_CAPACITY;
        for (size_t i = 1; i < a->count; ++i) {
            REQUIRE(a->events[(first + i - 1u) % TRACE_CAPACITY].operation <=
                    a->events[(first + i) % TRACE_CAPACITY].operation);
        }
    }
    while (d->next < 19) REQUIRE(advance(d));
    REQUIRE(a->guard.ticks[SPECIAL_DONE] == 2);
    REQUIRE(reset_guard(a));
    REQUIRE(breeze_instance_inspect_node(a->instance, 8, &state) == BREEZE_ERROR_NONE);
    REQUIRE(!state.state.cooldown_time.cooling);
    if (breeze_trace_supported()) {
        REQUIRE(a->events[(a->head + TRACE_CAPACITY - 1u) % TRACE_CAPACITY].event.kind ==
                BREEZE_TRACE_INSTANCE_RESET);
        REQUIRE(a->nodes[12].interrupted_at == a->operation);
    }
    REQUIRE(advance(d));
    REQUIRE(a->guard.ticks[SPECIAL_START] == 4 && b->guard.ticks[SPECIAL_START] == 0);
    REQUIRE(print_tree(d));
    REQUIRE(reset_guard(a) && reset_guard(b));
    for (size_t i = 0; i < ACTION_COUNT; ++i) {
        REQUIRE(!a->guard.active[i] && !b->guard.active[i]);
        REQUIRE(a->guard.enters[i] == a->guard.exits[i] && b->guard.enters[i] == b->guard.exits[i]);
    }
    REQUIRE(!a->guard.lifecycle_error && !b->guard.lifecycle_error);
    puts("Debugger scenario passed");
    return true;
}

int main(int argc, char** argv)
{
    if (argc > 2 || (argc == 2 && strcmp(argv[1], "--self-test"))) {
        fprintf(stderr, "Usage: %s [--self-test]\n", argv[0]); return EXIT_FAILURE;
    }
    debugger_t d = {0};
    bool ok = initialize(&d);
    if (ok) {
        printf("Tracing: %s\n", breeze_trace_supported() ? "enabled" : "disabled (inspection only)");
        ok = argc == 2 ? self_test(&d) : interactive(&d);
    }
    for (size_t i = 0; i < 2; ++i) breeze_instance_destroy(d.agents[i].instance);
    breeze_tree_destroy(d.tree);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
