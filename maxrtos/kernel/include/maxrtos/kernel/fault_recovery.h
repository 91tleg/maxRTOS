/**
 * @file fault_recovery.h
 * @brief Health-monitor fault recovery interface.
 *
 * Architecture-independent: on a restart the caller initializes the stack.
 */

#ifndef MAXRTOS_KERNEL_FAULT_RECOVERY_H
#define MAXRTOS_KERNEL_FAULT_RECOVERY_H

#include "maxrtos/status.h"
#include "maxrtos/types.h"
#include "maxrtos/kernel/process.h"
#include "maxrtos/kernel/partition.h"
#include "maxrtos/kernel/health_monitor.h"

/**
 * @brief Enact the health-monitor recovery action for a fault.
 *
 * @param[in] hm
 *     Health-monitor policy.
 *
 * @param[in,out] table
 *     Partition table.
 *
 * @param[in] faulting_process_id
 *     Process the fault is attributed to.
 *
 * @param[in] fault_type
 *     Selects the action.
 *
 * @param[out] out_action
 *     Receives the action taken.
 *
 * @return
 *     MAXRTOS_OK on success.
 *     MAXRTOS_ERR_INVALID_ARG on a NULL argument.
 *     MAXRTOS_ERR_INVALID_ID if faulting_process_id is not a process.
 *
 * @note
 *     A restart leaves an aperiodic process READY, and a periodic one BLOCKED
 *     until its next release. The caller initializes its stack.
 *
 * @note
 *     A halt takes the partition's blocked processes off their wait lists, so
 *     a blocked send is dropped and a later message stays queued.
 */
maxrtos_status_t maxrtos_fault_recovery_handle(
    maxrtos_health_monitor_t const * hm,
    maxrtos_partition_table_t * table,
    maxrtos_process_id_t faulting_process_id,
    maxrtos_fault_type_t fault_type,
    maxrtos_hm_action_t * out_action );

#endif /* MAXRTOS_KERNEL_FAULT_RECOVERY_H */
