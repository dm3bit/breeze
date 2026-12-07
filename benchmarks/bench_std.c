// SPDX-License-Identifier: MIT
#include "breeze.h"
#include "breeze_std.h"
#include "ubench.h"
#include <stdlib.h>

#define TICKS 4096u

typedef enum {
    WAIT_UNTIL, WAIT_WHILE, WAIT_TIME, CHANCE, RANDOM_WAIT,
    RANDOM_ACTIVATION, TIMEOUT_RUNNING, TIMEOUT_EXPIRE, TIMEOUT_TIME_RUNNING, TIMEOUT_TIME_EXPIRE,
    COOLDOWN_BLOCKED, COOLDOWN_TIME_BLOCKED, REPEAT_FOREVER,
    REPEAT_UNTIL_FAILURE, RETRY_UNTIL_SUCCESS, CASE_COUNT
} kind_t;
typedef struct {
    breeze_tree_t* tree;
    breeze_instance_t* instance;
    double time;
    unsigned exits;
} fixture_t;
static fixture_t fixtures[CASE_COUNT];
static volatile breeze_status_t sink;
static bool yes(void* c, const void* p) { (void)c; (void)p; return true; }
static bool no(void* c, const void* p) { (void)c; (void)p; return false; }
static double clock_sample(void* c, const void* p) { (void)p; return ((fixture_t*)c)->time; }
static uint32_t random_sample(void* c, const void* p) { (void)c; (void)p; return UINT32_C(0x80000000); }
static breeze_status_t running(void* c, const void* p, void* s) { (void)c; (void)p; (void)s; return BREEZE_RUNNING; }
static breeze_status_t success(void* c, const void* p, void* s) { (void)c; (void)p; (void)s; return BREEZE_SUCCESS; }
static void aborted(void* c, const void* p, void* s, breeze_exit_reason_t reason)
{
    (void)p; (void)s;
    if (reason != BREEZE_EXIT_ABORTED) abort();
    ++((fixture_t*)c)->exits;
}
static void tick(fixture_t* f, breeze_status_t expected)
{
    breeze_status_t status;
    if (breeze_tick(f->instance, &status) != BREEZE_ERROR_NONE || status != expected) abort();
    sink = status;
}
static bool prepare(kind_t k)
{
    fixture_t* f = &fixtures[k];
    breeze_builder_t* b = breeze_builder_create();
    if (!b) return false;
    const breeze_action_desc_t run = {.tick=running};
    const breeze_action_desc_t succeed = {.tick=success};
    const breeze_action_desc_t expire = {.tick=running,.exit=aborted};
    switch (k) {
    case WAIT_UNTIL: breeze_builder_wait_until(b, &(breeze_std_predicate_t){.predicate=no}); break;
    case WAIT_WHILE: breeze_builder_wait_while(b, &(breeze_std_predicate_t){.predicate=yes}); break;
    case WAIT_TIME: breeze_builder_wait_time(b, &(breeze_std_wait_time_t){.duration=1,.clock=clock_sample}); break;
    case CHANCE: breeze_builder_random_chance(b, &(breeze_std_random_chance_t){.probability=.75,.random=random_sample}); break;
    case RANDOM_WAIT: case RANDOM_ACTIVATION:
        breeze_builder_random_wait_time(b, &(breeze_std_random_wait_time_t){.minimum=1,.maximum=3,.clock=clock_sample,.random=random_sample}); break;
    case TIMEOUT_RUNNING: case TIMEOUT_EXPIRE:
        breeze_builder_timeout(b,k==TIMEOUT_RUNNING?SIZE_MAX:1);
        breeze_builder_action(b,k==TIMEOUT_RUNNING?&run:&expire); breeze_builder_end(b); break;
    case TIMEOUT_TIME_RUNNING: case TIMEOUT_TIME_EXPIRE:
        breeze_builder_timeout_time(b,1,clock_sample,NULL); breeze_builder_action(b,k==TIMEOUT_TIME_RUNNING?&run:&expire); breeze_builder_end(b); break;
    case COOLDOWN_BLOCKED:
        breeze_builder_cooldown(b,SIZE_MAX); breeze_builder_action(b,&succeed); breeze_builder_end(b); break;
    case COOLDOWN_TIME_BLOCKED:
        breeze_builder_cooldown_time(b,1,clock_sample,NULL); breeze_builder_action(b,&succeed); breeze_builder_end(b); break;
    case REPEAT_FOREVER:
        breeze_builder_repeat_forever(b); breeze_builder_condition(b,yes,NULL); breeze_builder_end(b); break;
    case REPEAT_UNTIL_FAILURE:
        breeze_builder_repeat_until_failure(b); breeze_builder_condition(b,yes,NULL); breeze_builder_end(b); break;
    case RETRY_UNTIL_SUCCESS:
        breeze_builder_retry_until_success(b); breeze_builder_condition(b,no,NULL); breeze_builder_end(b); break;
    default: abort();
    }
    f->tree=breeze_builder_build(b); breeze_builder_destroy(b);
    if (!f->tree) return false;
    f->instance=breeze_instance_create(f->tree,f);
    if (!f->instance) return false;
    if (k==COOLDOWN_BLOCKED || k==COOLDOWN_TIME_BLOCKED) tick(f,BREEZE_SUCCESS);
    else if (k!=RANDOM_ACTIVATION && k!=TIMEOUT_EXPIRE && k!=TIMEOUT_TIME_EXPIRE && k!=CHANCE) tick(f,BREEZE_RUNNING);
    return true;
}
static void batch(kind_t k, breeze_status_t expected)
{
    for (unsigned i=0;i<TICKS;++i) tick(&fixtures[k],expected);
}
#define BENCH(name,k,status) UBENCH(std,name) { batch(k,status); }
BENCH(wait_until,WAIT_UNTIL,BREEZE_RUNNING)
BENCH(wait_while,WAIT_WHILE,BREEZE_RUNNING)
BENCH(wait_time,WAIT_TIME,BREEZE_RUNNING)
BENCH(random_chance,CHANCE,BREEZE_SUCCESS)
BENCH(random_wait_time,RANDOM_WAIT,BREEZE_RUNNING)
BENCH(timeout_running,TIMEOUT_RUNNING,BREEZE_RUNNING)
BENCH(timeout_expire,TIMEOUT_EXPIRE,BREEZE_FAILURE)
BENCH(timeout_time_running,TIMEOUT_TIME_RUNNING,BREEZE_RUNNING)
BENCH(cooldown_blocked,COOLDOWN_BLOCKED,BREEZE_FAILURE)
BENCH(cooldown_time_blocked,COOLDOWN_TIME_BLOCKED,BREEZE_FAILURE)
BENCH(repeat_forever,REPEAT_FOREVER,BREEZE_RUNNING)
BENCH(repeat_until_failure,REPEAT_UNTIL_FAILURE,BREEZE_RUNNING)
BENCH(retry_until_success,RETRY_UNTIL_SUCCESS,BREEZE_RUNNING)
UBENCH(std,random_wait_cycle)
{
    fixture_t* f=&fixtures[RANDOM_ACTIVATION];
    for (unsigned i=0;i<TICKS/2;++i) {
        tick(f,BREEZE_RUNNING);
        f->time+=2;
        tick(f,BREEZE_SUCCESS);
    }
}
UBENCH(std,timeout_time_expire_cycle)
{
    fixture_t* f=&fixtures[TIMEOUT_TIME_EXPIRE];
    unsigned before=f->exits;
    for (unsigned i=0;i<TICKS/2;++i) {
        tick(f,BREEZE_RUNNING);
        f->time+=1;
        tick(f,BREEZE_FAILURE);
    }
    if (f->exits-before!=TICKS/2) abort();
}
UBENCH_STATE();
int main(int argc,const char* const argv[])
{
    int result=EXIT_FAILURE;
    bool ok=true;
    for (kind_t k=0;k<CASE_COUNT;++k) if (!prepare(k)) { ok=false; break; }
    if (ok) result=ubench_main(argc,argv);
    for (kind_t k=0;k<CASE_COUNT;++k) {
        breeze_instance_destroy(fixtures[k].instance);
        breeze_tree_destroy(fixtures[k].tree);
    }
    return result;
}
