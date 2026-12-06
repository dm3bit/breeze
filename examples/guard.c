// SPDX-License-Identifier: MIT
#include <breeze.h>
#include <stdio.h>
#include <stdlib.h>

typedef enum {
    ACTION_PATROL,
    ACTION_PATH,
    ACTION_MOVE,
    ACTION_FIRE,
    ACTION_TRACK,
    ACTION_COUNT,
} action_kind_t;

typedef struct {
    action_kind_t kind;
    const char* name;
    unsigned duration;
} action_params_t;

typedef struct {
    unsigned ticks;
} action_state_t;

typedef struct {
    const char* name;
    bool enemy_visible;
    unsigned path_attempts;
    unsigned position;
    unsigned shots;
    unsigned enters[ACTION_COUNT];
    unsigned successes[ACTION_COUNT];
    unsigned failures[ACTION_COUNT];
    unsigned aborts[ACTION_COUNT];
    bool active[ACTION_COUNT];
    bool lifecycle_error;
} guard_t;

/* These objects are borrowed by the shared tree and have static lifetime. */
static const action_params_t patrol = {ACTION_PATROL, "patrol", 0};
static const action_params_t path = {ACTION_PATH, "find path", 1};
static const action_params_t move = {ACTION_MOVE, "move", 2};
static const action_params_t fire = {ACTION_FIRE, "fire", 1};
static const action_params_t track = {ACTION_TRACK, "track", 5};

static bool enemy_visible(void* context, const void* parameters)
{
    (void)parameters;
    const guard_t* guard = context;
    return guard->enemy_visible;
}

static void action_enter(void* context, const void* parameters, void* state)
{
    guard_t* guard = context;
    const action_params_t* params = parameters;
    *(action_state_t*)state = (action_state_t){0};
    if (guard->active[params->kind]) {
        guard->lifecycle_error = true;
    }
    guard->active[params->kind] = true;
    ++guard->enters[params->kind];
    printf("  %s: enter %s\n", guard->name, params->name);
}

static breeze_status_t action_tick(void* context, const void* parameters, void* state)
{
    guard_t* guard = context;
    const action_params_t* params = parameters;
    action_state_t* progress = state;
    if (!guard->active[params->kind]) {
        guard->lifecycle_error = true;
    }
    ++progress->ticks;

    switch (params->kind) {
    case ACTION_PATROL:
        ++guard->position;
        return BREEZE_RUNNING;
    case ACTION_PATH:
        ++guard->path_attempts;
        return guard->path_attempts == 1 ? BREEZE_FAILURE : BREEZE_SUCCESS;
    case ACTION_MOVE:
        ++guard->position;
        break;
    case ACTION_FIRE:
        ++guard->shots;
        printf("  %s: shot %u\n", guard->name, guard->shots);
        break;
    case ACTION_TRACK:
        break;
    default:
        return BREEZE_FAILURE;
    }
    return progress->ticks >= params->duration ? BREEZE_SUCCESS : BREEZE_RUNNING;
}

static void action_exit(
    void* context,
    const void* parameters,
    void* state,
    breeze_exit_reason_t reason
)
{
    guard_t* guard = context;
    const action_params_t* params = parameters;
    const action_state_t* progress = state;
    const char* label = "unknown";
    if (!guard->active[params->kind]) {
        guard->lifecycle_error = true;
    }
    /* Release only this action's resources, not another branch's resources. */
    guard->active[params->kind] = false;
    switch (reason) {
    case BREEZE_EXIT_SUCCESS:
        ++guard->successes[params->kind];
        label = "success";
        break;
    case BREEZE_EXIT_FAILURE:
        ++guard->failures[params->kind];
        label = "failure";
        break;
    case BREEZE_EXIT_ABORTED:
        ++guard->aborts[params->kind];
        label = "aborted";
        break;
    default:
        guard->lifecycle_error = true;
        break;
    }
    printf("  %s: exit %s (%s, %u ticks)\n", guard->name, params->name, label,
           progress->ticks);
}

static bool add_action(breeze_builder_t* builder, const action_params_t* params)
{
    const breeze_action_desc_t desc = {
        .enter = action_enter,
        .tick = action_tick,
        .exit = action_exit,
        .parameters = params,
        .state_size = sizeof(action_state_t),
        .state_alignment = _Alignof(action_state_t),
    };
    return breeze_builder_action(builder, &desc);
}

static breeze_tree_t* create_tree(void)
{
    breeze_builder_t* builder = breeze_builder_create();
    if (!builder) {
        fputs("Cannot allocate builder\n", stderr);
        return NULL;
    }

    /* Sticky errors let the final build report the first construction error. */
    breeze_builder_selector(builder, BREEZE_COMPOSITE_REACTIVE);
        breeze_builder_sequence(builder, BREEZE_COMPOSITE_REACTIVE);
            breeze_builder_condition(builder, enemy_visible, NULL);
            breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL);
                breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY);
                    breeze_builder_retry(builder, 3);
                        add_action(builder, &path);
                    breeze_builder_end(builder);
                    add_action(builder, &move);
                    breeze_builder_repeat(builder, 2);
                        add_action(builder, &fire);
                    breeze_builder_end(builder);
                breeze_builder_end(builder);
                add_action(builder, &track);
            breeze_builder_end(builder);
        breeze_builder_end(builder);
        add_action(builder, &patrol);
    breeze_builder_end(builder);

    breeze_tree_t* tree = breeze_builder_build(builder);
    if (!tree) {
        fprintf(stderr, "Build failed: %s\n",
                breeze_error_string(breeze_builder_get_error(builder)));
    }
    breeze_builder_destroy(builder);
    return tree;
}

static bool tick_guard(breeze_instance_t* instance, breeze_status_t expected)
{
    breeze_status_t status;
    const breeze_error_t error = breeze_tick(instance, &status);
    if (error != BREEZE_ERROR_NONE) {
        fprintf(stderr, "Tick failed: %s\n", breeze_error_string(error));
        return false;
    }
    const guard_t* guard = breeze_instance_get_context(instance);
    printf("  %s: %s, position=%u, shots=%u\n", guard->name,
           status == BREEZE_RUNNING ? "running" :
           status == BREEZE_SUCCESS ? "success" : "failure",
           guard->position, guard->shots);
    if (status != expected) {
        fprintf(stderr, "%s: unexpected root status\n", guard->name);
        return false;
    }
    return !guard->lifecycle_error;
}

static bool balanced(const guard_t* guard)
{
    if (guard->lifecycle_error) {
        return false;
    }
    for (size_t i = 0; i < ACTION_COUNT; ++i) {
        if (guard->active[i] || guard->enters[i] !=
            guard->successes[i] + guard->failures[i] + guard->aborts[i]) {
            return false;
        }
    }
    return true;
}

int main(void)
{
    breeze_tree_t* tree = create_tree();
    if (!tree) {
        return EXIT_FAILURE;
    }
    guard_t alpha = {.name = "Alpha"};
    guard_t bravo = {.name = "Bravo"};
    breeze_instance_t* first = breeze_instance_create(tree, &alpha);
    breeze_instance_t* second = breeze_instance_create(tree, &bravo);
    bool ok = first && second;
    if (!ok) {
        fputs("Cannot allocate instances\n", stderr);
    }
    printf("Shared tree: %zu nodes, %zu state bytes per guard\n",
           breeze_tree_get_node_count(tree), breeze_tree_get_instance_memory_size(tree));

    for (unsigned tick = 1; ok && tick <= 8; ++tick) {
        alpha.enemy_visible = tick >= 2 && tick <= 3;
        bravo.enemy_visible = tick >= 3 && tick <= 7;
        printf("Tick %u (enemy: Alpha=%d Bravo=%d)\n", tick,
               alpha.enemy_visible, bravo.enemy_visible);
        ok = tick_guard(first, BREEZE_RUNNING) &&
             tick_guard(second, tick == 7 ? BREEZE_SUCCESS : BREEZE_RUNNING);
        /* Both combat actions should have been interrupted when Alpha lost sight. */
        if (ok && tick == 4) {
            ok = alpha.aborts[ACTION_MOVE] == 1 && alpha.aborts[ACTION_TRACK] == 1 &&
                 !alpha.active[ACTION_MOVE] && !alpha.active[ACTION_TRACK] &&
                 alpha.active[ACTION_PATROL] && bravo.active[ACTION_TRACK];
        }
    }

    puts("Shutdown");
    breeze_instance_destroy(first);
    breeze_instance_destroy(second);
    breeze_tree_destroy(tree);

    /* Always-on scenario checks, including Release builds. */
    ok = ok && balanced(&alpha) && balanced(&bravo) &&
         alpha.shots == 0 && alpha.failures[ACTION_PATH] == 1 &&
         alpha.successes[ACTION_PATH] == 1 && alpha.aborts[ACTION_MOVE] == 1 &&
         alpha.aborts[ACTION_TRACK] == 1 && alpha.aborts[ACTION_PATROL] == 2 &&
         bravo.shots == 2 && bravo.failures[ACTION_PATH] == 1 &&
         bravo.successes[ACTION_PATH] == 1 && bravo.successes[ACTION_MOVE] == 1 &&
         bravo.successes[ACTION_FIRE] == 2 && bravo.successes[ACTION_TRACK] == 1 &&
         bravo.aborts[ACTION_PATROL] == 2;
    puts(ok ? "Scenario passed" : "Scenario FAILED");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
