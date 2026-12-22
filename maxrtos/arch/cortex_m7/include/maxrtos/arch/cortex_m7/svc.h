/**
 * @file svc.h
 * @brief SVC syscall gate for unprivileged partitions.
 *
 * Unprivileged code uses SVC to enter kernel services that require
 * privileged access. SVC handlers execute in privileged Handler mode.
 */

#ifndef MAXRTOS_ARCH_CORTEX_M7_SVC_H
#define MAXRTOS_ARCH_CORTEX_M7_SVC_H

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief SVC syscall numbers.
 *
 * MAXRTOS_SVC_COUNT is a sizing sentinel and is not a valid SVC number.
 * Add new SVC numbers before it.
 */
typedef enum
{
    MAXRTOS_SVC_YIELD = 0U,
    MAXRTOS_SVC_QUEUE_SEND,
    MAXRTOS_SVC_QUEUE_RECEIVE,
    MAXRTOS_SVC_QUEUE_COUNT,
    MAXRTOS_SVC_PERIODIC_WAIT,
    MAXRTOS_SVC_MUTEX_LOCK,
    MAXRTOS_SVC_MUTEX_UNLOCK,
    MAXRTOS_SVC_SEMAPHORE_WAIT,
    MAXRTOS_SVC_SEMAPHORE_SIGNAL,
    MAXRTOS_SVC_SEMAPHORE_STATUS,
    MAXRTOS_SVC_BUFFER_SEND,
    MAXRTOS_SVC_BUFFER_RECEIVE,
    MAXRTOS_SVC_BUFFER_STATUS,
    MAXRTOS_SVC_TIMED_WAIT,
    MAXRTOS_SVC_TIME_GET,
    MAXRTOS_SVC_SAMPLING_WRITE,
    MAXRTOS_SVC_SAMPLING_READ,
    MAXRTOS_SVC_IRQ_WAIT,

    MAXRTOS_SVC_COUNT
} maxrtos_svc_number_t;

/**
 * @brief Check that a process's exception frame is in its own stack.
 *
 * Called from SVC_Handler before the frame is touched. A caller whose frame is
 * not is treated as having faulted.
 */
bool maxrtos_arch_svc_frame_ok( uint32_t const * frame );

/**
 * @brief Dispatch an SVC request.
 *
 * Called from SVC_Handler in privileged Handler mode.
 *
 * @param[in,out] stacked_args
 *     Pointer to the caller's stacked r0-r3. stacked_args[0] may be
 *     updated with the syscall return value.
 *
 * @param[in] svc_number
 *     Immediate operand of the executed SVC instruction.
 */
void maxrtos_arch_svc_dispatch(
    uint32_t * stacked_args,
    uint8_t svc_number );

#endif /* MAXRTOS_ARCH_CORTEX_M7_SVC_H */
