#ifndef SIM_H
#define SIM_H
#include "app.h"
#include "stm32f407xx.h"
#include <setjmp.h>
extern jmp_buf halt_env;
extern unsigned isr_calls, yields, wake_yields, takes, waits, boosts;
void sim_run(unsigned until);
void sim_freeze(unsigned id);
void sim_stop(void);
void sim_preempt_snapshot(void (*isr)(void));
enum { SNAPSHOT_MUTEX, TX_MUTEX, SPI_MUTEX };
void sim_hold(unsigned id, bool hold);
unsigned sim_depth(unsigned index);
#endif
