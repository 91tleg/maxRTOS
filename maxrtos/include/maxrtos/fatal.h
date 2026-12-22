/**
 * @file fatal.h
 * @brief The hook the kernel calls when it cannot continue.
 */

#ifndef MAXRTOS_FATAL_H
#define MAXRTOS_FATAL_H

/**
 * @brief Called when the kernel cannot continue. Must not return.
 *
 * The architecture's default halts. It is weak: override it to log and reset.
 * It may run in an exception handler, so it must not block.
 */
void maxrtos_fatal( void );

#endif /* MAXRTOS_FATAL_H */
