/* SPDX-License-Identifier: MIT */
#include "bt11p3e1_profile.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <inttypes.h>
#include <string.h>
#define MAX_FIELDS 128
#define PHASES 4
#define MAX_BYTES 512
static uintptr_t bases[2];
static int map[2][MAX_BYTES];
static size_t sizes[2];
static bool enabled,initialized;
static unsigned phase,depth;
static uint64_t visits[PHASES], reads[PHASES][MAX_FIELDS],writes[PHASES][MAX_FIELDS], touched[PHASES][MAX_FIELDS];
static bool seen[PHASES][MAX_FIELDS];
static uint64_t all_ticks[MAX_FIELDS], tick_count;
/* Groups overlap intentionally: the union, not the sum of field-touch rates,
 * answers whether an agent evaluation actually needs a storage region. */
static const char* const group_names[]={"header","cursors","action_flags","timer_flags","wait_payloads","decorator_timestamps","all_timing_payloads","application_inputs","action_diagnostics","random_diagnostics","application_diagnostics"};
#define GROUPS (sizeof(group_names)/sizeof(*group_names))
static bool member[GROUPS][MAX_FIELDS];
static size_t group_bytes[GROUPS];
static uint64_t group_touched[PHASES+1][GROUPS];
static bool prefix(const char* s,const char* p) { return strncmp(s,p,strlen(p))==0; }
static void group_add(size_t g,size_t f) { member[g][f]=true; group_bytes[g]+=profile_fields[f].size; }
static void groups_init(void) {
 for(size_t f=0;f<profile_field_count;++f) {
  const char* n=profile_fields[f].name;
  if(prefix(n,"header.")) group_add(0,f);
  if(prefix(n,"state.cursor.")) group_add(1,f);
  if(prefix(n,"state.action.")) group_add(2,f);
  if(prefix(n,"state.timeout_active.")||prefix(n,"state.cooldown_")) group_add(3,f);
  if(prefix(n,"state.wait.")) { group_add(4,f);group_add(6,f); }
  if(prefix(n,"state.timer.")) { group_add(5,f);group_add(6,f); }
  if(!strcmp(n,"context.time")||!strcmp(n,"context.critical")||!strcmp(n,"context.visible")||!strcmp(n,"context.remembered")||!strcmp(n,"context.blocked")||!strcmp(n,"context.animation_done")||!strcmp(n,"context.chance_sample")||!strcmp(n,"context.wait_sample")) group_add(7,f);
  if(prefix(n,"context.enters[")||prefix(n,"context.ticks[")||prefix(n,"context.exits[")||prefix(n,"context.aborts[")||prefix(n,"context.active[")) {group_add(8,f);group_add(10,f);}
  if(!strcmp(n,"context.chance_draws")||!strcmp(n,"context.wait_draws")) {group_add(9,f);group_add(10,f);}
  if(!strcmp(n,"context.lifecycle_error")) group_add(10,f);
 }
}
static void init(void) {
 if(profile_field_count>MAX_FIELDS) abort();
 for(unsigned r=0;r<2;++r) for(size_t i=0;i<MAX_BYTES;++i) map[r][i]=-1;
 for(size_t f=0;f<profile_field_count;++f) {
  const profile_field_t* p=&profile_fields[f];
  if(p->region>=2 || p->offset+p->size>MAX_BYTES) abort();
  for(size_t i=p->offset;i<p->offset+p->size;++i) { if(map[p->region][i]!=-1) abort(); map[p->region][i]=(int)f; }
  if(sizes[p->region]<p->offset+p->size) sizes[p->region]=p->offset+p->size;
 }
 groups_init();
 initialized=true;
}
void profile_begin(const void* instance,const void* context,unsigned p) {
 if(enabled || p>=PHASES) abort();
 if(!initialized) init();
 bases[0]=(uintptr_t)instance; bases[1]=(uintptr_t)context;
 for(unsigned q=0;q<PHASES;++q) for(size_t f=0;f<profile_field_count;++f) seen[q][f]=false;
 phase=p; depth=0; enabled=true;
}
void profile_phase(unsigned p) { if(p>=PHASES) abort(); phase=p; }
void profile_cancel_enter(void) { if(enabled) ++depth; }
void profile_cancel_leave(void) { if(enabled) {if(!depth) abort(); --depth;} }
void profile_access(const void* ptr,uint64_t length,int write) {
 if(!enabled || !length) return;
 uintptr_t address=(uintptr_t)ptr;
 unsigned p=phase==3?3:depth?2:phase;
 for(unsigned r=0;r<2;++r) {
  if(address<bases[r] || address-bases[r]>=sizes[r]) continue;
  size_t start=(size_t)(address-bases[r]);
  size_t end=length>sizes[r]-start?sizes[r]:start+(size_t)length;
  int last=-1;
  for(size_t i=start;i<end;++i) { int f=map[r][i]; if(f<0 || f==last) continue; last=f;
   if(write) ++writes[p][f]; else ++reads[p][f]; seen[p][f]=true;
  }
 }
}
void profile_end(void) {
 if(!enabled || depth) abort();
 if(phase==3) ++visits[3]; else {++tick_count; ++visits[0]; ++visits[1]; ++visits[2];}
 for(size_t f=0;f<profile_field_count;++f) {
  for(unsigned p=0;p<PHASES;++p) if(seen[p][f]) ++touched[p][f];
  if(phase!=3 && (seen[0][f]||seen[1][f]||seen[2][f])) ++all_ticks[f];
 }
 for(size_t g=0;g<GROUPS;++g) {
  bool any_tick=false;
  for(unsigned p=0;p<PHASES;++p) {
   bool any=false;
   for(size_t f=0;f<profile_field_count;++f) if(member[g][f] && seen[p][f]) {any=true;break;}
   if(any) {++group_touched[p][g];if(p!=3) any_tick=true;}
  }
  if(phase!=3 && any_tick) ++group_touched[PHASES][g];
 }
 enabled=false;
}
void profile_report(void) {
 puts("field,region,offset,size,phase,visits,reads,writes,touched_visits");
 const char* labels[]={"input","tick","cancel","finalize","all_tick"};
 for(size_t f=0;f<profile_field_count;++f) {const profile_field_t* x=&profile_fields[f];
  for(unsigned p=0;p<PHASES;++p) printf("%s,%u,%zu,%zu,%s,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 "\n",x->name,x->region,x->offset,x->size,labels[p],visits[p],reads[p][f],writes[p][f],touched[p][f]);
  printf("%s,%u,%zu,%zu,all_tick,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 "\n",x->name,x->region,x->offset,x->size,tick_count,reads[0][f]+reads[1][f]+reads[2][f],writes[0][f]+writes[1][f]+writes[2][f],all_ticks[f]);
 }
 puts("group,bytes,phase,visits,reads,writes,touched_visits");
 for(size_t g=0;g<GROUPS;++g) for(unsigned p=0;p<=PHASES;++p) {
  uint64_t r=0,w=0;
  for(size_t f=0;f<profile_field_count;++f) if(member[g][f]) {
   if(p==PHASES) {for(unsigned q=0;q<3;++q) {r+=reads[q][f];w+=writes[q][f];}}
   else {r+=reads[p][f];w+=writes[p][f];}
  }
  printf("%s,%zu,%s,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 "\n",group_names[g],group_bytes[g],labels[p],p==PHASES?tick_count:visits[p],r,w,group_touched[p][g]);
 }
}
