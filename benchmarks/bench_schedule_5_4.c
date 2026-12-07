// SPDX-License-Identifier: MIT
#include "bt11p5_4_dynamic.h"
#include "bt11p5_2_schedule.h"
#include "bt11p5_3_phase.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%d: %s\n",__LINE__,#x); exit(1); } } while (0)
static uint64_t now(void) { struct timespec t; CHECK(!clock_gettime(CLOCK_MONOTONIC,&t)); return (uint64_t)t.tv_sec*UINT64_C(1000000000)+(uint64_t)t.tv_nsec; }
static uint32_t rng=42;
static uint32_t next(void) { rng^=rng<<13; rng^=rng>>17; rng^=rng<<5; return rng; }
typedef struct { size_t agent; bt51_slot_t slot; } request_t;
int main(int argc,char** argv)
{
    CHECK(argc==6); size_t n=strtoul(argv[1],NULL,10), requests=strtoul(argv[2],NULL,10), frames=strtoul(argv[3],NULL,10), warmup=strtoul(argv[4],NULL,10);
    CHECK(n && n<=1000000 && requests<=n && frames && frames<=10000 && warmup<=10000);
    bool bitmap=!strcmp(argv[5],"bitmap"), rebuild=!strcmp(argv[5],"rebuild"); CHECK(bitmap||rebuild||!strcmp(argv[5],"scan"));
    bt51_slot_t* slots=malloc(n*sizeof(*slots)); size_t* due=malloc(n*sizeof(*due)); request_t* req=malloc((requests?requests:1)*sizeof(*req)); CHECK(slots&&due&&req);
    CHECK(bt53_assign(slots,n,"mixed","balanced_ordinal",42));
    bt54_dynamic_t dyn={0}; bt52_schedule_t grouped={0}; bt51_schedule_t scan={0};
    uint64_t start=now();
    if(bitmap) CHECK(bt54_init(&dyn,slots,n)); else if(rebuild) CHECK(bt52_init(&grouped,slots,n)); else CHECK(bt51_init(&scan,slots,n));
    uint64_t construction=now()-start;
    size_t bytes=bitmap?sizeof dyn+39*dyn.words*sizeof(uint64_t)+n:rebuild?sizeof grouped+ n*sizeof(*slots)+n*sizeof(*grouped.indices)+grouped.group_count*sizeof(*grouped.groups)+grouped.bucket_count*(sizeof(*grouped.buckets)+sizeof(*grouped.heap)):sizeof scan+n*sizeof(*slots);
    printf("%" PRIu64 ",%zu,%zu\n",construction,bytes,n*sizeof(*due));
    static const uint32_t periods[]={1,2,6,30};
    for(size_t step=0;step<frames+warmup;++step) {
        for(size_t j=0;j<requests;++j) { size_t i=next()%n; uint32_t p=periods[next()%4]; req[j]=(request_t){i,{p,next()%p}}; }
        start=now();
        for(size_t j=0;j<requests;++j) { if(bitmap) CHECK(bt54_set(&dyn,req[j].agent,req[j].slot)); else slots[req[j].agent]=req[j].slot; }
        if(rebuild && requests) { uint64_t last=grouped.last_frame; bool started=grouped.started; bt52_destroy(&grouped); CHECK(bt52_init(&grouped,slots,n)); grouped.last_frame=last; grouped.started=started; }
        uint64_t migration=now()-start; size_t written=0; start=now();
        if(bitmap) CHECK(bt54_collect(&dyn,step,due,n,&written)); else if(rebuild) CHECK(bt52_collect(&grouped,step,due,n,&written,BT52_ORDERED_SMALL)); else CHECK(bt51_collect(&scan,step,due,n,&written));
        uint64_t collection=now()-start, hash=UINT64_C(14695981039346656037);
        for(size_t i=0;i<written;++i) { CHECK(due[i]<n && (!i||due[i]>due[i-1])); hash=(hash^due[i])*UINT64_C(1099511628211); }
        printf("%zu,%" PRIu64 ",%" PRIu64 ",%zu,%" PRIu64 "\n",step,migration,collection,written,hash);
    }
    bt54_destroy(&dyn); bt52_destroy(&grouped); free(req); free(due); free(slots);
}
