/* SPDX-License-Identifier: MIT */
#ifndef BT11P3E1_PROFILE_H
#define BT11P3E1_PROFILE_H
#include <stddef.h>
#include <stdint.h>
typedef struct { const char* name; unsigned region; size_t offset,size; } profile_field_t;
extern const profile_field_t profile_fields[];
extern const size_t profile_field_count;
void profile_access(const void*, uint64_t, int);
void profile_begin(const void*,const void*,unsigned);
void profile_phase(unsigned);
void profile_end(void);
void profile_cancel_enter(void);
void profile_cancel_leave(void);
void profile_report(void);
#endif
