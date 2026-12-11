# Context-switch latency results

NUCLEO-H753ZI, Cortex-M7, measured with the DWT cycle counter by
`run_bench.py` (see [README.md](README.md) for what each latency covers).
All partitions are privileged and the build is soft-float, so no switch saves
FPU registers. Cycle counts are exact; microseconds are cycles divided by the
core clock. The -O2 builds use link-time optimization (`-flto`), which is on by
default above -O0; `--no-lto` turns it off. The kernel tables are sized to the
module by the generated limits (`maxrtos_limits.h`).

## 480 MHz, -O2

`run_bench.py --480mhz --opt=-O2 [--caches] [--no-lto]`. The firmware sets up the LDO
supply, VOS0, HSE bypass (8 MHz from the ST-LINK), PLL1 at 480 MHz, AHB and
APB /2, and 4 flash wait states. Confirmed on the running target:
`RCC_CFGR` SWS = PLL1, `PLL1DIVR` N=480 P=Q=R=2, `FLASH_ACR` = 0x24.
15 s run, one run per configuration.

Cycles (min / mean / max) and worst case in µs:

| Latency | Caches on | max µs | Caches off | max µs |
|---|---|---|---|---|
| Yield to peer | 178 / 191 / 454 | 0.95 | 496 / 510 / 631 | 1.31 |
| Tick, partition switch | 516 / 655 / 1,362 | 2.84 | 1,929 / 2,455 / 4,533 | 9.44 |
| Queue send to receiver resumes | 645 / 646 / 1,733 | 3.61 | 2,025 / 2,032 / 3,389 | 7.06 |
| Mutex unlock to waiter resumes | 565 / 570 / 805 | 1.68 | 1,733 / 1,733 / 1,733 | 3.61 |

Measurement overhead is 1 cycle. The handoff rows include the send or unlock
plus the yield, not only the wake-up.

## 64 MHz (reset-default HSI), 7 flash wait states

Cycles (min / mean / max):

| Latency | -O0, caches on | -O2, caches on | -O0, caches off | -O2, caches off |
|---|---|---|---|---|
| Yield to peer | 488 / 519 / 689 | 177 / 178 / 356 | 1,043 / 1,108 / 1,155 | 383 / 391 / 518 |
| Tick, partition switch | 1,626 / 2,112 / 4,509 | 522 / 616 / 1,300 | 3,868 / 4,512 / 9,379 | 1,535 / 1,741 / 3,720 |
| Queue send to receiver resumes | 2,403 / 2,467 / 3,467 | 649 / 650 / 1,493 | 4,988 / 5,002 / 6,365 | 1,734 / 1,749 / 2,902 |
| Mutex unlock to waiter resumes | 2,872 / 2,920 / 3,093 | 570 / 570 / 701 | 5,885 / 5,898 / 5,902 | 1,479 / 1,479 / 1,482 |

Measurement overhead is 1 cycle at -O2, and 36 (caches on) or 54 (caches off)
cycles at -O0.

## Observations

- With caches on, cycle counts at 480 MHz are close to those at 64 MHz (yield
  mean 191 and 178, mutex handoff mean 570 at both, -O2), so most of the
  speedup is the clock ratio. The yield takes 2.8 µs at 64 MHz and 0.40 µs at
  480 MHz.
- With caches off, cycle counts are higher at 480 MHz than at 64 MHz (yield
  mean 510 and 391).
- Processes are not time sliced, so a tick inside a partition's window
  switches nothing; the only tick latency is the switch to another partition,
  which includes reprogramming the MPU regions.
- The partition-switch tick maximum is above the mean (1,362 against 655
  cycles with caches on).

## Comparison with FreeRTOS V11.1.0

Same board, 480 MHz, -O2, DWT cycle counter, 100000-cycle tick, same sample
bookkeeping and result layout, one 15 s run per configuration. The FreeRTOS
port is not in this repository.

- **plain**: `ARM_CM7/r0p1` port, no MPU.
- **MPU**: `ARM_CM4_MPU` port with MPU wrappers v2, 16 regions, MPU
  confirmed enabled on the target (`MPU_CTRL` = 0x5). All tasks are
  privileged (the DWT is privileged-only, as for our "system" partitions).
  Each task's stack region is reprogrammed on every context switch. Region
  attributes are write-back, non-shareable, as ours; the port default is
  shareable, which the M7 does not cache.

Cycles, mean / max:

| Latency | MAXRTOS | FreeRTOS plain | FreeRTOS MPU |
|---|---|---|---|
| **Caches on** | | | |
| Yield to peer | 191 / 454 | 173 / 205 | 338 / 394 |
| Queue send to receiver resumes | 646 / 1,733 | 521 / 907 | 954 / 1,501 |
| Mutex unlock to waiter resumes | 570 / 805 | 516 / 895 | 882 / 1,416 |
| **Caches off** | | | |
| Yield to peer | 510 / 631 | 462 / 496 | 703 / 820 |
| Queue send to receiver resumes | 2,032 / 3,389 | 1,779 / 3,201 | 3,009 / 3,337 |
| Mutex unlock to waiter resumes | 1,733 / 1,733 | 1,651 / 3,054 | 2,755 / 4,966 |

MAXRTOS cycles divided by FreeRTOS MPU cycles:

| Latency | Caches on, mean | Caches on, max | Caches off, mean | Caches off, max |
|---|---|---|---|---|
| Yield | 0.6x | 1.2x | 0.7x | 0.8x |
| Queue handoff | 0.7x | 1.2x | 0.7x | 1.0x |
| Mutex handoff | 0.6x | 0.6x | 0.6x | 0.3x |

Image size (bytes, whole firmware):

| | text | data | bss |
|---|---|---|---|
| MAXRTOS bench | 18,000 | 24 | 10,144 |
| FreeRTOS plain | 10,032 | 24 | 12,752 |
| FreeRTOS MPU | 15,060 | 952 | 23,512 |

Observations:

- Against FreeRTOS MPU, the MAXRTOS means are 0.6x to 0.7x. With caches on,
  the yield and queue handoff maxima are 1.2x.
- Against the plain port, the MAXRTOS means are higher: 10% on the yield, 14%
  to 24% on the queue handoff and 5% to 10% on the mutex handoff. With caches
  on, the yield maximum is 2.2x and the queue handoff maximum 1.9x.
- The MPU roughly doubles FreeRTOS's yield (173 to 338 cycles with caches
  on) and adds about 370 to 430 cycles to the queue and mutex handoffs.
- The MAXRTOS bench image (with LTO) is about 80% larger in flash than
  FreeRTOS plain and about 20% larger than FreeRTOS MPU. The bss figures
  are not comparable: the two kernels size their static tables differently.

## FreeRTOS with and without LTO

FreeRTOS V11.1.0 built with and without `-flto`, on the same board and
measured the same way: `-O2`, 480 MHz, 1 KB task stacks and control blocks in
DTCM, `configUSE_PORT_OPTIMISED_TASK_SELECTION` 1, and for the MPU port the
settings described above. In the MPU build `port.c` and the MPU wrapper files
are compiled without LTO, because their assembly calls C functions by name and
LTO drops them. Mean / max cycles, one 15 s run each:

| Latency | Plain, no LTO | Plain, LTO | MPU, no LTO | MPU, LTO |
|---|---|---|---|---|
| **Caches on** | | | | |
| Yield to peer | 174 / 204 | 174 / 202 | 342 / 391 | 342 / 402 |
| Queue send to receiver resumes | 585 / 731 | 522 / 901 | 904 / 1,440 | 950 / 1,494 |
| Mutex unlock to waiter resumes | 588 / 596 | 511 / 881 | 893 / 945 | 907 / 1,282 |
| **Caches off** | | | | |
| Yield to peer | 512 / 624 | 488 / 589 | 808 / 1,011 | 755 / 989 |
| Queue send to receiver resumes | 2,139 / 3,865 | 1,849 / 2,901 | 3,107 / 4,636 | 3,216 / 3,534 |
| Mutex unlock to waiter resumes | 2,217 / 4,024 | 1,733 / 1,743 | 3,003 / 3,003 | 2,879 / 4,227 |

- LTO does not change the FreeRTOS yield with caches on (174 cycles plain,
  342 MPU).
- It moves the caches-on handoff means by between -13% and +5%, and the
  caches-off yield by -5% (plain) and -7% (MPU).
- With LTO on both sides, the MAXRTOS yield with caches on takes 191 cycles,
  against 174 for FreeRTOS plain and 342 for FreeRTOS MPU.

Limits:

- FreeRTOS has no partitions, so the groups run one at a time (a controller
  task suspends and resumes them every 250 ticks) and there is no equivalent
  of `TICK_SWITCH`. The FreeRTOS `TICK_SWITCH` slot holds a different
  measurement: SysTick entry to a higher-priority task woken from
  `vTaskDelay(1)`. It is not comparable and is left out of the tables.
- The FreeRTOS tasks are privileged, so the cost of the unprivileged system
  call path (SVC) is not measured.
- One run per configuration, so the maxima may move on longer runs.
