/**
 * @file harness.h
 * @brief Harness for the QEMU tests.
 *
 * A test creates processes in emu_test_setup() and is judged every tick by
 * emu_test_poll(), in the SysTick handler. Processes report through EMU_RES,
 * a block every partition can write.
 */

#ifndef MAXRTOS_EMU_HARNESS_H
#define MAXRTOS_EMU_HARNESS_H

#include <stdint.h>

#include "maxrtos_config.h"
#include "maxrtos/queue_port.h"
#include "maxrtos/scheduler.h"
#include "maxrtos/timing.h"

#define EMU_RUNNING ( 0 )
#define EMU_PASS    ( 1 )
#define EMU_FAIL    ( -1 )

#define EMU_TICKS( n ) ( ( maxrtos_time_t ) ( n ) * TICK_PERIOD_NS )

#define EMU_TICK_LIMIT ( 1000UL )

/* MPU region 5 in module*.json. */
#ifndef EMU_RESULTS_BASE
#define EMU_RESULTS_BASE ( 0x200C0000UL )
#endif
#define EMU_RESULTS_SIZE ( 2048U )

#define EMU_RES ( ( volatile uint32_t * ) EMU_RESULTS_BASE )

/* Kernel memory that unprivileged code may not write. */
extern volatile uint32_t g_emu_kernel_word;
#define EMU_KERNEL_ADDRESS ( &g_emu_kernel_word )

/** Optional: runs before the kernel initializes. */
extern void emu_test_early( void ) __attribute__( ( weak ) );

void emu_test_setup( void );

/** @return EMU_RUNNING, EMU_PASS, or EMU_FAIL with emu_fail_reason set. */
int emu_test_poll( uint32_t tick );

extern char const * emu_fail_reason;

/** End the test from where the poll cannot run. Does not return. */
void emu_finish( int verdict );

/** Fail with a message: use as `return EMU_FAILED( "why" );`. */
#define EMU_FAILED( why_ ) ( emu_fail_reason = ( why_ ), EMU_FAIL )

#define EMU_CREATE( proc_, partition_, entry_ )                                \
    do                                                                         \
    {                                                                          \
        maxrtos_process_id_t id_;                                              \
        if( maxrtos_process_create(                                            \
                maxrtos_stack_##proc_,                                         \
                PROCESS_STACK_SIZE_##proc_,                                    \
                ( partition_ ),                                                \
                PROCESS_PRIORITY_##proc_,                                      \
                ( entry_ ),                                                    \
                NULL,                                                          \
                &id_ ) != MAXRTOS_OK )                                         \
        {                                                                      \
            emu_fail_reason = "process create failed";                         \
            for( ;; )                                                          \
            {                                                                  \
            }                                                                  \
        }                                                                      \
    } while( 0 )

#endif /* MAXRTOS_EMU_HARNESS_H */
