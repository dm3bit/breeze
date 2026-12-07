// SPDX-License-Identifier: MIT
#ifndef BT11P3D1_ORDER_H
#define BT11P3D1_ORDER_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef enum { ORDER_SEQ, ORDER_GLOBAL, ORDER_BLOCKS, ORDER_LOCAL, ORDER_BOTH } traversal_t;
static inline void shuffle_range(size_t* a, size_t n, uint32_t* seed)
{
    for (size_t i=n; i>1; --i) {
        *seed ^= *seed<<13; *seed ^= *seed>>17; *seed ^= *seed<<5;
        size_t j=(size_t)*seed%i, t=a[i-1]; a[i-1]=a[j]; a[j]=t;
    }
}
static inline bool make_order(size_t* a,size_t n,traversal_t mode,size_t block)
{
    if (!a || !n || !block || n>SIZE_MAX/sizeof(*a) || mode<ORDER_SEQ || mode>ORDER_BOTH) return false;
    uint32_t seed=UINT32_C(0x9e3779b9);
    if (mode==ORDER_SEQ || mode==ORDER_GLOBAL) {
        for(size_t i=0;i<n;++i) a[i]=i;
        if(mode==ORDER_GLOBAL) shuffle_range(a,n,&seed);
        return true;
    }
    size_t nb=1+(n-1)/block;
    size_t* blocks=malloc(nb*sizeof(*blocks));
    if(!blocks) return false;
    for(size_t i=0;i<nb;++i) blocks[i]=i;
    if(mode==ORDER_BLOCKS || mode==ORDER_BOTH) shuffle_range(blocks,nb,&seed);
    size_t pos=0;
    for(size_t i=0;i<nb;++i) {
        size_t start=blocks[i]*block, len=n-start;
        if(len>block) len=block;
        for(size_t j=0;j<len;++j) a[pos+j]=start+j;
        if(mode==ORDER_LOCAL || mode==ORDER_BOTH) shuffle_range(a+pos,len,&seed);
        pos+=len;
    }
    free(blocks);
    return pos==n;
}
static inline bool valid_order(const size_t* a,size_t n)
{
    if(!a || !n) return false;
    bool* seen=calloc(n,sizeof(*seen));
    if(!seen) return false;
    bool ok=true;
    for(size_t i=0;i<n;++i) {
        if(a[i]>=n || seen[a[i]]) {ok=false; break;}
        seen[a[i]]=true;
    }
    free(seen); return ok;
}
#endif
