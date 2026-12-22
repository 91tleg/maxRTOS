/**
 * @file compiler.h
 * @brief Compiler-specific hints.
 *
 * Each expands to nothing on a compiler without it, so no code may depend on
 * one for correctness.
 */

#ifndef MAXRTOS_COMPILER_H
#define MAXRTOS_COMPILER_H

#if defined( __GNUC__ )

/** @brief Keep a function out of line. */
#define MAXRTOS_NOINLINE __attribute__( ( noinline ) )

/** @brief Inline everything a function calls. */
#define MAXRTOS_FLATTEN __attribute__( ( flatten ) )

#else

#define MAXRTOS_NOINLINE
#define MAXRTOS_FLATTEN

#endif

#endif /* MAXRTOS_COMPILER_H */
