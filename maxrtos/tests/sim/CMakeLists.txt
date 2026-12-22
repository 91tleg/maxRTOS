# Simulator tests.
#
# The production kernel and the hardware-independent part of the Cortex-M7
# architecture layer are compiled unchanged for the host and run on a virtual
# Cortex-M7 (model/). See README.md.

find_package(Threads REQUIRED)

set(MAXRTOS_ARCH_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../arch/cortex_m7)
set(SIM_MODEL_DIR ${CMAKE_CURRENT_SOURCE_DIR}/model)

# Architecture sources with no direct hardware access once the port hooks
# (arch/cortex_m7/port.h) are redirected to the simulator.
set(SIM_ARCH_SOURCES
    ${MAXRTOS_ARCH_DIR}/src/svc.c
    ${MAXRTOS_ARCH_DIR}/src/systick.c
    ${MAXRTOS_ARCH_DIR}/src/start_scheduler.c
    ${MAXRTOS_ARCH_DIR}/src/idle.c
    ${MAXRTOS_ARCH_DIR}/src/privilege.c
    ${MAXRTOS_ARCH_DIR}/src/mpu.c
    ${MAXRTOS_ARCH_DIR}/src/mpu_hw.c
    ${MAXRTOS_ARCH_DIR}/src/fault_dispatch.c
    ${MAXRTOS_ARCH_DIR}/src/irq.c
)

add_library(maxrtos_sim_target STATIC
    ${SIM_ARCH_SOURCES}
    model/sim_target.c
    model/sim_mpu.c
    model/sim_system.c
    model/sim_test.c
)

set_source_files_properties(${SIM_ARCH_SOURCES} PROPERTIES
    COMPILE_OPTIONS "-include;${SIM_MODEL_DIR}/sim_port_overrides.h"
)

target_include_directories(maxrtos_sim_target PUBLIC
    ${SIM_MODEL_DIR}
    ${MAXRTOS_ARCH_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../include
)

target_link_libraries(maxrtos_sim_target PUBLIC maxrtos_kernel Threads::Threads)

target_compile_options(maxrtos_sim_target PRIVATE -Wall -Wextra -Wno-unused-parameter)

# add_sim_test(<name> <source>): one suite executable, one CTest entry, and
# a JUnit XML report per suite under <build>/sim-reports/.
function(add_sim_test name source)
    add_executable(sim_${name} ${source})
    target_link_libraries(sim_${name} PRIVATE maxrtos_sim_target)
    target_compile_options(sim_${name} PRIVATE -Wall -Wextra)

    add_test(
        NAME sim_${name}
        COMMAND sim_${name} --junit ${CMAKE_BINARY_DIR}/sim-reports/${name}.xml
    )
    set_tests_properties(sim_${name} PROPERTIES LABELS sim TIMEOUT 120)
endfunction()

file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/sim-reports)

add_sim_test(simulator_selfcheck  test_simulator_selfcheck.c)
add_sim_test(temporal_partitioning test_temporal_partitioning.c)
add_sim_test(scheduler_startup   test_scheduler_startup.c)
add_sim_test(process_yield      test_process_yield.c)
add_sim_test(process_priority   test_process_priority.c)
add_sim_test(ipc_queue_port      test_ipc_queue_port.c)
add_sim_test(ipc_sampling_port   test_ipc_sampling_port.c)
add_sim_test(spatial_partitioning test_spatial_partitioning.c)
add_sim_test(fault_containment   test_fault_containment.c)
add_sim_test(fault_recovery_soak test_fault_recovery_soak.c)
add_sim_test(partition_privilege test_partition_privilege.c)
add_sim_test(deadline_supervision test_deadline_supervision.c)
