// SPDX-License-Identifier: MIT
#include "bt11p5_4_dynamic.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%d: %s\n", __LINE__, #x); exit(1); } } while (0)
static const uint32_t periods[] = {1,2,6,30};
static uint32_t rng = 42;
static uint32_t next(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static void verify_membership(const bt54_dynamic_t* s, const bt51_slot_t* slots)
{
    size_t counts[39] = {0};
    for (size_t i=0;i<s->count;++i) {
        unsigned b=0;
        for (unsigned g=0;periods[g]!=slots[i].period;++g) b+=periods[g];
        b+=slots[i].phase;
        CHECK(s->membership[i]==b);
        ++counts[b];
        for (unsigned j=0;j<39;++j)
            CHECK(((s->bits[j*s->words+i/64]>>(i%64))&1u)==(j==b));
    }
    CHECK(!memcmp(counts,s->populations,sizeof counts));
}
int main(void)
{
    bt51_slot_t slots[257]; size_t a[257], b[257], cases=0;
    for (size_t n=0;n<=257;++n) {
        for (size_t i=0;i<n;++i) { uint32_t p=periods[next()%4]; slots[i]=(bt51_slot_t){p,next()%p}; }
        bt54_dynamic_t s={0}; bt51_schedule_t ref;
        CHECK(bt54_init(&s,slots,n)); CHECK(bt51_init(&ref,slots,n));
        uint64_t frame=0;
        for (unsigned step=0;step<120;++step) {
            for (unsigned m=0;n && m<8;++m) {
                size_t i=next()%n; uint32_t p=periods[next()%4], q=next()%p;
                if (m%2) {
                    if (slots[i].period==p) q=slots[i].phase;
                    else { size_t counts[30]={0}; for(size_t j=0;j<n;++j) if(slots[j].period==p) ++counts[slots[j].phase]; q=0; for(uint32_t j=1;j<p;++j) if(counts[j]<counts[q]) q=j; }
                    CHECK(bt54_set_period(&s,i,p));
                } else CHECK(bt54_set(&s,i,(bt51_slot_t){p,q}));
                slots[i]=(bt51_slot_t){p,q};
            }
            verify_membership(&s,slots);
            frame += step%7==0 ? 31 : step%5==0 ? 5 : 1;
            size_t na=0,nb=0;
            CHECK(bt54_collect(&s,frame,a,n,&na)); CHECK(bt51_collect(&ref,frame,b,n,&nb));
            CHECK(na==nb && !memcmp(a,b,na*sizeof(*a))); ++cases;
            size_t sentinel=123; CHECK(!bt54_collect(&s,frame,a,n,&sentinel)); CHECK(sentinel==123);
            CHECK(!bt54_set(&s,n,(bt51_slot_t){1,0})); CHECK(!bt54_set(&s,0,(bt51_slot_t){7,0}));
            if(n) { CHECK(!bt54_collect(&s,frame+1,a,n-1,&sentinel)); CHECK(sentinel==123); CHECK(!bt54_set(&s,0,(bt51_slot_t){2,2})); }
            CHECK(s.last_frame==frame); verify_membership(&s,slots);
        }
        size_t na=0,nb=0; CHECK(bt54_collect(&s,UINT64_MAX,a,n,&na)); CHECK(bt51_collect(&ref,UINT64_MAX,b,n,&nb)); CHECK(na==nb && !memcmp(a,b,na*sizeof(*a)));
        CHECK(!bt54_set_period(&s,0,1)); CHECK(!bt54_set(&s,0,(bt51_slot_t){1,0}));
        bt54_destroy(&s); bt54_destroy(&s);
    }
    bt54_dynamic_t s={0}; CHECK(!bt54_init(&s,NULL,1)); slots[0]=(bt51_slot_t){0,0}; CHECK(!bt54_init(&s,slots,1));
    CHECK(bt54_init(&s,NULL,0)); size_t n=123; CHECK(bt54_collect(&s,0,NULL,0,&n)&&n==0); bt54_destroy(&s);
    /* A migration replaces the old schedule, not its outstanding deadlines. */
    slots[0]=(bt51_slot_t){1,0};
    CHECK(bt54_init(&s,slots,1));
    CHECK(bt54_collect(&s,0,a,1,&n)&&n==1);
    CHECK(bt54_set(&s,0,(bt51_slot_t){30,20}));
    CHECK(bt54_collect(&s,10,a,1,&n)&&n==0);
    CHECK(bt54_collect(&s,20,a,1,&n)&&n==1);
    CHECK(bt54_set(&s,0,(bt51_slot_t){2,0}));
    CHECK(bt54_collect(&s,21,a,1,&n)&&n==0);
    CHECK(bt54_collect(&s,22,a,1,&n)&&n==1);
    a[0]=999; n=123;
    CHECK(!bt54_collect(&s,21,a,1,&n)&&a[0]==999&&n==123);
    CHECK(bt54_collect(&s,UINT64_MAX-1,a,1,&n)&&n==1);
    CHECK(bt54_collect(&s,UINT64_MAX,a,1,&n)&&n==0);
    bt54_destroy(&s);
    printf("BT11P.5.4: %zu differential collections and membership/boundary checks PASS\n",cases);
}
