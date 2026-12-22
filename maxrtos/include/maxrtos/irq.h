/**
 * @file irq.h
 * @brief Public interrupt interface, for drivers.
 */

#ifndef MAXRTOS_IRQ_H
#define MAXRTOS_IRQ_H

#include "maxrtos/status.h"
#include "maxrtos/types.h"

/**
 * @brief Enable an interrupt and wait for it.
 *
 * The line must belong to the caller's partition. It is enabled only during
 * the partition's slots, and is
 * disabled again when it fires. So serve the device, clear its interrupt
 * flag, and only then call this again. An interrupt that arrives outside the
 * slot is taken in the next one; several of them count as one.
 *
 * @param irq      Interrupt (NVIC) number.
 * @param timeout  Nanoseconds to wait: 0 only enables the line and returns,
 *                 MAXRTOS_TIMEOUT_INFINITE waits without limit. After a
 *                 timeout the line stays enabled, and the next call returns
 *                 at once if it has fired.
 *
 * @return MAXRTOS_OK if the interrupt fired.
 * @return MAXRTOS_ERR_TIMEOUT if it did not fire in time.
 * @return MAXRTOS_ERR_INVALID_ID if the caller's partition does not own it.
 * @return MAXRTOS_ERR_INVALID_STATE if another process is waiting for it.
 */
maxrtos_status_t maxrtos_irq_wait(
    maxrtos_irq_t irq,
    maxrtos_time_t timeout );

#endif /* MAXRTOS_IRQ_H */
