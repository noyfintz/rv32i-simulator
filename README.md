# rv32i-simulator

[![CI](https://github.com/noyfintz/rv32i-simulator/actions/workflows/ci.yml/badge.svg)](https://github.com/noyfintz/rv32i-simulator/actions/workflows/ci.yml)

A RISC-V RV32I simulator in C++17 with a cycle-accurate five-stage pipeline:
operand forwarding, hazard detection and a 2-bit BHT/BTB branch predictor,
checked instruction by instruction against a functional reference simulator.

**Status: v0.1.0, feature-complete.** The design is described in
[docs/architecture.md](docs/architecture.md).

## Motivation

After studying computer architecture during my Computer Science degree,
I wanted to get a better understanding of processor microarchitecture
by building a RISC-V simulator from scratch.

I am particularly interested in how pipelining, data forwarding, hazard handling,
and branch prediction affect processor performance in practice.

I started by building a functional simulator and then moved on to the five-stage
pipeline. This gave me a way to check that the pipeline was working correctly
while experimenting with different techniques to improve its performance.

## Features

- Decoder for the 40 RV32I base instructions and a pure `execute()` that
  both simulators share, so the instruction semantics exist once.
- Functional simulator that executes one instruction at a time, with precise
  stops: exit, breakpoint, illegal instruction, misaligned jump target,
  memory fault and instruction limit.
- Five-stage pipeline (IF, ID, EX, MEM, WB) with EX/MEM and MEM/WB
  forwarding, a one-cycle load-use stall, branch prediction in IF and
  misprediction recovery in EX. All architectural state is committed in WB.
- Forwarding on or off and BHT or static not-taken prediction, selectable
  from the command line.
- Differential test: the pipeline must match the functional simulator after
  every retired instruction, in all four configurations.
- Counters for cycles, stalls, flushes and branch and jump prediction.

## Results

Pipeline cycles (CPI) for the three test programs. The baseline is the
original pipeline without forwarding and with not-taken prediction.

| Program | Baseline | Forwarding | BHT | Forwarding + BHT | Forwarding + BHT vs. baseline |
|---|---|---|---|---|---|
| `sum_loop` | 7,034 (2.33) | 5,021 (1.67) | 5,040 (1.67) | 3,027 (1.00) | −57.0% |
| `fibonacci` | 384,736 (1.55) | 308,102 (1.24) | 346,126 (1.40) | 269,492 (1.09) | −30.0% |
| `bubble_sort` | 34,883 (1.79) | 24,454 (1.25) | 33,187 (1.70) | 22,046 (1.13) | −36.8% |

Stalls, flushes, prediction accuracy, definitions and reproduction steps are
in [docs/architecture.md](docs/architecture.md#results).

## Building and testing

Requirements: CMake 3.20 or newer (for `ctest --test-dir`) and a C++17
compiler (CI uses GCC and Clang on Ubuntu). GoogleTest is downloaded during
the first configure.

```sh
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

There are 262 tests: unit tests, cycle-exact pipeline tests, end-to-end runs
of the test programs and the differential test. Add
`-DRV_WARNINGS_AS_ERRORS=ON` to build with `-Werror`, as CI does.

## Running a program

The default mode is the functional simulator; `--mode pipeline` runs the
pipeline and adds cycle and prediction statistics. Prebuilt test programs are
in `benchmarks/binaries/`:

```console
$ ./build/rv32i_simulator benchmarks/binaries/fibonacci.bin
exited with code 0; 247587 instructions retired
$ ./build/rv32i_simulator --mode pipeline benchmarks/binaries/fibonacci.bin
exited with code 0; 247587 instructions retired; 269492 cycles, CPI 1.09; branches 21891, mispredicted 10944 (accuracy 50.01%); jumps 21894, mispredicted 6 (accuracy 99.97%)
```

Pipeline options: `--no-forwarding` and `--predictor bht|not-taken`
(default `bht`). Other options: `--max-instructions N`, `--memory-size BYTES`
(default 1 MiB), `--help` and `--version`. The exit status is the program's
exit code (`a0 & 0xFF`), 1 if it stopped for any other reason, and 2 for
usage or load errors.

### Your own program

A raw binary carries no symbols or entry point; the simulator starts at
address 0, so the first instruction must be at offset 0. `benchmarks/link.ld`
arranges that by placing code at address 0 with the `.text.start` section
first. `_start` is only the ELF entry symbol, a linker convention that is lost
in the conversion to a raw binary. Programs exit with `ECALL` (`a7 = 93`, exit
code in `a0`). With LLVM's `clang`, `ld.lld` and `llvm-objcopy` (for example
Homebrew `llvm` and `lld`):

```asm
# add.S
    .globl _start
_start:
    li    a0, 6
    addi  a0, a0, 7      # a0 = 13
    li    a7, 93         # exit
    ecall
```

```console
$ clang --target=riscv32-unknown-elf -march=rv32i -c add.S -o add.o
$ ld.lld -T benchmarks/link.ld add.o -o add.elf
$ llvm-objcopy -O binary add.elf add.bin
$ ./build/rv32i_simulator add.bin
exited with code 13; 3 instructions retired
```

ELF files are rejected with a hint to convert them with `llvm-objcopy`.

## Test programs

`sum_loop` (sums 1..1000), `fibonacci` (naive recursive `fibonacci(20)`) and
`bubble_sort` (64 pseudo-random words) are small C programs in
`benchmarks/programs/`. Each checks its own result and exits with 0 on
success. The binaries are committed, so the build and CI need no RISC-V
toolchain; `benchmarks/build.sh` rebuilds them with LLVM, and
`benchmarks/binaries/TOOLCHAIN.txt` records the compiler version used.

## Limitations

The model assumes ideal single-cycle memory with no caches. It implements
RV32I only (no extensions, CSR instructions decode as illegal), exit is the
only system call, programs are flat binaries started at address 0, and
self-modifying code is not supported. The predictor has no history beyond
its 2-bit counters and no return address stack. Details are in
[docs/architecture.md](docs/architecture.md#assumptions-and-limitations).

## Future work (optional)

Not part of v0.1.0: ELF loading and the official `riscv-tests` suite (which
also needs CSR support), a cache model, the M extension, history-based
predictors such as gshare and a return address stack, and a pipeline trace
or visualisation.

## Repository layout

```
include/rv/   public headers, one directory per namespace (isa, arch, mem, sim, io, timing, predict)
src/          implementation, mirroring include/rv/
apps/rvsim/   main.cpp for the command-line driver
tests/        GoogleTest unit and integration tests
benchmarks/   test programs: C sources, startup code, linker script, prebuilt binaries
docs/         architecture and results
```
