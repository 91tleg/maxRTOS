/**
 * @file test_fault_status.c
 * @brief Each kind of fault leaves the expected status bits and is
 *        recovered.
 *
 * The bus fault reads a reserved address, which MPU region 4 lets through (see
 * CMakeLists.txt).
 */

#include "target_stages.h"

#define BUS_FAULT_ADDRESS ( 0x00100000UL )

typedef enum
{
    ACT_UNDEFINED,
    ACT_DIVIDE_BY_ZERO,
    ACT_UNALIGNED_LDRD,
    ACT_ARM_STATE,
    ACT_BUS_READ
} action_t;

static action_t const k_actions[] = {
    ACT_UNDEFINED,
    ACT_DIVIDE_BY_ZERO,
    ACT_UNALIGNED_LDRD,
    ACT_ARM_STATE,
    ACT_BUS_READ,
};

#define STAGES ( sizeof( k_actions ) / sizeof( k_actions[ 0 ] ) )

static hs_expect_t const k_expect[ STAGES ] = {
    { TARGET_CFSR_UNDEFINSTR, 0U, 0U },
    { TARGET_CFSR_DIVBYZERO, 0U, 0U },
    { TARGET_CFSR_UNALIGNED, 0U, 0U },
    { TARGET_CFSR_INVSTATE, 0U, 0U },
    { TARGET_CFSR_PRECISERR | TARGET_CFSR_BFARVALID, 0U, BUS_FAULT_ADDRESS },
};

static void arm_state_target( void )
{
}

static void inject( action_t action )
{
    switch( action )
    {
        case ACT_UNDEFINED:
            __asm volatile( "udf #0" );
            break;

        case ACT_DIVIDE_BY_ZERO:
        {
            register uint32_t numerator __asm( "r0" ) = 1U;
            register uint32_t divisor __asm( "r1" ) = 0U;

            __asm volatile( "udiv r0, r0, r1"
                            : "+r"( numerator )
                            : "r"( divisor ) );
            break;
        }

        case ACT_UNALIGNED_LDRD:
        {
            /* An unaligned LDRD always faults. Aim it at the process's own
             * stack. */
            register uint32_t address __asm( "r2" ) = ( uint32_t ) &action | 1U;
            register uint32_t low __asm( "r0" );
            register uint32_t high __asm( "r1" );

            __asm volatile( "ldrd %0, %1, [%2]"
                            : "=r"( low ), "=r"( high )
                            : "r"( address ) );
            break;
        }

        case ACT_ARM_STATE:
            /* Bit 0 clear selects ARM state, which this core lacks. */
            ( ( void ( * )( void ) )(
                ( uint32_t ) arm_state_target & ~1UL ) )();
            break;

        case ACT_BUS_READ:
            EMU_RES[ HS_FIRST_FREE ] =
                *( volatile uint32_t * ) BUS_FAULT_ADDRESS;
            break;

        default:
            break;
    }
}

static void control_aux( void * arg )
{
    ( void ) arg;

    EMU_RES[ HS_ENTRIES_CONTROL ]++;

    for( ;; )
    {
        uint32_t const stage = EMU_RES[ HS_STAGE ];

        if( ( stage < STAGES ) && hs_claim( stage ) )
        {
            inject( k_actions[ stage ] );
            hs_escaped( stage );
        }

        ( void ) maxrtos_timed_wait( 0 );
    }
}

static void control_main( void * arg )
{
    ( void ) arg;
    for( ;; )
    {
        EMU_RES[ HS_BEAT_CONTROL ]++;
        ( void ) maxrtos_timed_wait( 0 );
    }
}
static void application_main( void * arg )
{
    ( void ) arg;
    for( ;; )
    {
        EMU_RES[ HS_BEAT_APPLICATION ]++;
        ( void ) maxrtos_timed_wait( 0 );
    }
}
static void application_aux( void * arg )
{
    ( void ) arg;
    for( ;; )
    {
        ( void ) maxrtos_timed_wait( 0 );
    }
}

void emu_test_setup( void )
{
    EMU_CREATE( control_main, PARTITION_ID_control, control_main );
    EMU_CREATE( control_aux, PARTITION_ID_control, control_aux );
    EMU_CREATE( application_main, PARTITION_ID_application, application_main );
    EMU_CREATE( application_aux, PARTITION_ID_application, application_aux );
}

int emu_test_poll( uint32_t tick )
{
    int result;

    result = hs_poll( k_expect, STAGES, NULL );

    if( result == HS_DONE )
    {
        result = hs_check_containment( tick, STAGES, 0U );
    }
    else if( result == HS_RUNNING )
    {
        result = EMU_RUNNING;
    }
    else
    {
        /* EMU_FAIL */
    }

    return result;
}
