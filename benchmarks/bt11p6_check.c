// SPDX-License-Identifier: MIT
#include "bt11p6_wake.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%d: %s\n",__LINE__,#x); exit(1); } } while (0)
static uint32_t rng=42;
static uint32_t next(void) { rng^=rng<<13; rng^=rng>>17; rng^=rng<<5; return rng; }
int main(void)
{
    const uint32_t periods[]={1,2,6,30};
    size_t cases=0;
    for(size_t n=0;n<=257;++n) {
        bt51_slot_t slots[257]; bool awake[257], request[257]={0};
        size_t due[257], expected[257], actual=0;
        for(size_t i=0;i<n;++i) { uint32_t p=periods[next()%4]; slots[i]=(bt51_slot_t){p,next()%p}; awake[i]=true; }
        bt6_wake_t s={0};
        CHECK(bt6_init(&s,slots,n));
        uint64_t frame=0, last=0;
        for(unsigned step=0;step<120;++step) {
            for(unsigned j=0;n && j<12;++j) {
                size_t i=next()%n; uint32_t p=periods[next()%4];
                switch(next()%3) {
                case 0: awake[i]=!awake[i]; CHECK(bt6_set_awake(&s,i,awake[i])); break;
                case 1: request[i]=true; CHECK(bt6_request(&s,i)); CHECK(bt6_request(&s,i)); break;
                default: slots[i]=(bt51_slot_t){p,next()%p}; CHECK(bt6_set(&s,i,slots[i])); break;
                }
            }
            frame+=step%7==0?31:1;
            size_t out=0;
            for(size_t i=0;i<n;++i) {
                bool periodic=false;
                for(uint64_t f=step?last+1:0;f<=frame;++f)
                    if(f%slots[i].period==slots[i].phase) periodic=true;
                if(request[i] || (awake[i] && periodic)) expected[out++]=i;
            }
            size_t sentinel=999; due[0]=777;
            if(n) { CHECK(!bt6_collect(&s,frame,due,n-1,&sentinel)); CHECK(sentinel==999 && due[0]==777); }
            CHECK(bt6_collect(&s,frame,due,n,&actual)); CHECK(actual==out && !memcmp(due,expected,out*sizeof(*due)));
            for(size_t i=0;i<n;++i) { request[i]=false; CHECK(((s.awake[i/64]>>(i%64))&1u)==awake[i]); CHECK(!s.requested[i/64]); }
            CHECK(!bt6_collect(&s,frame,due,n,&sentinel)); CHECK(sentinel==999); ++cases; last=frame;
        }
        size_t terminal=0;
        for(size_t i=0;i<n;++i) if(awake[i]) expected[terminal++]=i;
        CHECK(bt6_collect(&s,UINT64_MAX,due,n,&actual));
        CHECK(actual==terminal && !memcmp(due,expected,terminal*sizeof(*due)));
        CHECK(!bt6_request(&s,0)); CHECK(!bt6_set_awake(&s,0,true)); CHECK(!bt6_set(&s,0,(bt51_slot_t){1,0}));
        bt6_destroy(&s);
    }
    bt6_wake_t s={0}; bt51_slot_t slot={30,0}; size_t due[1], n;
    CHECK(bt6_init(&s,&slot,1)); CHECK(bt6_set_awake(&s,0,false));
    CHECK(bt6_collect(&s,0,due,1,&n)&&n==0);
    CHECK(bt6_request(&s,0)); CHECK(bt6_request(&s,0)); CHECK(bt6_set_awake(&s,0,false));
    CHECK(bt6_collect(&s,1,due,1,&n)&&n==1&&due[0]==0);
    CHECK(bt6_collect(&s,30,due,1,&n)&&n==0);
    CHECK(bt6_set_awake(&s,0,true)); CHECK(bt6_collect(&s,31,due,1,&n)&&n==0);
    CHECK(bt6_request(&s,0)); CHECK(bt6_collect(&s,60,due,1,&n)&&n==1);
    CHECK(!bt6_request(&s,1)); CHECK(!bt6_set_awake(&s,1,true)); CHECK(!bt6_set(&s,0,(bt51_slot_t){7,0}));
    bt6_destroy(&s);
    printf("BT11P.6: %zu differential collections and boundary checks PASS\n",cases);
}
