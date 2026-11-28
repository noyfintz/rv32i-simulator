# rv32i-simulator

[![CI](https://github.com/noyfintz/rv32i-simulator/actions/workflows/ci.yml/badge.svg)](https://github.com/noyfintz/rv32i-simulator/actions/workflows/ci.yml)

A RISC-V RV32I simulator in C++17, built as a personal project to learn
processor architecture.

The end goal is a cycle-accurate five-stage pipeline (IF, ID, EX, MEM, WB)
with forwarding, hazard detection and branch prediction, checked against a
simple instruction-level simulator. The instruction-level simulator is
complete; **the five-stage pipeline is the next milestone.** See the
[roadmap](#roadmap).

## Motivation

Pipelining is easy to draw and easy to get subtly wrong: a missed forwarding
path or a store that commits on the wrong side of a branch still produces
plausible-looking output. I wanted to build one and be able to show it is
correct.

The plan is to write each instruction's semantics exactly once, as a pure
function, and run it from two drivers: a functional simulator that executes
one instruction at a time, and the pipeline. Running the same programs on both
and comparing the final registers and memory turns the functional simulator
into a reference model for the pipeline.

## What works today

- **Decoder** for the 40 RV32I base instructions, including `FENCE`, `ECALL`
  and `EBREAK`. Anything else (RV32M, CSR instructions, invalid fields)
  decodes to a single illegal-instruction record.
- **`execute()`**: a pure function from a decoded instruction (which carries
  its PC) and the two source-register values to a description of the
  instruction's effects. It never touches registers or memory.
- **Architectural state**: 32 registers with `x0` hardwired to zero, and a
  flat little-endian memory that requires naturally aligned accesses and
  reports out-of-bounds or misaligned accesses as faults.
- **Functional simulator** with precise stops: `ECALL` exit (`a7 = 93`),
  `EBREAK`, illegal instructions, misaligned jump targets, memory faults, and
  an instruction limit.
- **Flat binary loader** and a small **command-line driver**.
- **Three self-checking RV32I programs** (loop, recursion, sorting) used as
  end-to-end tests.

## Architecture

```
                         rv32i_simulator (CLI)
                                  |
                 io::load_flat_binary(file) -> mem::Memory
                                  |
                                  v
   +------------------------ sim::FunctionalSim ------------------------+
   |                                                                    |
   |  fetch ---------> decode ---------> execute ---------> commit      |
   |  Memory::load32   isa::Decoder      arch::execute()    memory op,  |
   |  at pc            (DecodedInstr)    (ExecResult)       then rd,    |
   |                                                        then pc     |
   |        operands read from arch::RegisterFile                       |
   +--------------------------------------------------------------------+
```

| Component | Responsibility |
|---|---|
| `isa::Decoder` | Raw 32-bit word to `DecodedInstr` (operation, register indices, sign-extended immediate). |
| `arch::execute()` | Instruction semantics. Takes the decoded instruction, including its PC, and the rs1/rs2 values; returns an `ExecResult`: the rd value, a memory-access description, the next PC, whether a branch was taken, and any trap. |
| `arch::RegisterFile` | 32 registers; writes to `x0` are dropped here and nowhere else. |
| `mem::Memory` | Byte-addressable memory; validates every access before changing anything. |
| `sim::FunctionalSim` | Fetch, decode, execute and commit one instruction at a time; turns traps and faults into a `StopInfo`. |
| `io` loader, `sim` CLI | Load a flat binary at address 0 and run it from the command line. |

A few design decisions the pipeline will depend on:

- **Computing is separate from committing.** `execute()` only describes what
  an instruction would do. The functional simulator commits immediately; the
  pipeline will commit later, once an instruction can no longer be squashed
  or trap. Forwarding then means reading a result before it is committed, and
  squashing a wrong-path instruction means never committing it.
- **Traps are precise.** A trapping or faulting instruction does not retire
  and changes no registers, memory or PC, and no younger instruction commits
  any effect. The pipeline has to reproduce exactly this state.
- **`arch` knows nothing about time.** Cycles, latches and hazards will live
  in a separate namespace, so the instruction semantics are shared rather than
  reimplemented.

## Building

Requirements: CMake 3.20 or newer (for `ctest --test-dir`) and a C++17
compiler (CI builds with GCC and Clang on Ubuntu). GoogleTest is downloaded
during the first configure.

```sh
cmake -S . -B build
cmake --build build -j
```

The default build type is Release. Add `-DRV_WARNINGS_AS_ERRORS=ON` to build
with `-Werror`, as CI does.

## Running a program

The simulator runs flat binaries loaded at address 0, starting at address 0.
Prebuilt test programs are in `benchmarks/binaries/`:

```console
$ ./build/rv32i_simulator benchmarks/binaries/fibonacci.bin
exited with code 0; 247587 instructions retired
$ echo $?
0
```

The process exit status is the program's exit code (`a0 & 0xFF`), 1 if the
program stopped for any other reason, and 2 for usage or load errors. The stop
reason is always printed to stderr:

```console
$ ./build/rv32i_simulator --max-instructions 1000 benchmarks/binaries/fibonacci.bin
instruction limit reached at pc 0x0000004c; 1000 instructions retired
```

Options: `--max-instructions N`, `--memory-size BYTES` (default 1 MiB),
`--mode functional`, `--help` and `--version`.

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

## Testing

```sh
ctest --test-dir build --output-on-failure
```

There are 127 tests: unit tests for each component, end-to-end runs of the
three programs, and two smoke tests of the executable. The instruction
encodings used by the `execute()`, simulator and CLI tests are generated with
`llvm-mc` rather than written by hand; their assembly sources sit next to the
tests (`tests/unit/arch/*.s`, `tests/unit/sim/*.s`).

A sanitizer build:

```sh
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug \
      -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-sanitize-recover=all"
cmake --build build-asan -j && ctest --test-dir build-asan
```

## Test programs

| Program | Workload | Instructions retired |
|---|---|---|
| `sum_loop` | sums 1..1000 in a loop | 3,013 |
| `fibonacci` | naive recursive `fibonacci(20)` | 247,587 |
| `bubble_sort` | sorts 64 pseudo-random words | 19,502 |

Each program checks its own result and exits with 0 on success. They are
written in C (`benchmarks/programs/`) and compiled for plain RV32I, so they
avoid multiplication and division. The binaries are committed so the build
and CI do not need a RISC-V toolchain; `benchmarks/build.sh` rebuilds them
(set `LLVM_BIN` and `LLD_BIN` if LLVM is not in the Homebrew location), and
`benchmarks/binaries/TOOLCHAIN.txt` records the compiler version used.

## Roadmap

Done:

- RV32I decoder, register file, memory
- Pure `execute()` shared by all simulators
- Functional simulator with precise traps and an instruction limit
- Flat binary loader, command-line driver, self-checking test programs

Next:

- Five-stage pipeline datapath (IF, ID, EX, MEM, WB)
- Forwarding, load-use stalls and branch flushes, with cycle and stall counters
- Differential test: every program must leave identical registers and memory
  under both simulators
- Branch prediction: static not-taken baseline, then a 2-bit BHT with a BTB
- CPI, stall and prediction-accuracy results for the test programs

## Repository layout

```
include/rv/   public headers, one directory per namespace (isa, arch, mem, sim, io)
src/          implementation, mirroring include/rv/
apps/rvsim/   main.cpp for the command-line driver
tests/        GoogleTest unit and integration tests
benchmarks/   test programs: C sources, startup code, linker script, prebuilt binaries
```
