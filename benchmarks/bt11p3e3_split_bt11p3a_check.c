// SPDX-License-Identifier: MIT
#include "bt106_guard_model.h"
#include "bt11p2c.h"
#include "bt11p3e2b_storage.h"
#include "instance.h"
#include <math.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"check failed line %d: %s\n",__LINE__,#x); abort(); } } while (0)
typedef struct { breeze_trace_event_t events[256]; size_t count; } log_t;
typedef struct {
    guard_t a, b;
#if BT11P3E3_LAYOUT != 0
    guard_diag_t da, db;
#endif
    breeze_instance_t* generic;
    bt11p2d_instance_t* compact;
    log_t l, m;
    bool external;
} pair_t;

static void record(const breeze_instance_t* i,const breeze_trace_event_t* e,void* ctx)
{
    (void)i;
    log_t* l=ctx;
    CHECK(l->count<256);
    l->events[l->count++]=*e;
}
static void record_compact(const bt11p2d_instance_t* i,const breeze_trace_event_t* e,void* ctx)
{
    (void)i;
    record(NULL,e,ctx);
}
static void compare_logs(log_t* a,log_t* b)
{
    CHECK(a->count==b->count);
    for(size_t j=0;j<a->count;++j) {
        const breeze_trace_event_t x=a->events[j], y=b->events[j];
        CHECK(x.kind==y.kind && x.index==y.index);
        if(x.kind==BREEZE_TRACE_NODE_RESULT || x.kind==BREEZE_TRACE_TICK_END) {
            CHECK(x.error==y.error);
            if(x.error==BREEZE_ERROR_NONE) CHECK(x.status==y.status);
        }
        if(x.kind==BREEZE_TRACE_ACTION_EXIT) CHECK(x.reason==y.reason);
    }
    a->count=b->count=0;
}
static void compare_guard(const guard_t* a,const guard_t* b)
{
    CHECK((a->time==b->time || (isnan(a->time) && isnan(b->time))) &&
        a->critical==b->critical && a->visible==b->visible && a->remembered==b->remembered &&
        a->blocked==b->blocked && a->animation_done==b->animation_done &&
        a->chance_sample==b->chance_sample && a->wait_sample==b->wait_sample &&
        GDIAG(a)->chance_draws==GDIAG(b)->chance_draws && GDIAG(a)->wait_draws==GDIAG(b)->wait_draws);
    CHECK(!a->lifecycle_error && !b->lifecycle_error);
    for(size_t k=0;k<ACTION_COUNT;++k) {
        CHECK(GDIAG(a)->enters[k]==GDIAG(b)->enters[k] && GDIAG(a)->ticks[k]==GDIAG(b)->ticks[k] &&
            GDIAG(a)->exits[k]==GDIAG(b)->exits[k] && GDIAG(a)->aborts[k]==GDIAG(b)->aborts[k] && GDIAG(a)->active[k]==GDIAG(b)->active[k]);
    }
}
static void compare_pair(pair_t* p)
{
    compare_guard(&p->a,&p->b);
    CHECK(bt11p2d_matches(p->compact,p->generic));
    compare_logs(&p->l,&p->m);
}
static void init_slot_pair(pair_t* p,const breeze_tree_t* t,void* slot,void* cold)
{
    *p=(pair_t){0};
#if BT11P3E3_LAYOUT != 0
    guard_bind(&p->a,&p->da); guard_bind(&p->b,&p->db);
#endif
    p->generic=breeze_instance_create(t,&p->a);
    p->external=slot!=NULL;
    p->compact=slot ? bt11p3e2b_init(t,&p->b,slot,bt11p2d_instance_size(),cold,bt11p3e2b_cold_size()) : bt11p2d_create(t,&p->b);
    CHECK(p->generic && p->compact);
    if(breeze_trace_supported()) {
        CHECK(breeze_instance_set_trace(p->generic,record,&p->l)==BREEZE_ERROR_NONE);
        CHECK(bt11p2d_set_trace(p->compact,record_compact,&p->m)==BREEZE_ERROR_NONE);
    } else CHECK(bt11p2d_set_trace(p->compact,record_compact,&p->m)==BREEZE_ERROR_UNSUPPORTED_FEATURE);
    compare_pair(p);
}
static void init_pair(pair_t* p,const breeze_tree_t* t)
{
    init_slot_pair(p,t,NULL,NULL);
}
static void tick_pair(pair_t* p)
{
    breeze_status_t s=BREEZE_FAILURE,u=BREEZE_FAILURE;
    CHECK(breeze_tick(p->generic,&s)==bt11p2d_tick(p->compact,&u));
    CHECK(s==u);
    compare_pair(p);
}
static void abort_pair(pair_t* p)
{
    CHECK(breeze_instance_abort(p->generic)==bt11p2d_abort(p->compact));
    compare_pair(p);
    for(size_t k=0;k<ACTION_COUNT;++k) CHECK(!GDIAG(&p->a)->active[k] && !GDIAG(&p->b)->active[k]);
}
static void destroy_pair(pair_t* p)
{
    breeze_instance_destroy(p->generic);
    if(p->external) CHECK(bt11p3a_fini(p->compact)==BREEZE_ERROR_NONE);
    else bt11p2d_destroy(p->compact);
    compare_guard(&p->a,&p->b);
    compare_logs(&p->l,&p->m);
    for(size_t k=0;k<ACTION_COUNT;++k) CHECK(!GDIAG(&p->a)->active[k] && !GDIAG(&p->b)->active[k]);
}
static void inputs(guard_t* g,unsigned i,unsigned seed)
{
    unsigned phase=(i+seed)%128u;
    g->time=(double)i*.25;
    g->visible=phase>=32 && phase<80;
    g->critical=phase>=56 && phase<64;
    if(phase==80) {g->remembered=true;GDIAG(g)->ticks[SEARCH]=0;}
    g->blocked=phase<4; g->animation_done=phase%4==0;
    g->chance_sample=(seed%2)?UINT32_MAX:0; g->wait_sample=seed*UINT32_C(2654435761);
    if(i%137==100) g->time=NAN;
    if(i%137==101) g->time=-1;
    if(i%137==102) g->time=0;
}
static breeze_node_state_info_t inspect(pair_t* p,size_t index)
{
    breeze_node_state_info_t s;
    CHECK(breeze_instance_inspect_node(p->generic,index,&s)==BREEZE_ERROR_NONE);
    return s;
}
/* Set only external inputs, not lifecycle counters. */
static void targeted_inputs(pair_t* p,double now,bool visible_now,bool critical_now,bool animation_now,
    uint32_t chance,uint32_t wait_sample,bool blocked_now)
{
    guard_t* guards[]={&p->a,&p->b};
    for(size_t i=0;i<2;++i) {
        guard_t* g=guards[i];
        g->time=now; g->visible=visible_now; g->critical=critical_now;
        g->animation_done=animation_now; g->chance_sample=chance;
        g->wait_sample=wait_sample; g->blocked=blocked_now;
    }
}
static void targeted(const breeze_tree_t* t)
{
    pair_t p;
    /* Special attack waiting, reactive preemption, completed cooldown
     * retention, invalid clock during cooldown, exact expiration and reset. */
    init_pair(&p,t);
    targeted_inputs(&p,0,true,false,false,0,0,false); tick_pair(&p);
    CHECK(inspect(&p,12).state.action_active);
    targeted_inputs(&p,.25,true,true,false,0,0,false); tick_pair(&p);
    CHECK(!inspect(&p,12).state.action_active && inspect(&p,4).state.action_active);
    targeted_inputs(&p,.5,true,false,true,0,0,false); tick_pair(&p);
    CHECK(inspect(&p,8).state.cooldown_time.cooling);
    targeted_inputs(&p,.75,true,true,true,0,0,false); tick_pair(&p);
    CHECK(inspect(&p,8).state.cooldown_time.cooling);
    targeted_inputs(&p,NAN,true,false,true,0,0,false); tick_pair(&p);
    CHECK(inspect(&p,8).state.cooldown_time.cooling);
    targeted_inputs(&p,5.5,true,false,true,0,0,false); tick_pair(&p);
    CHECK(inspect(&p,8).state.cooldown_time.cooling);
    CHECK(inspect(&p,8).state.cooldown_time.started==5.5);
    abort_pair(&p);
    CHECK(!inspect(&p,8).state.cooldown_time.cooling);
    destroy_pair(&p);
    /* Retreat timeout at exact boundary and backward-clock cancellation. */
    init_pair(&p,t);
    targeted_inputs(&p,10,false,true,false,0,0,false); tick_pair(&p);
    CHECK(inspect(&p,3).state.timeout_time.active);
    targeted_inputs(&p,11,false,true,false,0,0,false); tick_pair(&p);
    CHECK(GDIAG(&p.a)->aborts[RETREAT]==1 && !inspect(&p,3).state.timeout_time.active);
    targeted_inputs(&p,12,false,true,false,0,0,false); tick_pair(&p);
    CHECK(inspect(&p,3).state.timeout_time.active);
    targeted_inputs(&p,11.5,false,true,false,0,0,false); tick_pair(&p);
    CHECK(GDIAG(&p.a)->aborts[RETREAT]==2 && !inspect(&p,3).state.timeout_time.active);
    destroy_pair(&p);
    /* Standard wait payloads: normal recovery and random patrol pause.
     * Check active payloads on every paired tick, then cancel/re-enter. */
    init_pair(&p,t);
    targeted_inputs(&p,0,true,false,false,UINT32_MAX,0,false); tick_pair(&p);
    CHECK(inspect(&p,16).state.action_active);
    targeted_inputs(&p,.25,true,false,false,UINT32_MAX,0,false); tick_pair(&p);
    CHECK(inspect(&p,16).state.action_active);
    targeted_inputs(&p,.5,true,false,false,UINT32_MAX,0,false); tick_pair(&p);
    CHECK(!inspect(&p,16).state.action_active);
    targeted_inputs(&p,.75,true,false,false,UINT32_MAX,0,false); tick_pair(&p);
    CHECK(inspect(&p,16).state.action_active);
    targeted_inputs(&p,.5,true,false,false,UINT32_MAX,0,false); tick_pair(&p);
    CHECK(!inspect(&p,16).state.action_active);
    abort_pair(&p);
    targeted_inputs(&p,1,false,false,false,0,UINT32_MAX,false); tick_pair(&p);
    targeted_inputs(&p,1.25,false,false,false,0,UINT32_MAX,false); tick_pair(&p);
    targeted_inputs(&p,1.5,false,false,false,0,UINT32_MAX,false); tick_pair(&p);
    CHECK(inspect(&p,29).state.action_active && GDIAG(&p.a)->wait_draws==1);
    targeted_inputs(&p,1.75,false,false,false,0,0,false); tick_pair(&p);
    CHECK(inspect(&p,29).state.action_active && GDIAG(&p.a)->wait_draws==1);
    targeted_inputs(&p,2,false,true,false,0,0,false); tick_pair(&p);
    CHECK(!inspect(&p,29).state.action_active);
    abort_pair(&p);
    targeted_inputs(&p,2.25,false,false,false,0,0,false); tick_pair(&p);
    CHECK(inspect(&p,29).state.action_active && GDIAG(&p.a)->wait_draws==2);
    destroy_pair(&p);
    puts("targeted preemption, retained cooldown, exact timeout, backward clocks, wait payloads and reset: PASS");
}

/* The trace callback receives the separate compact handle and cannot reenter
 * lifecycle operations on the same busy object. */
static void reenter(const bt11p2d_instance_t* i,const breeze_trace_event_t* e,void* ctx)
{
    if(e->kind!=BREEZE_TRACE_TICK_BEGIN) return;
    bt11p2d_instance_t* instance=ctx;
    CHECK(instance==i);
    breeze_status_t status=BREEZE_SUCCESS;
    CHECK(bt11p2d_tick(instance,&status)==BREEZE_ERROR_BUSY && status==BREEZE_SUCCESS);
    CHECK(bt11p2d_abort(instance)==BREEZE_ERROR_BUSY);
    CHECK(bt11p3a_fini(instance)==BREEZE_ERROR_BUSY);
    CHECK(bt11p2d_set_trace(instance,NULL,NULL)==BREEZE_ERROR_BUSY);
    bt11p2d_destroy(instance); /* ignored while busy */
}
int main(void)
{
    CHECK(bt11p2d_create(NULL,NULL)==NULL);
    breeze_status_t status=BREEZE_SUCCESS;
    CHECK(bt11p2d_tick(NULL,&status)==BREEZE_ERROR_INVALID_ARGUMENT && status==BREEZE_SUCCESS);
    CHECK(bt11p2d_abort(NULL)==BREEZE_ERROR_INVALID_ARGUMENT);
    bt11p2d_destroy(NULL);
    breeze_tree_t* t=bt11p2b_create_tree();
    CHECK(t && bt11p2c_compatible(t));
    CHECK(bt11p2d_state_size()<breeze_tree_get_instance_memory_size(t));
    CHECK(bt11p2d_instance_size()==sizeof(breeze_instance_t)+sizeof(void*)+bt11p2d_state_size()-bt11p3e2b_cold_size());
    printf("layout: generic=%zu, compact=%zu, generic instance=%zu, compact instance=%zu, context=%zu\n",
        breeze_tree_get_instance_memory_size(t),bt11p2d_state_size(),breeze_instance_get_storage_size(t),bt11p2d_instance_size(),sizeof(guard_t));
    targeted(t);
    /* Interleaved independent agents, not one isolated pair at a time. */
    enum { PAIRS=32 };
    pair_t* pairs=calloc(PAIRS,sizeof(*pairs)); CHECK(pairs);
    const size_t stride=bt11p2d_instance_size();
    CHECK(stride%bt11p3a_alignment()==0);
    unsigned char* backing=malloc(PAIRS*stride); CHECK(backing);
    const size_t cs=bt11p3e2b_cold_size();
    unsigned char* cold=malloc(PAIRS*cs); CHECK(cold);
    CHECK(cs==48 && cs%bt11p3e2b_cold_alignment()==0);
    memset(cold,0xa5,PAIRS*cs);
    memset(backing,0xa5,PAIRS*stride);
    CHECK(!bt11p3e2b_init(t,&pairs[0].b,backing,stride-1,cold,cs));
    CHECK(!bt11p3e2b_init(t,&pairs[0].b,backing+1,stride,cold,cs));
    CHECK(!bt11p3e2b_init(NULL,&pairs[0].b,backing,stride,cold,cs));
    CHECK(!bt11p3e2b_init(t,NULL,backing,stride,cold,cs));
    CHECK(!bt11p3e2b_init(t,&pairs[0].b,NULL,stride,cold,cs));
    CHECK(!bt11p3e2b_init(t,&pairs[0].b,backing,stride,NULL,cs));
    CHECK(!bt11p3e2b_init(t,&pairs[0].b,backing,stride,cold,cs-1));
    CHECK(!bt11p3e2b_init(t,&pairs[0].b,backing,stride,cold+1,cs));
    CHECK(!bt11p3e2b_init(t,&pairs[0].b,backing,stride,backing,cs));
    for(size_t i=0;i<PAIRS*cs;++i) CHECK(cold[i]==0xa5);
    for(size_t i=0;i<PAIRS*stride;++i) CHECK(backing[i]==0xa5);
    for(size_t seed=0;seed<PAIRS;++seed) init_slot_pair(&pairs[seed],t,backing+seed*stride,cold+seed*cs);
    for(unsigned i=0;i<1024;++i) {
        for(unsigned k=0;k<PAIRS;++k) {
            unsigned seed=(k+i)%PAIRS;
            pair_t* p=&pairs[seed];
            inputs(&p->a,i,seed); inputs(&p->b,i,seed);
            tick_pair(p);
            if((i+seed)%89==87) abort_pair(p);
        }
    }
    for(size_t seed=0;seed<PAIRS;++seed) destroy_pair(&pairs[seed]);
    /* Reinitialize every released slot; stale trace and execution state must
     * not survive reuse. Check a fresh tick against the generic reference. */
    for(size_t seed=0;seed<PAIRS;++seed) {
        /* Before installing a new trace sink, exercise an external slot
         * whose old trace context is still alive and empty. */
        pair_t* p=&pairs[seed];
        CHECK(p->m.count==0);
        guard_t fresh={0};
#if BT11P3E3_LAYOUT != 0
        guard_diag_t diag={0}; guard_bind(&fresh,&diag);
#endif
        bt11p2d_instance_t* slot=bt11p3e2b_init(t,&fresh,backing+seed*stride,stride,cold+seed*cs,cs);
        CHECK(slot && bt11p2d_tick(slot,&status)==BREEZE_ERROR_NONE);
        CHECK(bt11p3a_fini(slot)==BREEZE_ERROR_NONE && !fresh.lifecycle_error);
        CHECK(p->m.count==0);
        init_slot_pair(p,t,backing+seed*stride,cold+seed*cs);
        tick_pair(p);
        destroy_pair(&pairs[seed]);
    }
    free(cold);
    free(backing);
    free(pairs);
    puts("32768 interleaved external-slot paired ticks + 32 paired reuse ticks and 32 detached-trace reuse ticks, state fields, active wait payloads, application counters, resets and trace ordering: PASS");
    if(breeze_trace_supported()) {
        guard_t guard={0};
#if BT11P3E3_LAYOUT != 0
        guard_diag_t diag={0}; guard_bind(&guard,&diag);
#endif
        bt11p2d_instance_t* instance=bt11p2d_create(t,&guard); CHECK(instance);
        CHECK(bt11p2d_set_trace(instance,reenter,instance)==BREEZE_ERROR_NONE);
        CHECK(bt11p2d_tick(instance,&status)==BREEZE_ERROR_NONE);
        CHECK(bt11p2d_set_trace(instance,NULL,NULL)==BREEZE_ERROR_NONE);
        bt11p2d_destroy(instance); CHECK(!guard.lifecycle_error);
        puts("busy trace reentry: PASS");
    }
    breeze_tree_destroy(t);
    return 0;
}
