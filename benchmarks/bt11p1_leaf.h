#ifndef BT11P1_LEAF_H
#define BT11P1_LEAF_H
#include <breeze.h>
typedef struct { unsigned phase; unsigned ticks; } ceiling_agent_t;
bool ceiling_condition(void*, const void*);
breeze_status_t ceiling_running(void*, const void*, void*);
breeze_condition_fn ceiling_callback(void);
#endif
