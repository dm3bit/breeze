// SPDX-License-Identifier: MIT
#include "bt106_guard_model.h"
#include "bt11p2_specialized.h"
#include "bt11p2c.h"
#include "instance.h"
#include <breeze_trace.h>
#include <math.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"check failed line %d: %s\n",__LINE__,#x); abort(); } } while (0)
typedef struct { breeze_trace_event_t events[256]; size_t count; } log_t;
static void record(const breeze_instance_t* i,const breeze_trace_event_t* e,void* ctx)
{
    (void)i; log_t* l=ctx; CHECK(l->count<256); l->events[l->count++]=*e;
}
static void compare_logs(log_t* a,log_t* b)
{
    CHECK(a->count==b->count);
    for(size_t j=0;j<a->count;++j) {
        const breeze_trace_event_t x=a->events[j], y=b->events[j];
        CHECK(x.kind==y.kind && x.index==y.index);
        if(x.kind==BREEZE_TRACE_NODE_RESULT || x.kind==BREEZE_TRACE_TICK_END) {
            CHECK(x.error==y.error); if(x.error==BREEZE_ERROR_NONE) CHECK(x.status==y.status);
        }
        if(x.kind==BREEZE_TRACE_ACTION_EXIT) CHECK(x.reason==y.reason);
    }
    a->count=b->count=0;
}
static void compare(const guard_t* a,const guard_t* b,const breeze_instance_t* x,const breeze_instance_t* y)
{
    CHECK(a->chance_draws==b->chance_draws && a->wait_draws==b->wait_draws && a->remembered==b->remembered);
    CHECK(!a->lifecycle_error && !b->lifecycle_error);
    for(size_t k=0;k<ACTION_COUNT;++k) {
        CHECK(a->enters[k]==b->enters[k] && a->ticks[k]==b->ticks[k] && a->exits[k]==b->exits[k] && a->aborts[k]==b->aborts[k] && a->active[k]==b->active[k]);
    }
    for(size_t k=0;k<32;++k) {
        breeze_node_state_info_t p,q;
        CHECK(breeze_instance_inspect_node(x,k,&p)==BREEZE_ERROR_NONE);
        CHECK(breeze_instance_inspect_node(y,k,&q)==BREEZE_ERROR_NONE);
        CHECK(p.kind==q.kind);
        switch(p.kind) {
        case BREEZE_INSPECT_STATE_NONE: break;
        case BREEZE_INSPECT_STATE_ACTION: CHECK(p.state.action_active==q.state.action_active); break;
        case BREEZE_INSPECT_STATE_COMPOSITE: CHECK(p.state.running_child==q.state.running_child); break;
        case BREEZE_INSPECT_STATE_TIMEOUT_TIME:
            CHECK(p.state.timeout_time.active==q.state.timeout_time.active);
            if(p.state.timeout_time.active) CHECK(p.state.timeout_time.started==q.state.timeout_time.started && p.state.timeout_time.previous==q.state.timeout_time.previous);
            break;
        case BREEZE_INSPECT_STATE_COOLDOWN_TIME:
            CHECK(p.state.cooldown_time.running==q.state.cooldown_time.running && p.state.cooldown_time.cooling==q.state.cooldown_time.cooling);
            if(p.state.cooldown_time.cooling) CHECK(p.state.cooldown_time.started==q.state.cooldown_time.started);
            if(p.state.cooldown_time.cooling || p.state.cooldown_time.running) CHECK(p.state.cooldown_time.previous==q.state.cooldown_time.previous);
            break;
        default: abort();
        }
    }
}
static void inputs(guard_t* g,unsigned i,unsigned seed)
{
    unsigned p=(i+seed)%128u;
    g->time=(double)i*.25;
    g->visible=p>=32 && p<80; g->critical=p>=56 && p<64;
    if(p==80) {g->remembered=true;g->ticks[SEARCH]=0;}
    g->blocked=p<4; g->animation_done=p%4==0;
    g->chance_sample=(seed%2)?UINT32_MAX:0; g->wait_sample=seed*UINT32_C(2654435761);
    if(i%137==100) g->time=NAN;
    if(i%137==101) g->time=-1;
    if(i%137==102) g->time=0;
}
static void check_variant(breeze_error_t (*candidate)(breeze_instance_t*,breeze_status_t*))
{
    breeze_tree_t* t=bt11p2b_create_tree(); CHECK(bt11p2b_compatible(t)); CHECK(bt11p2c_compatible(t));
    CHECK(!bt11p2_compatible(NULL));
    for(unsigned seed=0;seed<32;++seed) {
        guard_t a={0},b={0}; log_t l={0},m={0};
        breeze_instance_t* x=breeze_instance_create(t,&a), *y=breeze_instance_create(t,&b); CHECK(x && y);
        if(breeze_trace_supported()) {CHECK(breeze_instance_set_trace(x,record,&l)==BREEZE_ERROR_NONE);CHECK(breeze_instance_set_trace(y,record,&m)==BREEZE_ERROR_NONE);}
        for(unsigned i=0;i<1024;++i) {
            inputs(&a,i,seed);inputs(&b,i,seed);
            breeze_status_t s=BREEZE_FAILURE,u=BREEZE_FAILURE;
            CHECK(breeze_tick(x,&s)==candidate(y,&u)); CHECK(s==u);
            compare(&a,&b,x,y);compare_logs(&l,&m);
            if(i%89==87) {CHECK(breeze_instance_abort(x)==breeze_instance_abort(y));compare(&a,&b,x,y);compare_logs(&l,&m);}
        }
        breeze_instance_destroy(x);breeze_instance_destroy(y);compare_logs(&l,&m);
        CHECK(!a.lifecycle_error && !b.lifecycle_error);
        for(size_t k=0;k<ACTION_COUNT;++k) CHECK(a.exits[k]==b.exits[k] && a.aborts[k]==b.aborts[k] && !a.active[k] && !b.active[k]);
    }
    breeze_tree_destroy(t);puts("32768 paired ticks, inspection, application counters, resets and trace ordering: PASS");
}

int main(void)
{
    breeze_tree_t* t=bt11p2b_create_tree(); CHECK(bt11p2b_compatible(t)); CHECK(bt11p2c_compatible(t));
    t->nodes[3].data.timeout_time.duration=2.; CHECK(!bt11p2b_compatible(t)); CHECK(!bt11p2c_compatible(t));
    t->nodes[3].data.timeout_time.duration=1.; CHECK(bt11p2b_compatible(t)); CHECK(bt11p2c_compatible(t));
    const void* params=t->nodes[10].data.condition.parameters;
    breeze_std_random_chance_t bad=*(const breeze_std_random_chance_t*)params;
    bad.probability=.4;
    t->nodes[10].data.condition.parameters=&bad; CHECK(!bt11p2b_compatible(t)); CHECK(!bt11p2c_compatible(t));
    t->nodes[10].data.condition.parameters=params;
    const void* action_params=t->nodes[4].data.action.desc.parameters;
    const action_t wrong=IDLE;
    t->nodes[4].data.action.desc.parameters=&wrong; CHECK(!bt11p2b_compatible(t)); CHECK(!bt11p2c_compatible(t));
    t->nodes[4].data.action.desc.parameters=action_params;
    const breeze_condition_fn original=t->nodes[2].data.condition.callback;
    t->nodes[2].data.condition.callback=t->nodes[6].data.condition.callback;
    CHECK(!bt11p2b_compatible(t)); CHECK(!bt11p2c_compatible(t)); t->nodes[2].data.condition.callback=original;
    const size_t offset=t->nodes[4].state_offset;
    t->nodes[4].state_offset=t->nodes[11].state_offset;
    CHECK(!bt11p2b_compatible(t)); CHECK(!bt11p2c_compatible(t)); t->nodes[4].state_offset=offset;
    CHECK(bt11p2b_compatible(t)); CHECK(bt11p2c_compatible(t));
    const size_t user_offset=t->nodes[16].data.action.user_state_offset;
    t->nodes[16].data.action.user_state_offset=192;
    CHECK(!bt11p2c_compatible(t));
    t->nodes[16].data.action.user_state_offset=user_offset;
    CHECK(bt11p2c_compatible(t));
    breeze_tree_destroy(t);
    check_variant(bt11p2_tick); check_variant(bt11p2b_tick_a); check_variant(bt11p2b_tick_b); check_variant(bt11p2c_tick);
    return 0;
}
