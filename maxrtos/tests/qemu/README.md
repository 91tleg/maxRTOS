# QEMU tests

Runs the kernel on an emulated Cortex-M7 to check what host tests cannot:
scheduling, communication, partition isolation, fault recovery and the FPU.

```bash
cmake -S maxrtos/tests/qemu -B build/qemu -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-none-eabi.cmake
cmake --build build/qemu
ctest --test-dir build/qemu --output-on-failure
```

Needs `arm-none-eabi-gcc`, `qemu-system-arm` and Python 3 with `jinja2`.
