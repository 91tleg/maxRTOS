# maxrtos_codegen

Generates the MPU/partition-table/frame-schedule glue and linker script for a
maxrtos partitioned application, from a single JSON config.

## What it generates

| File              | Contents                                                                 |
|-------------------|---------------------------------------------------------------------------|
| `link.ld`         | `MEMORY` map + one `NOLOAD` MPU-domain section per partition holding all its process stacks |
| `maxrtos_config.h`   | `PARTITION_ID_*`, `PARTITION_DOMAIN_SIZE_*`, per-process `extern` stacks + `PROCESS_STACK_SIZE_*`/`PROCESS_PRIORITY_*`, `maxrtos_config_init()` |
| `maxrtos_config.c`   | MPU region setup (one per partition), partition table wiring, frame schedule |
| `maxrtos_limits.h`   | Only with `--emit-limits`: the smallest kernel table sizes that fit the config (see [Kernel limits](#kernel-limits)) |

## What it deliberately does NOT generate

- **Board bring-up** (clocks, GPIO, pin muxing) — that's your `board_init()`.
- **SysTick setup** (clock source, reload, enable): this depends on your
  board's clock tree. Compute the reload from `TICK_PERIOD_NS` and your core
  clock, and route `SysTick_Handler()` to `maxrtos_arch_systick()` after
  calling `maxrtos_config_init()`.
- **Process entry-point bodies** — write `process_p0_entry()` etc. yourself
  and pass them to `maxrtos_process_create()`.

The generated code owns exactly one thing: turning your partition/memory/MPU
*declarations* into correct, boilerplate-free kernel wiring.

## Usage

```bash
pip install -e tools/maxrtos_codegen
maxrtos-codegen config.json --out-dir generated/
```

Re-run any time the config changes; output is deterministic and safe to
regenerate. Recommended: gitignore `generated/` and run this as a pre-build
step, or check it in and diff it in CI to catch drift from hand edits.

## Kernel limits

The kernel sizes its static tables (partition table, process pool, ready
queues, buffer pool, ...) from the `MAXRTOS_MAX_*` macros in
`maxrtos/config.h`. Their defaults suit the largest configuration: 8 partitions
of 32 priorities cost about 10 KB of RAM whether or not they are used.

The generator derives the smallest values that fit a config:

| Macro | Value |
|---|---|
| `MAXRTOS_MAX_PARTITIONS` | highest partition id + 1 |
| `MAXRTOS_MAX_PROCESSES` | processes declared |
| `MAXRTOS_MAX_PRIORITY` | highest priority declared (or `limits.max_priority`) |
| `MAXRTOS_MAX_READY_PER_PRIORITY` | most processes in one partition, rounded up to a power of two |
| `MAXRTOS_MAX_FRAME_SLOTS` | slots in the major frame |

Mutexes, semaphores and buffers are created by the application at run time, so
the config cannot count them. Give their counts in an optional `limits` object
(`mutexes`, `semaphores`, `buffers`, each 1 to the kernel default of 8); one
that is not given keeps the kernel default. `limits.max_priority` raises the
priority limit if the application sets a priority at run time that no process is
declared with.

`maxrtos-codegen config.json --out-dir generated/ --emit-limits` also writes
`maxrtos_limits.h`. The kernel does not know about it: the build force-includes
it, so its definitions come before the defaults in `maxrtos/config.h`, which
skip any macro that is already defined. The limits change the size of
structures that the kernel, the architecture layer and the application share,
so the header must reach all of them: `cmake/maxrtos_limits.cmake` provides
`maxrtos_use_generated_limits(<maxrtos_limits.h> [<generation target>])`,
which adds it as a PUBLIC `-include` of `maxrtos_kernel` and makes the kernel
build after the generation step. The generated `maxrtos_config.h`
checks, with a `_Static_assert` per limit, that the limits in effect are at
least what the config needs, whether or not `--emit-limits` was used.

A project that builds several configs against one copy of the kernel (the
QEMU and HIL test projects) must not emit the header: it would size the
application for one config and the shared kernel for the defaults.

## Config format

See `examples/example_module.json`. Key sections:

- `memory`: named regions (`flash`, `dtcm`, `sram`, ...) with `origin`/`size`.
  Sizes accept `"512B"`, `"512"`, `"128K"`, `"2M"`.
- `stack_region`: which memory region holds partition stacks by default
  (override per-partition with a `"stack_region"` key on that partition).
- `partitions[]`: `id`, `name` (C identifier), `type`, `mpu.access` / `mpu.executable`
  for the partition's memory domain (not both `read_write` and `executable`),
  and `processes[]`. Each process has
  `name` (C identifier, unique across the config), `stack_size`,
  `stack_alignment` (power of two; `stack_size` a multiple of it) and
  `priority` (0..`MAXRTOS_MAX_PRIORITY`), and optionally `period_ticks` (release
  interval, 0 = aperiodic) and `time_capacity_ticks` (deadline from each
  release, 0 = none; not more than a non-zero period). The old partition-level
  `stack_size`/`stack_alignment`/`priority`/`entry_symbol` keys are rejected.
- **Privilege is per partition.** `type` is `application` (the default) or
  `system`. Application partitions run unprivileged. A `system` partition runs
  privileged, all of its processes together (they share one memory domain, so
  a privileged process next to an unprivileged one would be an escalation
  path). There is no per-process privilege, and `maxrtos_process_create()` has
  no such parameter. Use `system` only for platform software such as a driver
  partition.
- **Stack size.** A process's stack must be at least 512 bytes: its saved
  context takes 200 (the registers, the FPU registers and the extended
  exception frame) and a system call or interrupt stacks another 104-byte
  frame before the process uses any. The context switch checks the process's
  stack pointer against its stack before it writes the context, and treats a
  process that left it as having faulted.
- **MPU isolation is per partition.** All processes of a partition share one
  MPU region, the *domain*: a naturally aligned power-of-two block covering all
  of that partition's stacks (sum of the stacks, rounded up). Processes in the
  same partition are therefore not isolated from each other's stacks.
- `ports[]` (optional): queuing ports between partitions. Each has `name` (a C
  identifier), `message_size`, `capacity`, `senders` and `receivers` (lists of
  partition names; a partition may be in both). Messages have the fixed size
  `message_size`. The generated header has `PORT_ID_<name>`, the handle the
  application passes to `maxrtos_queue_port_send()`, `_receive()` and
  `_count()`, and `PORT_MESSAGE_SIZE_<name>` / `PORT_CAPACITY_<name>`.
  - A port is not memory the partitions share. The kernel holds the port, its
    queue state and its message storage in its own memory (kernel `.bss`),
    which no partition can map, and checks the caller's partition against
    `senders` (send) or `receivers` (receive) on every call. A partition that
    is not in the list, or an ID that names no port, gets
    `MAXRTOS_ERR_INVALID_ID`.
  - Up to `MAXRTOS_MAX_QUEUE_PORTS` (8) ports. `limits` sizes the kernel pool to
    the number declared.
  - The old keys `size`, `region` and `members` (a port as an MPU-mapped
    memory region) are rejected.
  - The generator refuses an `mpu.regions` entry that gives unprivileged code
    (`read_only` or `read_write`) access to the memory region holding kernel
    data, since that would let a partition reach the ports' state.
- `sampling_ports[]` (optional): sampling ports between partitions. Each has
  `name` (a C identifier), `message_size`, `writers` and `readers` (lists of
  partition names; a partition may be in both). A port holds one message of
  `message_size` bytes: a write replaces it, a read returns the latest and
  leaves it, and neither blocks. Reading before the first write returns
  `MAXRTOS_ERR_QUEUE_EMPTY`. The generated header has
  `SAMPLING_PORT_ID_<name>`, the handle the application passes to
  `maxrtos_sampling_port_write()` and `_read()`, and
  `SAMPLING_PORT_MESSAGE_SIZE_<name>`.
  - Held by the kernel exactly like a queuing port: its state and message are
    in kernel memory no partition can map, and the kernel checks the caller's
    partition against `writers` (write) or `readers` (read) on every call. A
    partition that is not in the list, or an ID that names no port, gets
    `MAXRTOS_ERR_INVALID_ID`.
  - Up to `MAXRTOS_MAX_SAMPLING_PORTS` (8) ports; `limits` sizes the kernel
    pool to the number declared.
- `health_monitor` (optional): recovery policy per fault class, as
  `{"default": {...}}` at the top level and optionally
  `partitions[].health_monitor` to override per partition. Fault classes:
  `memory_access`, `bus_error`, `illegal_instruction`, `divide_by_zero`.
  Actions: `restart_process` (default for all) and `halt_partition`.
  `maxrtos_config_init()` installs the table and enables the fault
  exceptions; without it an MPU violation would escalate to HardFault
  unclassified. `ignore` is rejected (it retries the faulting instruction
  forever). `unexpected_return` is not raised by the architecture layer yet, so
  it is not configurable.
  - `restart_process`: the faulting process gets a fresh initial context
    and is rescheduled; other processes and partitions are unaffected.
  - `halt_partition`: the partition is never scheduled again. Its frame
    slots run the architecture idle context (privileged WFI) so the rest of
    the schedule keeps its timing.
- **Periodic processes and deadlines.** A process with `period_ticks` is released
  every period; `time_capacity_ticks` is its deadline, measured from the start
  of each release, in wall-clock ticks (not a CPU budget). The generated header
  has them in nanoseconds, as the kernel takes them: `PROCESS_PERIOD_NS_<name>`
  and `PROCESS_TIME_CAPACITY_NS_<name>`;
  pass them to `maxrtos_process_set_timing()` (`maxrtos/kernel/timing.h`) after
  creating the process, and call `maxrtos_periodic_wait()`
  (`maxrtos/timing.h`) at the end of every release. A process that has not
  completed a release by its deadline raises `deadline_exceeded` into its
  partition's health monitor (default `restart_process`, or `halt_partition`).
  While it waits for its release with nothing else ready, the CPU idles.
- `mpu.privileged_default_map` (optional, default `false`): MPU_CTRL.PRIVDEFENA.
  `false` denies every access no region permits, privileged included, so the
  kernel's own code, data and stacks need explicit privileged regions; the
  generator then requires flash and every other memory region to be covered by
  an `mpu.regions` entry. `true` lets privileged code use the default map: it
  is a stopgap while a missing region is being found, and it leaves any
  privileged code able to reach all memory no region covers. If a fault occurs,
  read `g_maxrtos_arch_last_fault` in a debugger: `mmfar` is the refused
  address.
- `schedule.tick_period_ns` (required): length of one kernel tick in
  nanoseconds. Every duration given in ticks is a multiple of it. The generated
  header has `TICK_PERIOD_NS`; set the SysTick reload from it, since the kernel
  cannot check the timer.
- `schedule.major_frame[]`: ordered `{partition, duration_ticks}` slots.
- `mpu.regions[]`: background MPU regions (flash, peripheral space, etc.)
  independent of any partition. `size` must be a power of two and `base`
  aligned to it (hardware MPU region requirement).
  The generator refuses a `read_only` or `read_write` region that overlaps the
  kernel's data, that is `read_write` over flash, that is both `read_write`
  and `executable`, or that overlaps the partitions' stack domains.

## Validation

The tool rejects configs that would compile but fault at runtime:

- non-power-of-two stack alignment or MPU region size
- stack_size not a multiple of stack_alignment
- MPU region base not aligned to its own size
- partition domains that don't fit in their assigned memory region
- legacy single-stack partitions, duplicate process names, bad priorities,
  more processes than `MAXRTOS_MAX_PROCESSES`
- a `no_access` background MPU region overlapping a partition's stack region
- duplicate partition ids/names, frame slots referencing unknown partitions

## Generated API surface

```c
#include "maxrtos_config.h"
#include "maxrtos/scheduler.h"

static void control_main_entry(void *arg) { /* your logic */ }
static void application_main_entry(void *arg) { /* your logic */ }

int main(void)
{
    maxrtos_process_id_t id;

    board_init();            /* yours: clocks, GPIO, SysTick timing */
    maxrtos_config_init();   /* generated: MPU, partition table, frame schedule */

    /* You create the processes; the generated header supplies the stacks. */
    maxrtos_process_create(maxrtos_stack_control_main, PROCESS_STACK_SIZE_control_main,
                           PARTITION_ID_control, PROCESS_PRIORITY_control_main, control_main_entry, NULL, &id);
    maxrtos_process_create(maxrtos_stack_application_main, PROCESS_STACK_SIZE_application_main,
                           PARTITION_ID_application, PROCESS_PRIORITY_application_main, application_main_entry, NULL, &id);

    maxrtos_scheduler_start();   /* registers created processes, does not return */
}

void SysTick_Handler(void) { maxrtos_arch_systick(); }
```

## Tests

```bash
pip install -e tools/maxrtos_codegen pytest
pytest tools/maxrtos_codegen/tests
```

## Layout

```
maxrtos_codegen/
├── maxrtos_codegen/
│   ├── schema.py             # JSON -> validated dataclasses (size/addr parsing, invariants)
│   ├── cli.py                # maxrtos-codegen entry point
│   ├── generators/
│   │   ├── linker.py         # RtosConfig -> link.ld
│   │   └── c_config.py       # RtosConfig -> maxrtos_config.h / .c
│   └── templates/            # Jinja2 templates (the only place C/linker syntax lives)
├── tests/
└── examples/
    └── example_module.json
```
