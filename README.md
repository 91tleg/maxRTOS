# MAXRTOS

A time and space partitioned RTOS for ARM Cortex-M7. You describe the system in
one JSON file, and a generator turns it into C and a linker script.

## Features

- **Time partitioning:** each partition runs in its own fixed time slots.
- **Memory protection:** the MPU keeps application partitions out of each
  other's memory. System partitions run privileged.
- **Processes:** priority scheduled, with optional periods and deadlines.
- **Communication:** queuing and sampling ports between partitions; mutexes,
  semaphores and buffers within one.
- **Health monitor:** a fault restarts the process or halts its partition.
- **Interrupts:** a driver process blocks until its line fires, in its
  partition's slots only.

## Interrupts

A partition can own interrupt lines (`interrupts` in the JSON). Its processes
call `maxrtos_irq_wait()` to enable a line and block until it fires. No
application code runs in an interrupt handler.

Give the partition its lines:

```json
{ "id": 0, "name": "control", "interrupts": [20] }
```

Then serve each one from a process of that partition:

```c
for( ;; )
{
    if( maxrtos_irq_wait( 20, MAXRTOS_TIMEOUT_INFINITE ) == MAXRTOS_OK )
    {
        /* Serve the device and clear its interrupt flag. */
    }
}
```

The number is the NVIC interrupt number. A line has one owner, and one process
can wait for it at a time.

- A line is enabled only in its owner's slots. An interrupt that arrives at
  another time waits for the next one, and repeats count as one.
- It is disabled when it fires, until the next wait. Serve the device and clear
  its interrupt flag before waiting again.
- A woken process of higher priority preempts at once.
- The vector table must point each owned line at `MaxRTOS_IRQ_Handler`, as the
  [startup file](maxrtos/arch/cortex_m7/examples/startup.S) does.
- The driver needs access to its device: add an MPU region for it. Regions are
  shared by all partitions, so this does not keep others away from the device.

Handlers of your own on other lines are not confined to any slot.

## Build the demo

For the NUCLEO-H753ZI. Needs `arm-none-eabi-gcc`, CMake, Ninja and OpenOCD.

```
pip install -e tools/maxrtos_codegen
(cd demo/nucleo_h753zi && maxrtos-codegen module.json --out-dir generated --emit-limits)
cmake -S demo/nucleo_h753zi -B build/nucleo_h753zi -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-none-eabi.cmake
cmake --build build/nucleo_h753zi
openocd -f interface/stlink.cfg -f target/stm32h7x.cfg \
  -c "program build/nucleo_h753zi/maxrtos_demo_nucleo_h753zi verify reset exit"
```

## Write an application

1. Describe the system in JSON and run the
   [generator](tools/maxrtos_codegen/README.md).
2. Provide a [startup file](maxrtos/arch/cortex_m7/examples/startup.S) and
   set up SysTick at `TICK_PERIOD_NS`.
3. In `main`, call `maxrtos_config_init()`, create your processes, then call
   `maxrtos_scheduler_start()`.

See [the demo](demo/nucleo_h753zi) for a complete example.

On a fault it cannot recover from, the kernel calls `maxrtos_arch_fatal()`,
which halts. Define your own to log or reset.

## Floating point

Processes can use the FPU. The kernel saves its registers only for processes
that have used it. Compile files that use it with:

```
-mfpu=fpv5-d16 -mfloat-abi=softfp -fno-lto
```

Keep the kernel itself soft-float.

## Tests

```
cmake -S maxrtos/tests -B build/tests -G Ninja
cmake --build build/tests && ctest --test-dir build/tests --output-on-failure
```

These run on your computer. There are also tests for
[QEMU](maxrtos/tests/qemu/README.md) and
[real hardware](maxrtos/tests/target/README.md).

## Performance

See the [full results](maxrtos/tests/target/bench/RESULTS.md).
