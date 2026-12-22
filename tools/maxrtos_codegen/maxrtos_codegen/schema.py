"""Parse and validate the partition-config JSON."""

from __future__ import annotations

import re
from dataclasses import dataclass, field
from typing import Any


class ConfigError(ValueError):
    """Raised for any structural or semantic problem in the input JSON."""


_SIZE_RE = re.compile(r"^\s*(\d+)\s*([KkMmGg]?)[Bb]?\s*$")
_UNIT_MULT = {"": 1, "k": 1024, "m": 1024 * 1024, "g": 1024 * 1024 * 1024}


def parse_size(value: Any) -> int:
    """Parse '512B', '512', '2M', '128K' -> integer bytes."""
    if isinstance(value, int):
        return value
    if not isinstance(value, str):
        raise ConfigError(f"expected size string or int, got {value!r}")
    m = _SIZE_RE.match(value)
    if not m:
        raise ConfigError(f"unparseable size: {value!r} (expected e.g. '512', '512B', '2M', '128K')")
    num, unit = m.groups()
    return int(num) * _UNIT_MULT[unit.lower()]


def parse_addr(value: Any) -> int:
    """Parse '0x08000000' or a plain int -> integer address."""
    if isinstance(value, int):
        return value
    if not isinstance(value, str):
        raise ConfigError(f"expected address string or int, got {value!r}")
    v = value.strip()
    try:
        return int(v, 16) if v.lower().startswith("0x") else int(v, 10)
    except ValueError as e:
        raise ConfigError(f"unparseable address: {value!r}") from e


def is_power_of_two(n: int) -> bool:
    return n > 0 and (n & (n - 1)) == 0


_C_IDENT_RE = re.compile(r"^[A-Za-z_][A-Za-z0-9_]*$")


def require_c_ident(name: str, context: str) -> str:
    if not _C_IDENT_RE.match(name):
        raise ConfigError(f"{context} {name!r} is not a valid C identifier")
    return name


ACCESS_VALUES = {"read_only", "read_write", "no_access", "priv_read_only", "priv_read_write"}

# Must match MAXRTOS_MPU_SYSTEM_REGION_COUNT in arch/cortex_m7/.../mpu.h.
# Region 8 is the kernel's partition region.
MPU_SYSTEM_REGION_COUNT = 8


@dataclass
class MemoryRegion:
    name: str
    origin: int
    size: int

    @property
    def end(self) -> int:
        return self.origin + self.size


@dataclass
class Process:
    """One process of a partition, with its own stack."""
    name: str
    stack_size: int
    stack_alignment: int
    priority: int
    # Release interval in ticks; 0 = aperiodic.
    period_ticks: int = 0
    # Deadline in ticks, from the start of each release; 0 = none.
    time_capacity_ticks: int = 0


@dataclass
class Partition:
    """A partition and its MPU domain: one naturally aligned power-of-two
    block holding its process stacks and globals."""
    id: int
    name: str
    mpu_access: str
    mpu_executable: bool
    stack_region: str
    processes: list[Process]
    type: str
    domain_size: int
    domain_alignment: int
    # Offset of each stack from the domain base, ordered like processes.
    stack_offsets: list[int]
    # Every key of HM_FAULTS -> a key of HM_ACTIONS.
    health: dict[str, str] = field(default_factory=dict)
    # Bytes reserved for globals; 0 = none.
    data_size: int = 0
    # NVIC numbers of the interrupt lines this partition owns.
    interrupts: list[int] = field(default_factory=list)


@dataclass
class FrameSlot:
    partition_id: int
    duration_ticks: int


@dataclass
class MpuRegion:
    number: int
    base: int
    size: int
    access: str
    executable: bool


@dataclass
class Port:
    """A queuing port, held by the kernel."""
    name: str
    message_size: int
    capacity: int
    sender_ids: list[int]
    receiver_ids: list[int]


@dataclass
class SamplingPort:
    """A sampling port, held by the kernel."""
    name: str
    message_size: int
    writer_ids: list[int]
    reader_ids: list[int]


# Must match MAXRTOS_MAX_QUEUE_PORTS and MAXRTOS_MAX_SAMPLING_PORTS in
# include/maxrtos/config.h.
MAX_QUEUE_PORTS = 8
MAX_SAMPLING_PORTS = 8

# Kernel defaults in include/maxrtos/config.h; upper bounds of Limits.
MAX_PROCESSES = 16
MAX_PRIORITY = 31
MAX_PARTITIONS = 8
MAX_FRAME_SLOTS = 16
MAX_MUTEXES = 8
MAX_SEMAPHORES = 8
MAX_BUFFERS = 8
MAX_IRQ_LINES = 16

# ARMv7-M has at most 240 external interrupts.
IRQ_NUMBER_LIMIT = 240

# "limits" keys for objects created at run time, which the model cannot count.
_RUNTIME_OBJECT_LIMITS = {
    "mutexes": ("max_mutexes", MAX_MUTEXES),
    "semaphores": ("max_semaphores", MAX_SEMAPHORES),
    "buffers": ("max_buffers", MAX_BUFFERS),
}

MPU_MIN_REGION_SIZE = 32

# Saved context (200 bytes), another exception frame (104) and some of its own.
MIN_STACK_SIZE = 512

# Fault classes the architecture layer raises -> MAXRTOS_FAULT_<suffix>.
HM_FAULTS = {
    "memory_access": "MEMORY_ACCESS",
    "bus_error": "BUS_ERROR",
    "illegal_instruction": "ILLEGAL_INSTRUCTION",
    "divide_by_zero": "DIVIDE_BY_ZERO",
    "deadline_exceeded": "DEADLINE_EXCEEDED",
}

# No "ignore": the faulting instruction would fault forever.
HM_ACTIONS = {
    "restart_process": "RESTART_PROCESS",
    "halt_partition": "HALT_PARTITION",
}

HM_DEFAULT_ACTION = "restart_process"

# Only "system" partitions run privileged.
PARTITION_TYPES = ("application", "system")

_LEGACY_PARTITION_KEYS = ("stack_size", "stack_alignment", "priority", "entry_symbol")


def _next_pow2(n: int) -> int:
    p = 1
    while p < n:
        p <<= 1
    return p


def _domain_bytes(parts: list["Partition"], origin: int) -> int:
    """Bytes from origin to the end of the domains, placed in id order, each
    at a size-aligned address, as the linker places them."""
    cursor = origin
    for p in sorted(parts, key=lambda x: x.id):
        cursor = (cursor + p.domain_alignment - 1) // p.domain_alignment * p.domain_alignment
        cursor += p.domain_size
    return cursor - origin


def _pack_domain(processes: list[Process],
                 data_size: int = 0) -> tuple[int, int, list[int]]:
    """Pack stacks, then globals, into one domain.

    Returns (domain_size, domain_alignment, offsets), offsets ordered like
    processes.
    """
    order = sorted(range(len(processes)), key=lambda i: -processes[i].stack_alignment)
    offsets = [0] * len(processes)
    cursor = 0
    for i in order:
        pr = processes[i]
        cursor = (cursor + pr.stack_alignment - 1) // pr.stack_alignment * pr.stack_alignment
        offsets[i] = cursor
        cursor += pr.stack_size
    # Above the stacks, so the lowest stack still overflows out of the domain.
    if data_size > 0:
        cursor = (cursor + 7) // 8 * 8 + data_size
    domain_size = max(_next_pow2(cursor), MPU_MIN_REGION_SIZE)
    return domain_size, domain_size, offsets


@dataclass
class Limits:
    """Smallest MAXRTOS_MAX_* values that fit the model (--emit-limits)."""
    # One more than the highest partition id.
    max_partitions: int
    max_processes: int
    max_priority: int
    # Power of two: the queue index wraps with a mask.
    max_ready_per_priority: int
    max_frame_slots: int
    max_processes_per_partition: int
    # None keeps the kernel default.
    max_mutexes: int | None = None
    max_semaphores: int | None = None
    max_buffers: int | None = None
    max_queue_ports: int | None = None
    max_sampling_ports: int | None = None
    max_irq_lines: int | None = None


@dataclass
class RtosConfig:
    module_name: str
    memory: dict[str, MemoryRegion]
    partitions: list[Partition]
    frame_schedule: list[FrameSlot]
    tick_period_ns: int
    mpu_regions: list[MpuRegion]
    stack_region_name: str
    ports: list[Port]
    sampling_ports: list[SamplingPort]
    # MPU_CTRL.PRIVDEFENA.
    privileged_default_map: bool = False
    limits: Limits | None = None


def _parse_tick_period(schedule: dict) -> int:
    if "tick_period_ns" not in schedule:
        raise ConfigError("missing required key: schedule.tick_period_ns")
    value = schedule["tick_period_ns"]
    if (not isinstance(value, int) or isinstance(value, bool)
            or not 0 < value <= 0xFFFFFFFF):
        raise ConfigError(
            f"schedule.tick_period_ns must be an integer in [1, {0xFFFFFFFF}], "
            f"got {value!r}"
        )
    return value


def _parse_limits(raw: object, partitions: list["Partition"],
                  frame_slots: int, queue_ports: int,
                  sampling_ports: int) -> Limits:
    if not isinstance(raw, dict):
        raise ConfigError("limits must be an object")
    allowed = {"max_priority", *_RUNTIME_OBJECT_LIMITS}
    for key in raw:
        if key not in allowed:
            raise ConfigError(
                f"limits.{key}: unknown key; expected one of {sorted(allowed)}"
            )

    def _int_in(key: str, low: int, high: int) -> int:
        value = raw[key]
        if isinstance(value, bool) or not isinstance(value, int) or not (low <= value <= high):
            raise ConfigError(
                f"limits.{key} must be an integer in [{low}, {high}], got {value!r}"
            )
        return value

    used_priority = max(pr.priority for p in partitions for pr in p.processes)
    max_priority = used_priority
    if "max_priority" in raw:
        # For priorities set only at run time.
        max_priority = _int_in("max_priority", used_priority, MAX_PRIORITY)

    per_partition = max(len(p.processes) for p in partitions)
    ready = 1
    while ready < per_partition:
        ready <<= 1

    runtime: dict[str, int] = {}
    for key, (field_name, upper) in _RUNTIME_OBJECT_LIMITS.items():
        if key in raw:
            runtime[field_name] = _int_in(key, 1, upper)

    return Limits(
        max_partitions=max(p.id for p in partitions) + 1,
        max_processes=sum(len(p.processes) for p in partitions),
        max_priority=max_priority,
        max_ready_per_priority=ready,
        max_frame_slots=frame_slots,
        max_processes_per_partition=per_partition,
        max_queue_ports=queue_ports or None,
        max_sampling_ports=sampling_ports or None,
        max_irq_lines=sum(len(p.interrupts) for p in partitions) or None,
        **runtime,
    )


def _parse_health_policy(raw: object, ctx: str) -> dict[str, str]:
    """-> {fault: action}, possibly partial."""
    if not isinstance(raw, dict):
        raise ConfigError(f"{ctx} must be an object mapping fault names to actions")
    policy: dict[str, str] = {}
    for fault, action in raw.items():
        if fault not in HM_FAULTS:
            raise ConfigError(
                f"{ctx}.{fault}: unknown fault; expected one of {sorted(HM_FAULTS)}"
            )
        if action == "ignore":
            raise ConfigError(
                f"{ctx}.{fault}: 'ignore' is not allowed - it resumes the faulting "
                f"instruction, which faults again forever. Use one of {sorted(HM_ACTIONS)}"
            )
        if action not in HM_ACTIONS:
            raise ConfigError(
                f"{ctx}.{fault}: action must be one of {sorted(HM_ACTIONS)}, got {action!r}"
            )
        policy[fault] = action
    return policy


def _parse_interrupts(raw: object, ctx: str, partition: str,
                      owners: dict[int, str]) -> list[int]:
    """partitions[].interrupts, recording each line in owners."""
    if not isinstance(raw, list):
        raise ConfigError(f"{ctx}.interrupts must be a list of IRQ numbers")
    for irq in raw:
        if (isinstance(irq, bool) or not isinstance(irq, int)
                or not 0 <= irq < IRQ_NUMBER_LIMIT):
            raise ConfigError(
                f"{ctx}.interrupts: an IRQ number must be an integer in "
                f"[0, {IRQ_NUMBER_LIMIT - 1}], got {irq!r}"
            )
        if irq in owners:
            raise ConfigError(
                f"{ctx}.interrupts: IRQ {irq} is already owned by partition "
                f"{owners[irq]!r}"
            )
        owners[irq] = partition
    return list(raw)


def select_kernel_region(memory: dict, stack_region_names: set[str]) -> str | None:
    """Region for kernel data: the first that is neither flash nor holds
    stacks."""
    for name in memory:
        if name not in stack_region_names and name != "flash":
            return name
    return None


_SAMPLING_PORT_KEYS = ("name", "message_size", "writers", "readers")


def _partition_set(raw: dict, key: str, ctx: str, name_to_id: dict[str, int]) -> list[int]:
    names = raw[key]
    if not isinstance(names, list) or len(names) == 0:
        raise ConfigError(f"{ctx}.{key} must be a non-empty list of partition names")
    ids: list[int] = []
    for m in names:
        if m not in name_to_id:
            raise ConfigError(f"{ctx}.{key} references unknown partition {m!r}")
        ids.append(name_to_id[m])
    if len(set(ids)) != len(ids):
        raise ConfigError(f"{ctx}.{key} lists the same partition more than once")
    return sorted(ids)


_PORT_KEYS = ("name", "message_size", "capacity", "senders", "receivers")

_LEGACY_PORT_KEYS = {
    "size": "ports are no longer memory regions; their storage is sized from "
            "message_size and capacity",
    "region": "ports are no longer placed in a memory region; the kernel holds "
              "them",
    "members": "list the partitions that send in 'senders' and the partitions "
               "that receive in 'receivers'",
}


def _check_process_times(partitions: list, tick_period_ns: int) -> None:
    """Periods and capacities are emitted in nanoseconds, as int64."""
    for part in partitions:
        for proc in part.processes:
            longest = max(proc.period_ticks, proc.time_capacity_ticks)
            if longest * tick_period_ns >= 2**63 - 1:
                raise ConfigError(
                    f"process {proc.name!r}: a period or time capacity of "
                    f"{longest} ticks does not fit 64-bit nanoseconds"
                )


def load_config(raw: dict) -> RtosConfig:
    try:
        module_name = raw["module"]["name"]
    except KeyError as e:
        raise ConfigError("missing required key: module.name") from e
    require_c_ident(module_name, "module.name")

    mem_raw = raw.get("memory", {})
    if not mem_raw:
        raise ConfigError("missing required key: memory (at least one region)")
    memory: dict[str, MemoryRegion] = {}
    for mem_name, m in mem_raw.items():
        try:
            origin = parse_addr(m["origin"])
            size = parse_size(m["size"])
        except KeyError as e:
            raise ConfigError(f"memory.{mem_name} missing 'origin' or 'size'") from e
        memory[mem_name] = MemoryRegion(name=mem_name, origin=origin, size=size)

    partitions_raw = raw.get("partitions", [])
    if not partitions_raw:
        raise ConfigError("at least one partition is required")

    hm_raw = raw.get("health_monitor", {})
    if not isinstance(hm_raw, dict):
        raise ConfigError("health_monitor must be an object")
    for key in hm_raw:
        if key != "default":
            raise ConfigError(
                f"health_monitor.{key}: unknown key; only 'default' is supported "
                f"(per-partition overrides go on partitions[].health_monitor)"
            )
    hm_default = {f: HM_DEFAULT_ACTION for f in HM_FAULTS}
    hm_default.update(_parse_health_policy(hm_raw.get("default", {}), "health_monitor.default"))

    seen_ids: set[int] = set()
    seen_names: set[str] = set()
    seen_process_names: set[str] = set()
    seen_stack_sections: set[str] = set()
    partitions: list[Partition] = []
    irq_owners: dict[int, str] = {}
    for i, p in enumerate(partitions_raw):
        ctx = f"partitions[{i}]"
        for req in ("id", "name", "mpu", "processes"):
            if req not in p:
                raise ConfigError(f"{ctx} missing required key '{req}'")
        for legacy in _LEGACY_PARTITION_KEYS:
            if legacy in p:
                raise ConfigError(
                    f"{ctx}.{legacy} is no longer supported on a partition: a "
                    f"partition owns several processes, each with its own stack. "
                    f"Move it into partitions[{i}].processes[] "
                    f"(name, stack_size, stack_alignment, priority)"
                )
        pid = p["id"]
        if isinstance(pid, bool) or not isinstance(pid, int) or not (0 <= pid < MAX_PARTITIONS):
            raise ConfigError(
                f"{ctx}.id must be an integer in [0, {MAX_PARTITIONS - 1}] "
                f"(MAXRTOS_MAX_PARTITIONS is {MAX_PARTITIONS}), got {pid!r}"
            )
        name = require_c_ident(p["name"], f"{ctx}.name")
        if pid in seen_ids:
            raise ConfigError(f"duplicate partition id {pid}")
        if name in seen_names:
            raise ConfigError(f"duplicate partition name {name!r}")
        seen_ids.add(pid)
        seen_names.add(name)

        ptype = p.get("type", "application")
        if ptype not in PARTITION_TYPES:
            raise ConfigError(
                f"{ctx}.type must be one of {PARTITION_TYPES}, got {ptype!r}"
            )

        mpu = p["mpu"]
        access = mpu.get("access", "read_write")
        if access not in ACCESS_VALUES:
            raise ConfigError(
                f"{ctx}.mpu.access must be one of {ACCESS_VALUES}, got {access!r}"
            )
        executable = bool(mpu.get("executable", False))
        if access == "read_write" and executable:
            raise ConfigError(
                f"{ctx}.mpu is read_write and executable: the partition's stacks and "
                f"data would be code it can run; set 'executable' to false"
            )

        stack_region = p.get("stack_region") or raw.get("stack_region")
        if not stack_region:
            raise ConfigError(
                f"{ctx}: no 'stack_region' set on the partition and no top-level "
                f"'stack_region' default - specify which memory region holds partition stacks"
            )
        if stack_region not in memory:
            raise ConfigError(
                f"{ctx}.stack_region {stack_region!r} not found in 'memory'"
            )

        health = dict(hm_default)
        health.update(
            _parse_health_policy(p.get("health_monitor", {}), f"{ctx}.health_monitor")
        )

        procs_raw = p["processes"]
        if not isinstance(procs_raw, list) or not procs_raw:
            raise ConfigError(f"{ctx}.processes must be a non-empty list")

        processes: list[Process] = []
        for j, pr in enumerate(procs_raw):
            pctx = f"{ctx}.processes[{j}]"
            for req in ("name", "stack_size", "stack_alignment", "priority"):
                if req not in pr:
                    raise ConfigError(f"{pctx} missing required key '{req}'")
            pname = require_c_ident(pr["name"], f"{pctx}.name")
            if pname in seen_process_names:
                raise ConfigError(f"duplicate process name {pname!r}")
            seen_process_names.add(pname)

            # The linker script finds a stack by this name alone.
            section = f".partition_{name}_{pname}_stack"
            if section in seen_stack_sections:
                raise ConfigError(
                    f"{pctx}.name {pname!r} in partition {name!r} gives the stack "
                    f"section {section!r}, which another process already has; "
                    f"rename the process or the partition"
                )
            seen_stack_sections.add(section)

            stack_size = parse_size(pr["stack_size"])
            stack_align = parse_size(pr["stack_alignment"])
            if not is_power_of_two(stack_align):
                raise ConfigError(
                    f"{pctx}.stack_alignment ({stack_align}) must be a power of two"
                )
            if stack_size <= 0 or stack_size % stack_align != 0:
                raise ConfigError(
                    f"{pctx}.stack_size ({stack_size}) must be a positive multiple of "
                    f"stack_alignment ({stack_align})"
                )

            if stack_size < MIN_STACK_SIZE:
                raise ConfigError(
                    f"{pctx}.stack_size ({stack_size}) is below {MIN_STACK_SIZE} bytes: a "
                    f"process's saved context takes 200 bytes and an exception frame "
                    f"another 104, before the process uses any"
                )

            prio = pr["priority"]
            if isinstance(prio, bool) or not isinstance(prio, int) or not (0 <= prio <= MAX_PRIORITY):
                raise ConfigError(
                    f"{pctx}.priority must be an integer in [0, {MAX_PRIORITY}], got {prio!r}"
                )

            period = pr.get("period_ticks", 0)
            capacity = pr.get("time_capacity_ticks", 0)
            for key, value in (("period_ticks", period), ("time_capacity_ticks", capacity)):
                if isinstance(value, bool) or not isinstance(value, int) or value < 0:
                    raise ConfigError(
                        f"{pctx}.{key} must be a non-negative integer number of ticks, "
                        f"got {value!r}"
                    )
            if period > 0 and capacity > period:
                raise ConfigError(
                    f"{pctx}.time_capacity_ticks ({capacity}) must not exceed "
                    f"period_ticks ({period}): a deadline later than the next release "
                    f"could never be met"
                )

            processes.append(
                Process(pname, stack_size, stack_align, prio, period, capacity)
            )

        data_size = parse_size(p.get("data_size", 0))
        if isinstance(p.get("data_size"), bool) or data_size < 0:
            raise ConfigError(
                f"{ctx}.data_size must be a size of zero or more, got {p['data_size']!r}"
            )

        domain_size, domain_align, offsets = _pack_domain(processes, data_size)

        interrupts = _parse_interrupts(p.get("interrupts", []), ctx, name, irq_owners)

        partitions.append(
            Partition(
                id=pid,
                name=name,
                mpu_access=access,
                mpu_executable=executable,
                stack_region=stack_region,
                processes=processes,
                type=ptype,
                domain_size=domain_size,
                domain_alignment=domain_align,
                stack_offsets=offsets,
                health=health,
                data_size=data_size,
                interrupts=interrupts,
            )
        )

    if len(irq_owners) > MAX_IRQ_LINES:
        raise ConfigError(
            f"{len(irq_owners)} interrupts declared but MAXRTOS_MAX_IRQ_LINES is "
            f"{MAX_IRQ_LINES}"
        )

    total_processes = sum(len(p.processes) for p in partitions)
    if total_processes > MAX_PROCESSES:
        raise ConfigError(
            f"{total_processes} processes declared but MAXRTOS_MAX_PROCESSES is {MAX_PROCESSES}"
        )

    by_region: dict[str, list[Partition]] = {}
    for p in partitions:
        by_region.setdefault(p.stack_region, []).append(p)

    stack_region_name = partitions[0].stack_region
    for region_name, parts in by_region.items():
        need = _domain_bytes(parts, memory[region_name].origin)
        if need > memory[region_name].size:
            raise ConfigError(
                f"partition domains assigned to memory region {region_name!r} "
                f"require {need} bytes but the region is only "
                f"{memory[region_name].size} bytes"
            )

    tick_period_ns = _parse_tick_period(raw.get("schedule", {}))
    _check_process_times(partitions, tick_period_ns)

    schedule_raw = raw.get("schedule", {}).get("major_frame", [])
    if not schedule_raw:
        raise ConfigError(
            "missing required key: schedule.major_frame (at least one slot)"
        )

    if len(schedule_raw) > MAX_FRAME_SLOTS:
        raise ConfigError(
            f"schedule.major_frame has {len(schedule_raw)} slots but "
            f"MAXRTOS_MAX_FRAME_SLOTS is {MAX_FRAME_SLOTS}"
        )

    frame_schedule: list[FrameSlot] = []
    for i, s in enumerate(schedule_raw):
        ctx = f"schedule.major_frame[{i}]"
        for req in ("partition", "duration_ticks"):
            if req not in s:
                raise ConfigError(f"{ctx} missing required key '{req}'")
        if s["partition"] not in seen_ids:
            raise ConfigError(
                f"{ctx}.partition={s['partition']} does not match any partition id"
            )
        if s["duration_ticks"] <= 0:
            raise ConfigError(f"{ctx}.duration_ticks must be positive")
        frame_schedule.append(
            FrameSlot(partition_id=s["partition"], duration_ticks=s["duration_ticks"])
        )

    mpu_regions_raw = raw.get("mpu", {}).get("regions", [])
    seen_region_numbers: set[int] = set()
    mpu_regions: list[MpuRegion] = []
    for i, r in enumerate(mpu_regions_raw):
        ctx = f"mpu.regions[{i}]"
        for req in ("number", "base", "size", "access"):
            if req not in r:
                raise ConfigError(f"{ctx} missing required key '{req}'")
        num = r["number"]
        if not (0 <= num < MPU_SYSTEM_REGION_COUNT):
            raise ConfigError(
                f"{ctx}.number ({num}) must be in [0, {MPU_SYSTEM_REGION_COUNT - 1}] - "
                f"region {MPU_SYSTEM_REGION_COUNT} is reserved by the kernel for the "
                f"currently-scheduled partition, and regions above it are unused"
            )
        if num in seen_region_numbers:
            raise ConfigError(f"{ctx}: duplicate MPU region number {num}")
        seen_region_numbers.add(num)
        access = r["access"]
        if access not in ACCESS_VALUES:
            raise ConfigError(f"{ctx}.access must be one of {ACCESS_VALUES}")
        base = parse_addr(r["base"])
        size = parse_size(r["size"])
        if not is_power_of_two(size):
            raise ConfigError(f"{ctx}.size ({size}) must be a power of two")
        if size < MPU_MIN_REGION_SIZE:
            raise ConfigError(
                f"{ctx}.size ({size}) must be at least {MPU_MIN_REGION_SIZE} bytes"
            )

        if base % size != 0:
            raise ConfigError(
                f"{ctx}.base (0x{base:X}) must be aligned to its size ({size})"
            )

        mpu_regions.append(
            MpuRegion(
                number=num,
                base=base,
                size=size,
                access=access,
                executable=bool(r.get("executable", False)),
            )
        )

    for mr in mpu_regions:
        if mr.access != "no_access":
            continue

        for p in partitions:
            region = memory[p.stack_region]
            if mr.base < region.end and (mr.base + mr.size) > region.origin:
                raise ConfigError(
                    f"mpu region #{mr.number} (no_access) overlaps memory region "
                    f"{p.stack_region!r} used for partition stacks"
                )

    # The kernel writes initial contexts into stacks of partitions that are not
    # scheduled, so stack regions need a privileged background region.
    stack_region_names_used = {p.stack_region for p in partitions}
    for region_name in stack_region_names_used:
        region = memory[region_name]
        covered = any(
            mr.access == "priv_read_write" and
            mr.base <= region.origin and
            (mr.base + mr.size) >= region.end
            for mr in mpu_regions
        )
        if not covered:
            raise ConfigError(
                f"memory region {region_name!r} is used as a partition stack_region "
                f"but is not fully covered by any 'priv_read_write' entry in "
                f"mpu.regions -- add one spanning at least "
                f"[0x{region.origin:X}, 0x{region.end:X}) or maxrtos_arch_init_stack() "
                f"will fault (DACCVIOL) writing partition stacks at boot"
            )

    ports_raw = raw.get("ports", [])
    if len(ports_raw) > MAX_QUEUE_PORTS:
        raise ConfigError(
            f"{len(ports_raw)} ports declared but MAXRTOS_MAX_QUEUE_PORTS is "
            f"{MAX_QUEUE_PORTS}"
        )

    name_to_id = {p.name: p.id for p in partitions}
    seen_port_names: set[str] = set()
    ports: list[Port] = []
    for i, prt in enumerate(ports_raw):
        ctx = f"ports[{i}]"
        for legacy, hint in _LEGACY_PORT_KEYS.items():
            if legacy in prt:
                raise ConfigError(f"{ctx}.{legacy} is no longer supported: {hint}")
        unknown = set(prt) - set(_PORT_KEYS)
        if unknown:
            raise ConfigError(
                f"{ctx}: unknown key(s) {sorted(unknown)}; expected {list(_PORT_KEYS)}"
            )
        for req in _PORT_KEYS:
            if req not in prt:
                raise ConfigError(f"{ctx} missing required key '{req}'")

        name = require_c_ident(prt["name"], f"{ctx}.name")
        if name in seen_port_names:
            raise ConfigError(f"duplicate port name {name!r}")
        seen_port_names.add(name)

        message_size = parse_size(prt["message_size"])
        if message_size <= 0:
            raise ConfigError(f"{ctx}.message_size must be greater than zero")

        capacity = prt["capacity"]
        if isinstance(capacity, bool) or not isinstance(capacity, int) or capacity <= 0:
            raise ConfigError(f"{ctx}.capacity must be an integer greater than zero")

        ports.append(Port(
            name=name,
            message_size=message_size,
            capacity=capacity,
            sender_ids=_partition_set(prt, "senders", ctx, name_to_id),
            receiver_ids=_partition_set(prt, "receivers", ctx, name_to_id),
        ))

    sampling_raw = raw.get("sampling_ports", [])
    if len(sampling_raw) > MAX_SAMPLING_PORTS:
        raise ConfigError(
            f"{len(sampling_raw)} sampling ports declared but "
            f"MAXRTOS_MAX_SAMPLING_PORTS is {MAX_SAMPLING_PORTS}"
        )

    seen_sampling_names: set[str] = set()
    sampling_ports: list[SamplingPort] = []
    for i, prt in enumerate(sampling_raw):
        ctx = f"sampling_ports[{i}]"
        unknown = set(prt) - set(_SAMPLING_PORT_KEYS)
        if unknown:
            raise ConfigError(
                f"{ctx}: unknown key(s) {sorted(unknown)}; "
                f"expected {list(_SAMPLING_PORT_KEYS)}"
            )
        for req in _SAMPLING_PORT_KEYS:
            if req not in prt:
                raise ConfigError(f"{ctx} missing required key '{req}'")

        name = require_c_ident(prt["name"], f"{ctx}.name")
        if name in seen_sampling_names:
            raise ConfigError(f"duplicate sampling port name {name!r}")
        seen_sampling_names.add(name)

        message_size = parse_size(prt["message_size"])
        if message_size <= 0:
            raise ConfigError(f"{ctx}.message_size must be greater than zero")

        sampling_ports.append(SamplingPort(
            name=name,
            message_size=message_size,
            writer_ids=_partition_set(prt, "writers", ctx, name_to_id),
            reader_ids=_partition_set(prt, "readers", ctx, name_to_id),
        ))

    for region_name in by_region:
        region = memory[region_name]
        stack_bytes = _domain_bytes(by_region[region_name], region.origin)
        if stack_bytes > region.size:
            raise ConfigError(
                f"memory region {region_name!r} needs {stack_bytes} bytes for "
                f"partition domains but is only {region.size} bytes"
            )

    mpu_section = raw.get("mpu", {})
    privdefena = mpu_section.get("privileged_default_map", False)
    if not isinstance(privdefena, bool):
        raise ConfigError("mpu.privileged_default_map must be true or false")

    if not privdefena:
        # Deny-by-default: the kernel needs regions too.
        flash = memory.get("flash")
        if flash is not None and not any(
            mr.access in ("read_only", "priv_read_only", "read_write", "priv_read_write")
            and mr.base <= flash.origin
            and (mr.base + mr.size) >= flash.end
            for mr in mpu_regions
        ):
            raise ConfigError(
                f"mpu.privileged_default_map is false but memory region 'flash' "
                f"[0x{flash.origin:X}, 0x{flash.end:X}) is not covered by a readable "
                f"entry in mpu.regions: the kernel could not fetch its own code"
            )
        for name, region in memory.items():
            if name == "flash":
                continue
            if not any(
                mr.access in ("priv_read_write", "read_write")
                and mr.base <= region.origin
                and (mr.base + mr.size) >= region.end
                for mr in mpu_regions
            ):
                raise ConfigError(
                    f"mpu.privileged_default_map is false but memory region {name!r} "
                    f"[0x{region.origin:X}, 0x{region.end:X}) is not fully covered by a "
                    f"'priv_read_write' (or 'read_write') entry in mpu.regions: kernel "
                    f"data, stacks and IPC objects placed there would fault"
                )

    # Unprivileged code must not reach the kernel's data.
    kernel_region = select_kernel_region(memory, set(by_region))
    if kernel_region is not None:
        kr = memory[kernel_region]
        for mr in mpu_regions:
            if (
                mr.access in ("read_only", "read_write")
                and mr.base < kr.end
                and (mr.base + mr.size) > kr.origin
            ):
                raise ConfigError(
                    f"mpu.regions number {mr.number} (0x{mr.base:X}, {mr.size} bytes, "
                    f"{mr.access}) overlaps memory region {kernel_region!r}, which "
                    f"holds the kernel's data: unprivileged code could corrupt it. "
                    f"Use 'priv_read_write' or move the region"
                )

    # Nor write code, execute writable memory, or reach a partition's domain.
    for mr in mpu_regions:
        if mr.access not in ("read_only", "read_write"):
            continue

        if mr.access == "read_write" and mr.executable:
            raise ConfigError(
                f"mpu.regions number {mr.number} (0x{mr.base:X}, {mr.size} bytes) lets "
                f"unprivileged code write memory it can also execute; use "
                f"'read_only' for code or 'executable': false for data"
            )

        flash = memory.get("flash")
        if (
            mr.access == "read_write"
            and flash is not None
            and mr.base < flash.end
            and (mr.base + mr.size) > flash.origin
        ):
            raise ConfigError(
                f"mpu.regions number {mr.number} (0x{mr.base:X}, {mr.size} bytes) lets "
                f"unprivileged code write memory region 'flash'"
            )

        for region_name, parts in by_region.items():
            origin = memory[region_name].origin
            domains_end = origin + _domain_bytes(parts, origin)
            if mr.base < domains_end and (mr.base + mr.size) > memory[region_name].origin:
                raise ConfigError(
                    f"mpu.regions number {mr.number} (0x{mr.base:X}, {mr.size} bytes, "
                    f"{mr.access}) overlaps the partition stack domains in memory region "
                    f"{region_name!r}, which each partition has to itself while it runs"
                )

    return RtosConfig(
        module_name=module_name,
        memory=memory,
        partitions=sorted(partitions, key=lambda x: x.id),
        frame_schedule=frame_schedule,
        tick_period_ns=tick_period_ns,
        mpu_regions=mpu_regions,
        stack_region_name=stack_region_name,
        ports=ports,
        sampling_ports=sampling_ports,
        privileged_default_map=privdefena,
        limits=_parse_limits(
            raw.get("limits", {}), partitions, len(frame_schedule), len(ports),
            len(sampling_ports),
        ),
    )
