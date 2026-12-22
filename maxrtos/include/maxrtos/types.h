/**
 * @file types.h
 * @brief Common MAXRTOS type definitions and sentinel values.
 */

#ifndef MAXRTOS_TYPES_H
#define MAXRTOS_TYPES_H

#include <stdint.h>

/* A duration in ticks, as used by the frame schedule. */
typedef uint32_t maxrtos_tick_t;

/* Nanoseconds: a duration, or the time since the scheduler started. */
typedef int64_t maxrtos_time_t;

#define MAXRTOS_US( n ) ( ( maxrtos_time_t ) ( n ) * INT64_C( 1000 ) )
#define MAXRTOS_MS( n ) ( ( maxrtos_time_t ) ( n ) * INT64_C( 1000000 ) )
#define MAXRTOS_SECONDS( n )                                                   \
    ( ( maxrtos_time_t ) ( n ) * INT64_C( 1000000000 ) )

/* No event armed. Later than every real time. */
#define MAXRTOS_TIME_NONE ( ( maxrtos_time_t ) INT64_MAX )

/* Timeout of a wait that has no deadline. */
#define MAXRTOS_TIMEOUT_INFINITE ( ( maxrtos_time_t ) - 1 )

typedef uint32_t maxrtos_process_id_t;

/* Sentinel process ID indicating that no valid process is selected. */
#define MAXRTOS_INVALID_PROCESS_ID ( ( maxrtos_process_id_t ) UINT32_MAX )

typedef uint32_t maxrtos_partition_id_t;

/* Sentinel partition ID indicating that no valid partition is assigned. */
#define MAXRTOS_INVALID_PARTITION_ID ( ( maxrtos_partition_id_t ) UINT32_MAX )

/* Handle for a kernel-owned mutex, as returned by maxrtos_mutex_create(). */
typedef uint32_t maxrtos_mutex_id_t;

/* Sentinel mutex ID indicating that no mutex is selected. */
#define MAXRTOS_INVALID_MUTEX_ID ( ( maxrtos_mutex_id_t ) UINT32_MAX )

/* Handle for a kernel-owned semaphore, as returned by
 * maxrtos_semaphore_create(). */
typedef uint32_t maxrtos_semaphore_id_t;

/* Sentinel semaphore ID indicating that no semaphore is selected. */
#define MAXRTOS_INVALID_SEMAPHORE_ID ( ( maxrtos_semaphore_id_t ) UINT32_MAX )

/* Handle for a kernel-owned buffer, as returned by
 * maxrtos_buffer_create(). */
typedef uint32_t maxrtos_buffer_id_t;

/** An external interrupt (NVIC) number. */
typedef uint32_t maxrtos_irq_t;

/* Sentinel buffer ID indicating that no buffer is selected. */
#define MAXRTOS_INVALID_BUFFER_ID ( ( maxrtos_buffer_id_t ) UINT32_MAX )

/* Handle for a queuing port, as generated for each port of the module
 * (PORT_ID_<name>). A port is named by this handle and nothing else: the
 * kernel holds the port itself and checks the caller's partition against the
 * sender and receiver sets of the port on every call. */
typedef uint32_t maxrtos_queue_port_id_t;

/* Sentinel queue port ID indicating that no port is selected. */
#define MAXRTOS_INVALID_QUEUE_PORT_ID ( ( maxrtos_queue_port_id_t ) UINT32_MAX )

/* Handle for a sampling port, as generated for each sampling port of the
 * module (SAMPLING_PORT_ID_<name>). Like a queuing port, it is named by this
 * handle and nothing else. */
typedef uint32_t maxrtos_sampling_port_id_t;

/* Sentinel sampling port ID indicating that no port is selected. */
#define MAXRTOS_INVALID_SAMPLING_PORT_ID                                       \
    ( ( maxrtos_sampling_port_id_t ) UINT32_MAX )

/* Order in which blocked processes are released when a blocking IPC
 * primitive has capacity for one of them (ARINC 653 QUEUING_DISCIPLINE). */
typedef enum
{
    MAXRTOS_QUEUING_FIFO = 0,
    MAXRTOS_QUEUING_PRIORITY,
} maxrtos_queuing_discipline_t;

#endif /* MAXRTOS_TYPES_H */
