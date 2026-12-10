/**
 * @file target_result.h
 * @brief Verdict block shared between the test firmware and runner.py.
 *
 * The harness keeps one target_result_t, g_target_result, in RAM. runner.py
 * reads it over SWD while the target runs, so the layout must match
 * TARGET_RESULT_FORMAT in runner.py. The reason text is copied into the block
 * so that the runner does not have to chase a pointer into flash.
 */

#ifndef MAXRTOS_TARGET_RESULT_H
#define MAXRTOS_TARGET_RESULT_H

#include <stdint.h>

#define TARGET_MAGIC ( 0x48494C31UL ) /* "HIL1" */

#define TARGET_STATE_RUNNING ( 0UL )
#define TARGET_STATE_PASS    ( 1UL )
#define TARGET_STATE_FAIL    ( 2UL )

#define TARGET_REASON_SIZE ( 64U )

typedef struct
{
    uint32_t magic;   /* TARGET_MAGIC once the harness is up. */
    uint32_t state;   /* TARGET_STATE_*; written last, after reason. */
    uint32_t ticks;   /* Kernel ticks the harness has seen. */
    uint32_t tick_hz; /* Tick rate the harness programmed into SysTick. */
    char reason[ TARGET_REASON_SIZE ]; /* Failure text, NUL-terminated. */
} target_result_t;

extern volatile target_result_t g_target_result;

#endif /* MAXRTOS_TARGET_RESULT_H */
