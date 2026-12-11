/**
 * @file health_monitor.h
 * @brief Which recovery action each partition takes for each fault.
 *
 * It only picks the action. Carrying it out is the job of fault_recovery.
 */

#ifndef MAXRTOS_KERNEL_HEALTH_MONITOR_H
#define MAXRTOS_KERNEL_HEALTH_MONITOR_H

#include "maxrtos/status.h"
#include "maxrtos/config.h"
#include "maxrtos/types.h"

/** @brief Fault classes. MAXRTOS_FAULT_COUNT only sizes the policy table. */
typedef enum
{
    MAXRTOS_FAULT_MEMORY_ACCESS = 0U,
    MAXRTOS_FAULT_BUS_ERROR,
    MAXRTOS_FAULT_ILLEGAL_INSTRUCTION,
    MAXRTOS_FAULT_DIVIDE_BY_ZERO,
    MAXRTOS_FAULT_DEADLINE_EXCEEDED,

    MAXRTOS_FAULT_COUNT,
} maxrtos_fault_type_t;

/** @brief Recovery actions. MAXRTOS_HM_ACTION_COUNT only sizes tables. */
typedef enum
{
    MAXRTOS_HM_ACTION_IGNORE = 0U,

    /* Reset the process to its initial state and requeue it. */
    MAXRTOS_HM_ACTION_RESTART_PROCESS,

    /* Reject dispatch in the partition until it is no longer halted. */
    MAXRTOS_HM_ACTION_HALT_PARTITION,

    MAXRTOS_HM_ACTION_COUNT,
} maxrtos_hm_action_t;

/** @brief policy[p][f] is the action for fault f in partition p. */
typedef struct maxrtos_health_monitor_s
{
    maxrtos_hm_action_t policy[ MAXRTOS_MAX_PARTITIONS ][ MAXRTOS_FAULT_COUNT ];
} maxrtos_health_monitor_t;

/**
 * @brief Set every entry to MAXRTOS_HM_ACTION_HALT_PARTITION.
 *
 * @return MAXRTOS_OK, or MAXRTOS_ERR_INVALID_ARG if hm is NULL.
 */
maxrtos_status_t maxrtos_hm_init( maxrtos_health_monitor_t * hm );

/**
 * @brief Set the action for a fault in a partition.
 *
 * @return MAXRTOS_OK, or MAXRTOS_ERR_INVALID_ARG for a NULL hm or a value
 *         out of range.
 */
maxrtos_status_t maxrtos_hm_set_policy(
    maxrtos_health_monitor_t * hm,
    maxrtos_partition_id_t partition_id,
    maxrtos_fault_type_t fault_type,
    maxrtos_hm_action_t action );

/**
 * @brief Get the action for a fault in a partition.
 *
 * @p out_action is left alone on failure.
 *
 * @return MAXRTOS_OK, or MAXRTOS_ERR_INVALID_ARG for a NULL argument or a
 *         value out of range.
 */
maxrtos_status_t maxrtos_hm_get_policy(
    maxrtos_health_monitor_t const * hm,
    maxrtos_partition_id_t partition_id,
    maxrtos_fault_type_t fault_type,
    maxrtos_hm_action_t * out_action );

#endif /* MAXRTOS_KERNEL_HEALTH_MONITOR_H */
