// SPDX-License-Identifier: MIT
#ifndef BREEZE_H
#define BREEZE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "breeze_allocator.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BREEZE_VERSION_MAJOR 0
#define BREEZE_VERSION_MINOR 1
#define BREEZE_VERSION_PATCH 0
#define BREEZE_VERSION_STRING "0.1.0"

typedef struct breeze_builder breeze_builder_t;
typedef struct breeze_tree breeze_tree_t;
typedef struct breeze_instance breeze_instance_t;

typedef enum {
    BREEZE_SUCCESS = 0,
    BREEZE_FAILURE,
    BREEZE_RUNNING,
} breeze_status_t;

typedef enum {
    BREEZE_COMPOSITE_REACTIVE = 0,
    BREEZE_COMPOSITE_MEMORY,
} breeze_composite_policy_t;

typedef enum {
    BREEZE_PARALLEL_ALL = 0,
    BREEZE_PARALLEL_ANY,
} breeze_parallel_policy_t;

typedef enum {
    BREEZE_EXIT_SUCCESS = 0,
    BREEZE_EXIT_FAILURE,
    BREEZE_EXIT_ABORTED,
} breeze_exit_reason_t;

typedef enum {
    BREEZE_ERROR_NONE = 0,
    BREEZE_ERROR_INVALID_ARGUMENT,
    BREEZE_ERROR_OUT_OF_MEMORY,
    BREEZE_ERROR_OVERFLOW,
    BREEZE_ERROR_INVALID_STRUCTURE,
    BREEZE_ERROR_DEPTH_LIMIT,
    BREEZE_ERROR_UNSUPPORTED_ALIGNMENT,
    BREEZE_ERROR_UNSUPPORTED_NODE,
    BREEZE_ERROR_INVALID_STATUS,
    BREEZE_ERROR_BUSY,
    BREEZE_ERROR_UNSUPPORTED_FEATURE,
    BREEZE_ERROR_WRITE_FAILED,
    BREEZE_ERROR_INVALID_UTILITY,
} breeze_error_t;

/* Application-controlled simulation clock, in seconds. */
typedef double (*breeze_clock_fn)(void* context, const void* parameters);
/* Uniform 32-bit draws; callback and borrowed parameters must remain valid.
 * Independent instances may invoke the callback concurrently. */
typedef uint32_t (*breeze_random_fn)(void* context, const void* parameters);
typedef struct {
    breeze_random_fn random;
    const void* parameters;
} breeze_random_selector_desc_t;

typedef bool (*breeze_condition_fn)(void* context, const void* parameters);
typedef void (*breeze_action_enter_fn)(void* context, const void* parameters, void* state);
typedef breeze_status_t (*breeze_action_tick_fn)(void* context, const void* parameters, void* state);
typedef void (*breeze_action_exit_fn)(
    void* context,
    const void* parameters,
    void* state,
    breeze_exit_reason_t reason
);

typedef struct {
    breeze_action_enter_fn enter;
    breeze_action_tick_fn tick;
    breeze_action_exit_fn exit;
    const void* parameters;
    size_t state_size;
    size_t state_alignment;
} breeze_action_desc_t;

const char* breeze_version(void);
const char* breeze_error_string(breeze_error_t error);
/* Builder errors are sticky until reset. Descriptors are copied;
 * parameter objects are borrowed unless a _copy function is used.
 * Build does not consume the builder. */
breeze_builder_t* breeze_builder_create(void);
/* Copies a valid descriptor; NULL or incomplete descriptors are rejected.
 * The allocator context must outlive the builder and its allocations. */
breeze_builder_t* breeze_builder_create_with_allocator(const breeze_allocator_t* allocator);
void breeze_builder_destroy(breeze_builder_t* builder);
void breeze_builder_reset(breeze_builder_t* builder);
breeze_error_t breeze_builder_get_error(const breeze_builder_t* builder);
bool breeze_builder_action(breeze_builder_t* builder, const breeze_action_desc_t* desc);
bool breeze_builder_condition(breeze_builder_t* builder, breeze_condition_fn callback, const void* parameters);
/* Copy a nonempty parameter object immediately into builder-owned storage.
 * Each successful build owns a separate immutable copy. Nested pointers are
 * not copied; their targets remain borrowed. Supports fundamental alignment
 * up to _Alignof(max_align_t); size must describe the complete source object.
 * NULL parameters and zero size are invalid. Reset/destroy frees builder copies. */
bool breeze_builder_action_copy(
    breeze_builder_t* builder,
    const breeze_action_desc_t* desc,
    size_t size
);
bool breeze_builder_condition_copy(
    breeze_builder_t* builder,
    breeze_condition_fn callback,
    const void* parameters,
    size_t size
);
bool breeze_builder_sequence(breeze_builder_t* builder, breeze_composite_policy_t policy);
bool breeze_builder_selector(breeze_builder_t* builder, breeze_composite_policy_t policy);
/* Memory selector sampling direct children without replacement per activation.
 * RUNNING retains the chosen child. FAILURE tries remaining candidates;
 * SUCCESS, exhaustion and cancellation discard selection progress.
 * The RNG must provide usable uniform draws (rejection sampling may retry).
 * No RNG call is made when only one candidate remains. */
bool breeze_builder_random_selector(
    breeze_builder_t* builder, const breeze_random_selector_desc_t* desc
);
/* Memory selector with immutable finite nonnegative relative weights.
 * Defaults to 1.0; zero excludes a child. All zero returns FAILURE.
 * Positive candidates are drawn without replacement, using a 53-bit random
 * fraction (two uniform uint32_t draws) when more than one remains.
 * Finite precision limits extremely small relative probabilities.
 * Set weight on an already completed direct child of the currently open
 * weighted selector, by zero-based ordinal. Failure is sticky. */
bool breeze_builder_weighted_selector(
    breeze_builder_t* builder, const breeze_random_selector_desc_t* desc
);
bool breeze_builder_set_child_weight(breeze_builder_t* builder, size_t child, double weight);
/* Observational scores: finite positive values are eligible; nonpositive
 * values are excluded. NaN/infinity cause INVALID_UTILITY and normal tick
 * error recovery. Memory policy snapshots scores once per activation.
 * Reactive policy captures scores each visit and retains an eligible running
 * child if best_score - current_score <= switch_threshold. Otherwise it aborts
 * that child before replacement. Failed or preempted children are not retried
 * in the same visit. Threshold must be finite and nonnegative; MEMORY requires
 * zero. All valid scores are captured before executing or preempting a child. */
typedef double (*breeze_utility_fn)(void* context, const void* parameters);
typedef struct {
    breeze_composite_policy_t policy;
    double switch_threshold;
} breeze_utility_selector_desc_t;
bool breeze_builder_utility_selector(
    breeze_builder_t* builder, const breeze_utility_selector_desc_t* desc
);
/* Every completed direct child needs a callback; ordinal is zero-based.
 * Borrowed parameters or independently owned copies, as for action_copy. */
bool breeze_builder_set_child_utility(breeze_builder_t* builder, size_t child,
    breeze_utility_fn utility, const void* parameters);
bool breeze_builder_set_child_utility_copy(breeze_builder_t* builder, size_t child,
    breeze_utility_fn utility, const void* parameters, size_t size);
bool breeze_builder_parallel(breeze_builder_t* builder, breeze_parallel_policy_t policy);
bool breeze_builder_inverter(breeze_builder_t* builder);
/* Terminal status overrides; RUNNING is preserved. Each decorator has one child. */
bool breeze_builder_succeeder(breeze_builder_t* builder);
bool breeze_builder_failer(breeze_builder_t* builder);
/* Positive counts only. Repeat requires count successes, fails on first failure.
 * Retry permits at most attempts total (including the initial attempt), succeeds
 * on first success. Both tick their child at most once per outer tick and reset
 * progress on terminal result or abort. */
bool breeze_builder_repeat(breeze_builder_t* builder, size_t count);
bool breeze_builder_retry(breeze_builder_t* builder, size_t attempts);
/* Unbounded repetition, exactly one child evaluation per decorator visit.
 * RepeatForever: SUCCESS or RUNNING -> RUNNING, FAILURE -> FAILURE.
 * RepeatUntilFailure: SUCCESS or RUNNING -> RUNNING, FAILURE -> SUCCESS.
 * RetryUntilSuccess: FAILURE or RUNNING -> RUNNING, SUCCESS -> SUCCESS.
 * All require one child, store no local progress, and propagate errors. */
bool breeze_builder_repeat_forever(breeze_builder_t* builder);
bool breeze_builder_repeat_until_failure(breeze_builder_t* builder);
bool breeze_builder_retry_until_success(breeze_builder_t* builder);
/* Positive evaluation budget. The final allowed child evaluation may finish
 * normally; if still RUNNING, cancel the child and return FAILURE immediately. */
bool breeze_builder_timeout(breeze_builder_t* builder, size_t ticks);
/* Finite nonnegative duration, sampled before each child evaluation. At or
 * beyond the deadline, or on invalid/backwards time, cancel and fail without
 * evaluating the child. Zero duration never activates the child. Clock
 * parameters are borrowed; the configuration values are stored by value. */
bool breeze_builder_timeout_time(
    breeze_builder_t* builder,
    double duration,
    breeze_clock_fn clock,
    const void* parameters
);
/* After child SUCCESS, reject the next ticks evaluations of this decorator.
 * Zero disables the delay. Failure and interruption do not start cooldown.
 * Completed cooldown history survives internal subtree interruption and is
 * cleared by explicit instance abort and runtime error recovery. */
bool breeze_builder_cooldown(breeze_builder_t* builder, size_t ticks);
/* After child SUCCESS, reject evaluations until duration seconds have elapsed
 * from the clock sample taken before that successful evaluation. Duration must
 * be finite and nonnegative. Clock parameters are borrowed. Invalid/backwards
 * samples fail closed. Subtree interruption preserves completed cooldowns;
 * explicit instance abort and runtime error recovery clear them. */
bool breeze_builder_cooldown_time(
    breeze_builder_t* builder,
    double duration,
    breeze_clock_fn clock,
    const void* parameters
);
/* Append a closed copy of a finalized subtree as one child (or the root).
 * Borrowed parameters retain their original lifetime requirements.
 * Owned parameter bytes and node metadata are copied independently.
 * Nested pointers within copied parameters remain borrowed.
 * The source can be destroyed after success. Errors are sticky until reset.
 * The last appended node for annotation is the copied final preorder node. */
bool breeze_builder_append_tree(breeze_builder_t* builder, const breeze_tree_t* tree);
bool breeze_builder_end(breeze_builder_t* builder);
breeze_tree_t* breeze_builder_build(breeze_builder_t* builder);
/* Independently selects the finalized definition allocator. The descriptor
 * is copied; its context must outlive the tree. Invalid descriptors set a
 * sticky INVALID_ARGUMENT error. Ordinary build uses the default allocator,
 * even when the builder uses a custom allocator. */
breeze_tree_t* breeze_builder_build_with_allocator(
    breeze_builder_t* builder,
    const breeze_allocator_t* allocator
);

void breeze_tree_destroy(breeze_tree_t* tree);
size_t breeze_tree_get_node_count(const breeze_tree_t* tree);
/* State region including internal padding, excluding instance header. */
size_t breeze_tree_get_instance_memory_size(const breeze_tree_t* tree);

/* The finalized tree and optional context are borrowed and must remain valid
 * until destruction. Returns NULL on invalid tree, size overflow or allocation
 * failure. Custom action state is uninitialized until the application writes it. */
breeze_instance_t* breeze_instance_create(const breeze_tree_t* tree, void* context);
/* Custom allocation uses a copied descriptor. Its context must outlive the
 * instance. NULL or incomplete descriptors are rejected. */
breeze_instance_t* breeze_instance_create_with_allocator(
    const breeze_tree_t* tree,
    void* context,
    const breeze_allocator_t* allocator
);
/* Required bytes and alignment for caller-owned storage; zero on invalid
 * tree (or size overflow for the size query). Values depend on build mode. */
size_t breeze_instance_get_storage_size(const breeze_tree_t* tree);
size_t breeze_instance_get_storage_alignment(const breeze_tree_t* tree);
/* Minimum aligned distance between slots in caller-owned contiguous storage.
 * Returns zero on invalid tree or size/rounding overflow. For N slots, check
 * N <= SIZE_MAX / stride before allocating N * stride bytes. The base must
 * satisfy the queried storage alignment. This does not initialize any slot. */
size_t breeze_instance_get_storage_stride(const breeze_tree_t* tree);
/* Initializes suitably aligned, writable storage of at least the queried size.
 * Storage must have no declared type (e.g. malloc or a malloc-backed pool),
 * must not overlap live objects, and must remain stable until destruction.
 * Invalid arguments leave storage untouched. Destroy before reusing storage. */
breeze_instance_t* breeze_instance_init(
    const breeze_tree_t* tree,
    void* context,
    void* storage,
    size_t storage_size
);
/* Aborts active actions before releasing allocator-owned storage. Caller-owned
 * storage is not freed; the instance lifetime ends on return. NULL is harmless.
 * A call from a callback on the same busy instance is ignored. */
void breeze_instance_destroy(breeze_instance_t* instance);
/* Evaluates from the root. On error, *status is unchanged.
 * Invalid callback status aborts active actions and resets execution progress
 * and cooldown history.
 * Supports all declared node types. Parallel visits pending and running
 * children once per tick in declaration order, caching terminal results.
 * ALL fails on the first failure and succeeds when all children succeed.
 * ANY succeeds on the first success and fails when all children fail.
 * A decisive result stops traversal immediately, aborts remaining active
 * descendants in declaration order, and resets progress for the next activation.
 * Memory composites resume their running child; reactive composites start
 * from the first child every tick. A displaced running subtree is aborted
 * synchronously after evaluating its replacement. Both policies restart
 * after a terminal result. Same-instance reentry is rejected.
 * Callbacks must return normally; concurrent access to one instance requires
 * external synchronization. */
breeze_error_t breeze_tick(breeze_instance_t* instance, breeze_status_t* status);
/* Borrowed view of caller-owned, initialized instance slots. The caller
 * guarantees valid backing storage, correct stride/alignment, and live selected
 * slots. Unselected slots need not be initialized. No ownership is transferred. */
typedef struct {
    void* base;
    size_t stride;
    size_t slot_count;
} breeze_batch_storage_t;

typedef struct {
    breeze_error_t error;
    breeze_status_t status;
} breeze_batch_result_t;

/* Allocation-free synchronous traversal. Structural argument errors leave all
 * instances and results untouched. Otherwise every selected slot is ticked in
 * selection order, even after an individual error. Return NONE means traversal
 * completed; inspect each result.error. On individual error status is FAILURE
 * (not a tree result). Results are in selection order, not slot order.
 * Empty selections allow NULL results. Indexed duplicates are ticked repeatedly.
 * Selection, view and results must not overlap instance storage or each other;
 * callbacks must not mutate them or invalidate selected slots. Concurrent calls
 * require disjoint selected instances and result regions, immutable shared tree
 * and parameters, and synchronization of any shared callback/trace state.
 * Join all jobs before modifying or destroying their inputs. No internal threads. */
breeze_error_t breeze_tick_range(
    const breeze_batch_storage_t* storage, size_t first, size_t count,
    breeze_batch_result_t* results
);
breeze_error_t breeze_tick_indexed(
    const breeze_batch_storage_t* storage, const size_t* indices, size_t count,
    breeze_batch_result_t* results
);
/* Fixed-population periodic scheduler; does not own or execute instances. */
typedef struct breeze_scheduler breeze_scheduler_t;
typedef struct {
    uint32_t period;
    uint32_t phase;
} breeze_schedule_slot_t;

typedef enum {
    BREEZE_SCHEDULE_ORDERED = 0,
    BREEZE_SCHEDULE_DIRECT,
} breeze_schedule_order_t;

/* Assign phase = ordinal within the same period modulo period, in slot order.
 * Reads periods only; replaces phases on success. Failure leaves slots unchanged.
 * NULL allocator selects the default allocator (also for constructors below). */
breeze_error_t breeze_schedule_balance(
    breeze_schedule_slot_t* slots, size_t count, const breeze_allocator_t* allocator
);
/* Copies slots. Count <= UINT32_MAX, periods > 0, phase < period.
 * Constructors leave *out unchanged on failure. Allocator context is borrowed.
 * Static storage is sparse in the occupied (period,phase) pairs. */
breeze_error_t breeze_scheduler_create_static(
    const breeze_schedule_slot_t* slots, size_t count,
    const breeze_allocator_t* allocator, breeze_scheduler_t** out
);
/* Dynamic storage is dense in the configured phase buckets: sum(periods)
 * must fit uint32_t. Periods must be nonzero and unique; all slot periods
 * must belong to this set. Copies configuration. Memory is proportional to
 * sum(periods) * ceil(count/64), plus membership and bucket metadata. */
breeze_error_t breeze_scheduler_create_dynamic(
    const breeze_schedule_slot_t* slots, size_t count,
    const uint32_t* periods, size_t period_count,
    const breeze_allocator_t* allocator, breeze_scheduler_t** out
);
void breeze_scheduler_destroy(breeze_scheduler_t* scheduler);
/* Dynamic only. Read the current period and phase, regardless of awake state
 * or collected frame (including UINT64_MAX). O(log configured periods), no
 * allocation or mutation. Invalid arguments leave *frequency unchanged.
 * Like other scheduler operations, calls must be serialized. */
breeze_error_t breeze_scheduler_get(
    const breeze_scheduler_t* scheduler, size_t slot, breeze_schedule_slot_t* frequency
);
/* Dynamic only. Replace membership after the last collected frame; before
 * first collection replace the initial schedule. Does not request a tick.
 * set_period chooses the least-populated phase (lowest phase on ties), and
 * is a no-op if the period is unchanged. After UINT64_MAX mutations fail. */
breeze_error_t breeze_scheduler_set(
    breeze_scheduler_t* scheduler, size_t slot, breeze_schedule_slot_t frequency
);
breeze_error_t breeze_scheduler_set_period(
    breeze_scheduler_t* scheduler, size_t slot, uint32_t period
);
/* Same operation and phase rules as set_period. On success write true only
 * if membership changed, false for unchanged period. Non-NULL changed is
 * required and must not alias scheduler storage. Failure preserves membership
 * and output. No allocations or changes to wake state or pending requests. */
breeze_error_t breeze_scheduler_set_period_ex(
    breeze_scheduler_t* scheduler, size_t slot, uint32_t period, bool* changed
);
/* Optional sleep/wake for dynamic schedulers only. Enable allocates two
 * bitmaps using the scheduler allocator, initially all slots awake and no
 * pending requests. Idempotent before terminal frame; failure changes nothing.
 * Empty populations need no bitmap allocation. No disable operation. */
breeze_error_t breeze_scheduler_enable_wake(breeze_scheduler_t* scheduler);
/* Sleep suppresses periodic eligibility, not requests or execution state.
 * Resume does not request a tick. Current awake state applies to the entire
 * interval since the last successful collection (or frame zero initially).
 * Changes are serialized between collections; collect during sleep to consume
 * elapsed intervals. No replay of already collected sleeping intervals.
 * Requests coalesce and are consumed by the next successful collection.
 * Both operations require wake enabled, a valid slot and nonterminal scheduler.
 * No allocations; no callbacks; no concurrent submission. */
breeze_error_t breeze_scheduler_set_awake(
    breeze_scheduler_t* scheduler, size_t slot, bool awake
);
breeze_error_t breeze_scheduler_request(breeze_scheduler_t* scheduler, size_t slot);
/* Strictly increasing absolute frames. First call covers [0, frame]; later
 * calls cover (last_frame, frame]. Each due slot appears once, even after gaps.
 * Capacity must cover the population, not just the expected due count.
 * ORDERED emits ascending indices; DIRECT (static only) emits period, phase,
 * then index order. No allocations. Invalid calls leave state/output unchanged.
 * Scheduler calls must be serialized; output and written must not overlap
 * each other or scheduler storage. Caller executes each selection at most once. */
breeze_error_t breeze_scheduler_collect(
    breeze_scheduler_t* scheduler, uint64_t frame, size_t* due,
    size_t capacity, size_t* written, breeze_schedule_order_t order
);
/* Synchronously aborts active actions and resets execution progress and
 * cooldown history.
 * NULL is invalid; an inactive instance may be aborted repeatedly. */
breeze_error_t breeze_instance_abort(breeze_instance_t* instance);
const breeze_tree_t* breeze_instance_get_tree(const breeze_instance_t* instance);
void* breeze_instance_get_context(const breeze_instance_t* instance);

#ifdef __cplusplus
}
#endif

#endif /* BREEZE_H */
