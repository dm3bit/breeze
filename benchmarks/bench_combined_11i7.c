// SPDX-License-Identifier: MIT
#include "bt11p3c_model.h"
#include "bt11p4_4_pool.h"
#include <inttypes.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <sched.h>
#include <stdatomic.h>

static uint64_t clock_ns(clockid_t id)
{
    struct timespec t;
    if (clock_gettime(id, &t)) abort();
    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}
static size_t number(const char* s, size_t max)
{
    char* end;
    errno = 0;
    unsigned long long n = strtoull(s, &end, 10);
    if (errno || end == s || *end || !n || n > max) exit(EXIT_FAILURE);
    return (size_t)n;
}
static uint64_t mix(uint64_t h, uint64_t x)
{
    return (h ^ x) * UINT64_C(1099511628211);
}
/* Absolute simulation time. Input transitions sampled on due ticks only;
 * remembered is a latched synthetic event, detected across skipped ticks.
 * No replay of missed evaluations. */
static void sample(guard_t* g, uint64_t frame, size_t i)
{
    const uint64_t q = frame + i % 128u;
    const uint64_t old = (uint64_t)(g->time * 4.0);
    /* Accelerated synthetic time: 0.25 seconds per scheduler frame. */
    g->time = (double)q * .25;
    unsigned phase = (unsigned)(q % 128u);
    g->visible = phase >= 32u && phase < 80u;
    g->critical = phase >= 56u && phase < 64u;
    if (q >= 80u && (old < 80u || (q - 80u)/128u > (old - 80u)/128u)) {
        g->remembered = true;
        g->ticks[SEARCH] = 0;
    }
    g->blocked = phase < 4u;
    g->animation_done = phase % 4u == 0u;
}
static uint64_t checksum(const guard_t* guards, size_t count)
{
    uint64_t h = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < count; ++i) {
        const guard_t* g = &guards[i];
        h = mix(h, (uint64_t)(g->time*4.0));
        h = mix(h, g->critical); h = mix(h, g->visible); h = mix(h, g->remembered);
        h = mix(h, g->blocked); h = mix(h, g->animation_done);
        h = mix(h, g->chance_draws); h = mix(h, g->wait_draws); h = mix(h, g->lifecycle_error);
        for (size_t k = 0; k < ACTION_COUNT; ++k) {
            h = mix(h, g->enters[k]); h = mix(h, g->ticks[k]); h = mix(h, g->exits[k]);
            h = mix(h, g->aborts[k]); h = mix(h, g->active[k]);
        }
    }
    return h;
}
/* Track requested bytes, not allocator overhead or process RSS. All callbacks
 * run on the coordinator during setup/destruction only. */
typedef struct { size_t live, peak, calls; } memory_t;
static void account(memory_t* m, size_t old, size_t n)
{
    if (old > m->live || n > SIZE_MAX - (m->live - old)) abort();
    m->live = m->live - old + n;
    if (m->live > m->peak) m->peak = m->live;
    ++m->calls;
}
static void* allocate(void* c, size_t n)
{
    void* p = malloc(n);
    if (p) account(c, 0, n);
    return p;
}
static void* reallocate(void* c, void* p, size_t old, size_t n)
{
    void* q = realloc(p, n);
    if (q) account(c, old, n);
    return q;
}
static void deallocate(void* c, void* p, size_t n)
{
    account(c, n, 0);
    free(p);
}
static breeze_tree_t* build_tree(const char* topology, const breeze_allocator_t* a)
{
    breeze_builder_t* b = breeze_builder_create_with_allocator(a);
    if (!b) abort();
    if (!strcmp(topology, "guard")) {
        breeze_builder_selector(b, BREEZE_COMPOSITE_REACTIVE);
        build_retreat(b, false); build_combat(b, false); build_search(b, false);
        build_patrol(b, false); build_idle(b, false);
        breeze_builder_end(b);
    } else if (!strcmp(topology, "parallel-tree")) {
        breeze_builder_parallel(b, BREEZE_PARALLEL_ANY);
        build_patrol(b, false); build_retreat(b, false);
        breeze_builder_end(b);
    } else if (!strcmp(topology, "memory-tree")) {
        breeze_builder_sequence(b, BREEZE_COMPOSITE_MEMORY);
        action(b, NORMAL);
        breeze_builder_wait_time(b, &(breeze_std_wait_time_t){.duration=0.5,.clock=clock_seconds});
        action(b, SPECIAL_DONE);
        breeze_builder_end(b);
    } else abort();
    breeze_tree_t* tree = breeze_builder_build_with_allocator(b, a);
    breeze_builder_destroy(b);
    if (!tree) abort();
    return tree;
}
typedef struct {
    breeze_batch_storage_t view;
    guard_t* guards;
    size_t* indices;
    breeze_batch_result_t* results;
    uint64_t frame;
    size_t due, block;
    bool dense;
    _Atomic size_t next;
} job_t;
static void execute(job_t* job, size_t first, size_t end)
{
    for (size_t j = first; j < end; ++j) {
        size_t i = job->dense ? j : job->indices[j];
        sample(&job->guards[i], job->frame, i);
    }
    breeze_error_t e = job->dense
        ? breeze_tick_range(&job->view, first, end-first, job->results+first)
        : breeze_tick_indexed(&job->view, job->indices+first, end-first, job->results+first);
    if (e != BREEZE_ERROR_NONE) abort();
}
/* The historical pool has a fixed range size. Give it one entry per
 * participant and distribute only the current selection's blocks here.
 * No changes to the frozen pool; no empty population-sized job dispatch. */
static uint64_t participate(void* context, size_t first, size_t end)
{
    job_t* job = context;
    if (end-first != 1) abort();
    for (;;) {
        size_t begin = atomic_fetch_add_explicit(&job->next, job->block, memory_order_relaxed);
        if (begin >= job->due) break;
        size_t n = job->due-begin < job->block ? job->due-begin : job->block;
        execute(job, begin, begin+n);
    }
    return 0;
}
static void ok(breeze_error_t e) { if (e != BREEZE_ERROR_NONE) abort(); }
static uint32_t period_for(size_t i)
{
    size_t x = i % 20;
    return x == 0 ? 1u : x < 4 ? 2u : x < 10 ? 6u : 30u;
}
int main(int argc, char** argv)
{
    if (argc < 11) return 1;
    const size_t count=number(argv[1],1000000), frames=number(argv[2],10000);
    const size_t warmup=!strcmp(argv[3],"0")?0:number(argv[3],10000);
    const char* workload=argv[4];
    const bool dense=!strcmp(workload,"full"), stat=!strcmp(workload,"static");
    const bool changing=!strcmp(workload,"changing");
    const bool dynamic=!strcmp(workload,"dynamic");
    const bool wake=changing || !strcmp(workload,"sleep50") || !strcmp(workload,"sleep90") || !strcmp(workload,"sleep100");
    if (!dense && !stat && !dynamic && !wake) return 1;
    const size_t asleep=!strcmp(workload,"sleep100")?100:!strcmp(workload,"sleep90")?90:wake?50:0;
    const bool parallel=!strcmp(argv[5],"parallel");
    if (!parallel && strcmp(argv[5],"serial")) return 1;
    const size_t block=number(argv[6],1000000);
    const bool verify=!strcmp(argv[8],"verify");
    if (!verify && strcmp(argv[8],"measure")) return 1;
    const size_t workers=(size_t)argc-9;
    int* cpus=calloc(workers,sizeof(*cpus));
    if (!cpus) abort();
    for (size_t i=0;i<workers;++i) {
        char* end; long c=strtol(argv[i+9],&end,10);
        if (end==argv[i+9] || *end || c<0 || c>=CPU_SETSIZE) return 1;
        cpus[i]=(int)c;
    }
    cpu_set_t affinity; CPU_ZERO(&affinity); CPU_SET((size_t)cpus[0],&affinity);
    if (sched_setaffinity(0,sizeof(affinity),&affinity)) abort();
    memory_t tree_mem={0}, sched_mem={0};
    const breeze_allocator_t ta={&tree_mem,allocate,reallocate,deallocate};
    const breeze_allocator_t sa={&sched_mem,allocate,reallocate,deallocate};
    breeze_tree_t* tree=build_tree(argv[7],&ta);
    size_t stride=breeze_instance_get_storage_stride(tree);
    if (!stride || count>SIZE_MAX/stride) abort();
    job_t job={.view={malloc(count*stride),stride,count},.guards=calloc(count,sizeof(guard_t)),
        .results=malloc(count*sizeof(breeze_batch_result_t)),.dense=dense,.block=block};
    atomic_init(&job.next,0);
    if (!dense) job.indices=malloc(count*sizeof(size_t));
    if (!job.view.base || !job.guards || !job.results || (!dense && !job.indices)) abort();
    breeze_scheduler_t* scheduler=NULL;
    breeze_schedule_slot_t* slots=dense?NULL:malloc(count*sizeof(*slots));
    bool* awake=verify&&wake?malloc(count*sizeof(*awake)):NULL;
    bool* requested=verify&&wake?calloc(count,sizeof(*requested)):NULL;
    if ((!dense&&!slots)||(verify&&wake&&(!awake||!requested))) abort();
    const uint32_t periods[]={1,2,6,30};
    if (!dense) {
        for (size_t i=0;i<count;++i) slots[i]=(breeze_schedule_slot_t){period_for(i),0};
        ok(breeze_schedule_balance(slots,count,&sa));
        if (stat) ok(breeze_scheduler_create_static(slots,count,&sa,&scheduler));
        else ok(breeze_scheduler_create_dynamic(slots,count,periods,4,&sa,&scheduler));
        if (wake) ok(breeze_scheduler_enable_wake(scheduler));
    }
    for (size_t i=0;i<count;++i) {
        if (wake) {
            bool active=(count<2000?i%100:(i/20)%100)>=asleep;
            ok(breeze_scheduler_set_awake(scheduler,i,active));
            if (verify) awake[i]=active;
        }
        job.guards[i].time=(double)(i%128u)*.25;
        job.guards[i].chance_sample=i%2?UINT32_MAX:0;
        job.guards[i].wait_sample=(uint32_t)i*UINT32_C(2654435761);
        if (!breeze_instance_init(tree,&job.guards[i],(unsigned char*)job.view.base+i*stride,stride)) abort();
    }
    if (!verify) { free(slots); slots=NULL; }
    bt44_pool_t* pool=parallel?bt44_pool_create(workers,workers,cpus,participate,&job,NULL,0,false,true):NULL;
    if (parallel&&!pool) abort();
    const size_t scheduler_calls=sched_mem.calls, tree_calls=tree_mem.calls;
    printf("%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu\n",stride,sizeof(guard_t),tree_mem.live,tree_mem.peak,
        sched_mem.live,sched_mem.peak,dense?0:count*sizeof(size_t),count*sizeof(breeze_batch_result_t),count*stride+count*sizeof(guard_t));
    uint64_t previous=0, frame=0;
    for (size_t f=0;f<frames+warmup;++f) {
        if (f) frame+=changing&&f%11==0?7u:1u;
        job.frame=frame;
        const uint64_t cpu_start=clock_ns(CLOCK_PROCESS_CPUTIME_ID);
        const uint64_t start=clock_ns(CLOCK_MONOTONIC);
        if (changing) {
            /* 1% explicit frequency migrations, 0.1% awake changes. */
            for (size_t j=0;j<(count/100?count/100:1);++j) {
                size_t i=(f*997+j*1031)%count;
                uint32_t p=periods[(f+j)%4];
                breeze_schedule_slot_t v={p,(uint32_t)((f+j)%p)};
                ok(breeze_scheduler_set(scheduler,i,v));
                if (verify) slots[i]=v;
            }
            for (size_t j=0;j<(count/1000?count/1000:1);++j) {
                size_t i=(f*733+j*1021)%count;
                bool active=(f+j)%2==0;
                ok(breeze_scheduler_set_awake(scheduler,i,active));
                if (verify) awake[i]=active;
            }
        }
        if (wake) for (size_t j=0;j<(count/1000?count/1000:1);++j) {
            size_t i=(f*997+j*1031)%count;
            ok(breeze_scheduler_request(scheduler,i)); ok(breeze_scheduler_request(scheduler,i));
            if (verify) requested[i]=true;
        }
        job.due=count;
        if (!dense) ok(breeze_scheduler_collect(scheduler,frame,job.indices,count,&job.due,BREEZE_SCHEDULE_ORDERED));
        if (verify&&!dense) {
            size_t n=0;
            for (size_t i=0;i<count;++i) {
                breeze_schedule_slot_t v=slots[i];
                bool periodic=frame>=v.phase && (!f || frame-(frame-v.phase)%v.period>previous);
                if ((periodic&&(!wake||awake[i]))||(wake&&requested[i])) {
                    if (n>=job.due||job.indices[n++]!=i) abort();
                }
                if (wake) requested[i]=false;
            }
            if (n!=job.due) abort();
        }
        uint64_t schedule=clock_ns(CLOCK_MONOTONIC)-start;
        if (pool && job.due) {
            atomic_store_explicit(&job.next,0,memory_order_relaxed);
            (void)bt44_pool_dispatch(pool);
        } else for (size_t first=0;first<job.due;) {
            size_t n=job.due-first<block?job.due-first:block;
            execute(&job,first,first+n); first+=n;
        }
        uint64_t elapsed=clock_ns(CLOCK_MONOTONIC)-start;
        uint64_t cpu=clock_ns(CLOCK_PROCESS_CPUTIME_ID)-cpu_start;
        previous=frame;
        uint64_t selection_hash=0,status_hash=0;
        for (size_t j=0;j<job.due;++j) {
            size_t i=dense?j:job.indices[j];
            if (i>=count || (!dense&&j&&i<=job.indices[j-1]) || job.results[j].error || job.guards[i].lifecycle_error) abort();
            selection_hash=mix(selection_hash,i);
            status_hash=mix(mix(status_hash,i),(uint64_t)job.results[j].status);
        }
        if (tree_mem.calls!=tree_calls||sched_mem.calls!=scheduler_calls) abort();
        printf("%zu,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%zu,%" PRIu64 ",%" PRIu64 "\n",f,frame,schedule,elapsed,cpu,job.due,selection_hash,status_hash);
    }
    bt44_pool_destroy(pool);
    uint64_t before=checksum(job.guards,count);
    for (size_t i=0;i<count;++i) {
        breeze_instance_destroy((void*)((unsigned char*)job.view.base+i*stride));
        if (job.guards[i].lifecycle_error) abort();
        for (size_t j=0;j<ACTION_COUNT;++j) if (job.guards[i].active[j]) abort();
    }
    printf("%" PRIu64 ",%" PRIu64 "\n",before,checksum(job.guards,count));
    breeze_scheduler_destroy(scheduler); breeze_tree_destroy(tree);
    if (tree_mem.live||sched_mem.live) abort();
    free(requested); free(awake); free(slots); free(job.indices); free(job.results); free(job.guards); free(job.view.base); free(cpus);
    return 0;
}
