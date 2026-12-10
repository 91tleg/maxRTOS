/**
 * @file fault_handlers.h
 * @brief Cortex-M7 fault handling.
 */

#ifndef MAXRTOS_ARCH_CORTEX_M7_FAULT_HANDLERS_H
#define MAXRTOS_ARCH_CORTEX_M7_FAULT_HANDLERS_H

#include <stdint.h>

#include "maxrtos/kernel/health_monitor.h"
#include "maxrtos/kernel/partition.h"
#include "maxrtos/kernel/process.h"

/**
 * @brief Called when the kernel cannot continue. Must not return.
 *
 * The default halts. It is weak: override it to log and reset. It runs in the
 * fault exception, so it must not block.
 */
void maxrtos_arch_fatal( void );

/**
 * @brief Enable the fault exceptions and divide-by-zero trapping, before the
 *        scheduler starts.
 */
void maxrtos_arch_fault_handlers_init( void );

/** @brief The last fault, for a debugger. mmfar is 0 if not valid. */
typedef struct
{
    uint32_t cfsr;
    uint32_t hfsr;
    uint32_t mmfar;
    uint32_t bfar;
    uint32_t count; /* faults taken since reset */
} maxrtos_arch_fault_info_t;

extern volatile maxrtos_arch_fault_info_t g_maxrtos_arch_last_fault;

/** @brief Set the health monitor. The pointer is kept. */
void maxrtos_arch_set_health_monitor( maxrtos_health_monitor_t const * hm );

/** @brief Set the partition table. The pointer is kept. */
void maxrtos_arch_set_partition_table( maxrtos_partition_table_t * table );

maxrtos_partition_table_t * maxrtos_arch_get_partition_table( void );

/**
 * @brief Recover from a fault of the running process.
 *
 * Any context switch happens after the exception returns.
 */
void maxrtos_arch_handle_fault( maxrtos_fault_type_t fault_type );

/**
 * @brief Like maxrtos_arch_handle_fault(), for a process that need not be
 *        running, such as one that missed a deadline.
 */
void maxrtos_arch_handle_process_fault(
    maxrtos_process_control_block_t * faulting_pcb,
    maxrtos_fault_type_t fault_type );

void MemManage_Handler( void );
void BusFault_Handler( void );
void UsageFault_Handler( void );
void HardFault_Handler( void );

#endif /* MAXRTOS_ARCH_CORTEX_M7_FAULT_HANDLERS_H */
