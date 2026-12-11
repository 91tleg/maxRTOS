# On-target tests

Runs the kernel on a real NUCLEO-H753ZI to check what QEMU can only imitate:
memory protection, fault recovery, context switching and the clock. Most of the
[QEMU tests](../qemu/README.md) run here too.

```bash
python3 maxrtos/tests/target/runner.py          # all tests
python3 maxrtos/tests/target/runner.py -k mpu   # tests with "mpu" in the name
```

Needs the board on USB, `arm-none-eabi-gcc`, `cmake`, `ninja`, `openocd` and
Python 3 with `jinja2`.

[`bench/`](bench/README.md) measures context switch time.
