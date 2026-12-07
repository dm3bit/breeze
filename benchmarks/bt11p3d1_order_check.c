// SPDX-License-Identifier: MIT
#include "bt11p3d1_order.h"
#include <stdio.h>
int main(void)
{
    size_t sizes[]={1,2,15,16,17,63,64,65,257,1000};
    size_t blocks[]={1,2,16,32,64,128,256,512,1024};
    size_t cases=0;
    for(size_t i=0;i<sizeof(sizes)/sizeof(*sizes);++i) {
        size_t n=sizes[i];
        size_t* a=malloc(n*sizeof(*a)), *b=malloc(n*sizeof(*b));
        if(!a || !b) abort();
        for(size_t j=0;j<sizeof(blocks)/sizeof(*blocks);++j) {
            size_t k=blocks[j];
            for(traversal_t m=ORDER_SEQ;m<=ORDER_BOTH;++m) {
                if(!make_order(a,n,m,k)||!make_order(b,n,m,k)||!valid_order(a,n)||memcmp(a,b,n*sizeof(*a))) abort();
                if(m==ORDER_SEQ) for(size_t p=0;p<n;++p) if(a[p]!=p) abort();
                if(m>=ORDER_BLOCKS) {
                    size_t p=0;
                    while(p<n) {
                        size_t id=a[p]/k,start=id*k,len=n-start;
                        if(len>k) len=k;
                        if(len>n-p) abort();
                        for(size_t q=0;q<len;++q) {
                            if(a[p+q]/k!=id) abort();
                            if(m==ORDER_BLOCKS && a[p+q]!=start+q) abort();
                            if(m==ORDER_LOCAL && a[p+q]/k!=p/k) abort();
                        }
                        p+=len;
                    }
                }
                ++cases;
            }
        }
        free(a);free(b);
    }
    size_t bad[]={0,0}; if(valid_order(bad,2)) abort();
    bad[1]=2; if(valid_order(bad,2)) abort();
    printf("order cases: %zu PASS\n",cases);
    return 0;
}
