# maxrtos_codegen

Generates the configuration code and linker script of a maxrtos application
from one JSON file.

```bash
pip install -e tools/maxrtos_codegen
maxrtos-codegen config.json --out-dir generated/
```

Do not edit the output; change the JSON and re-run.

| File | Contents |
|---|---|
| `link.ld` | memory map and one MPU domain per partition (stacks and globals) |
| `maxrtos_config.h` | IDs, stacks, priorities and timing, `maxrtos_config_init()` |
| `maxrtos_config.c` | MPU, partition table, ports, health monitor, frame schedule |
| `maxrtos_limits.h` | kernel table sizes, only with `--emit-limits` |

You write board bring-up, SysTick setup and the process bodies. Set the SysTick
reload from `TICK_PERIOD_NS` and route `SysTick_Handler()` to
`maxrtos_arch_systick()`.

## Example

```c
#include "maxrtos_config.h"
#include "maxrtos/scheduler.h"

static void control_main_entry(void *arg) { /* your logic */ }

int main(void)
{
    maxrtos_process_id_t id;

    board_init();            /* your clocks, GPIO, SysTick */
    maxrtos_config_init();

    maxrtos_process_create(maxrtos_stack_control_main, PROCESS_STACK_SIZE_control_main,
                           PARTITION_ID_control, PROCESS_PRIORITY_control_main,
                           control_main_entry, NULL, &id);

    maxrtos_scheduler_start();   /* does not return */
}

void SysTick_Handler(void) { maxrtos_arch_systick(); }
```

## Config format

See `examples/example_module.json`. Sizes accept `"512"`, `"512B"`, `"128K"`,
`"2M"`.

### Memory and schedule

- `memory`: named regions with `origin` and `size`.
- `stack_region`: region holding partition domains; a partition can override it.
- `schedule.tick_period_ns` (required): length of one tick. The kernel cannot
  check your timer against it.
- `schedule.major_frame[]`: ordered `{partition, duration_ticks}` slots.

### Partitions

`partitions[]` have `id`, `name` (C identifier), `mpu.access`, `mpu.executable`
(not together with `read_write`), `processes[]`, and optionally:

- `type`: `application` (default, unprivileged) or `system` (all its processes
  privileged).
- `data_size`: room for globals. Application partitions cannot access ordinary
  globals; place one in the partition with
  `static uint32_t count PARTITION_DATA_<partition>;`. It starts at zero (no
  initial values) and is kept across a process restart. The link fails if
  `data_size` is exceeded.

- `interrupts`: NVIC numbers (0 to 239) of the interrupt lines the partition
  owns, up to 16 in total. A line has one owner. See `maxrtos_irq_wait()`.

A partition's processes share one MPU region, a power-of-two block, so they are
not isolated from each other.

Each process has:

- `name` (unique C identifier) and `priority`.
- `stack_size` (at least 512 bytes) and `stack_alignment` (a power of two that
  divides it).
- `period_ticks` (optional, 0 = aperiodic) and `time_capacity_ticks`
  (optional deadline from each release, 0 = none, not more than the period).
  Pass the generated `PROCESS_PERIOD_NS_<name>` and
  `PROCESS_TIME_CAPACITY_NS_<name>` to `maxrtos_process_set_timing()`, and end
  each release with `maxrtos_periodic_wait()`.

### Ports

Ports are held in kernel memory, and the kernel checks the caller's partition on
every call. There are up to 8 of each kind.

- `ports[]` (queuing): `name`, `message_size`, `capacity`, `senders`,
  `receivers`. The header has `PORT_ID_<name>`, `PORT_MESSAGE_SIZE_<name>` and
  `PORT_CAPACITY_<name>`.
- `sampling_ports[]`: `name`, `message_size`, `writers`, `readers`. Holds the
  latest message; neither side blocks, and a read before the first write returns
  `MAXRTOS_ERR_QUEUE_EMPTY`. The header has `SAMPLING_PORT_ID_<name>` and
  `SAMPLING_PORT_MESSAGE_SIZE_<name>`.

### Health monitor

`health_monitor.default` sets the policy, and `partitions[].health_monitor`
overrides it.

- Faults: `memory_access`, `bus_error`, `illegal_instruction`,
  `divide_by_zero`, `deadline_exceeded`.
- Actions: `restart_process` (default) restarts the faulting process, a
  periodic one at its next release;
  `halt_partition` never schedules the partition again, and its slots idle.

### MPU

- `mpu.regions[]`: background regions with `number` (0-7), `base`, `size` (a
  power of two, with `base` aligned to it), `access` and `executable`.
  Unprivileged regions may not reach kernel data or partition domains, write
  flash, or be both writable and executable.
- `mpu.privileged_default_map` (default `false`): `false` denies privileged code
  too, so flash and every RAM region need an entry. If a fault occurs, read
  `g_maxrtos_arch_last_fault.mmfar` for the refused address.

## Kernel limits

`--emit-limits` writes `maxrtos_limits.h` with the smallest `MAXRTOS_MAX_*`
values that fit the config, saving RAM over the defaults in `maxrtos/config.h`.
The kernel, architecture layer and application must all see it; use
`maxrtos_use_generated_limits()` from `cmake/maxrtos_limits.cmake`. Do not use
it when several configs share one kernel build.

The optional `limits` object gives counts the config cannot know: `mutexes`,
`semaphores`, `buffers` (1-8 each) and `max_priority` (for priorities set at run
time).

## Tests

```bash
pip install -e tools/maxrtos_codegen pytest
pytest tools/maxrtos_codegen/tests
```
