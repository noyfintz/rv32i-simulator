# rv32i-simulator

[![CI](https://github.com/noyfintz/rv32i-simulator/actions/workflows/ci.yml/badge.svg)](https://github.com/noyfintz/rv32i-simulator/actions/workflows/ci.yml)

A RISC-V RV32I simulator in C++17, built as a personal project to learn
processor architecture.

The end goal is a cycle-accurate five-stage pipeline (IF, ID, EX, MEM, WB)
with forwarding, hazard detection and branch prediction, checked against a
simple instruction-level simulator. All of these are implemented; see the
[roadmap](#roadmap) for what is left.

## Motivation

After studying computer architecture during my Computer Science degree,
I wanted to get a better understanding of how processors work by building a simulator
from scratch.

I am particularly interested in how pipelining, data forwarding, hazard handling,
and branch prediction affect processor performance.

I started with a functional simulator to use as a reference model for checking
the correctness of the pipeline.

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
- **Five-stage pipeline** (IF, ID, EX, MEM, WB), in order and cycle by cycle,
  with [operand forwarding](#forwarding) and a one-cycle load-use stall.
  Forwarding can be turned off (`--no-forwarding`), in which case a dependent
  instruction waits in ID until its producer writes back. Fetch follows a
  [branch predictor](#branch-prediction) (a 2-bit BHT with a BTB, or static
  not-taken); each misprediction costs two cycles (the redirect penalty). The
  pipeline counts cycles, stalls, redirects and retired branch and jump
  predictions, and stops on exactly the same instruction with the same state
  as the functional simulator.
- **Differential test** that runs both simulators side by side and compares
  registers, PC and retired count after every instruction, plus memory and
  the stop details.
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
| `timing` pipeline registers | IF/ID, ID/EX, EX/MEM and MEM/WB; an invalid entry is a bubble. |
| `timing` hazard unit | Stateless functions that choose each EX operand's forwarding source and decide stalls in ID. |
| `predict` branch predictors | `BranchPredictor` interface; `NotTakenPredictor` and `BhtPredictor` (BHT + BTB); injected into the pipeline. |
| `sim::PipelineSim` | The five-stage pipeline, using the same decoder, `execute()` and memory helpers as the functional simulator. |
| `io` loader, `sim` CLI | Load a flat binary at address 0 and run it from the command line. |

### Pipeline

```
         IF ---IF/ID---> ID ---ID/EX---> EX ---EX/MEM---> MEM ---MEM/WB---> WB
     fetch at         decode,         execute(),       loads            register write,
     fetch_pc;        read registers, resolve next PC, (Memory)         stores, retire,
     next fetch =     stall on load-  train predictor                   stops,
     prediction       use hazards       ^      ^                         statistics
       ^                                |      |
       |                                |      +-- MEM/WB -> EX (producer in WB, incl. load data)
       |                                +--------- EX/MEM -> EX (producer in MEM, not a load)
       |                                  |
       +------------- redirect -----------+   next PC != predicted: squash ID and IF
```

Each cycle computes the next pipeline registers from the current ones,
evaluating WB first and IF last, so WB writes the register file before ID
reads it. Memory is ideal: one cycle per access and separate fetch, load and
store ports, so there are no structural stalls.

Self-modifying code is not supported. An instruction fetched before an older
store overwrites it runs with the old encoding, which can differ from the
functional simulator. RISC-V requires `FENCE.I` (the Zifencei extension) for
code that modifies itself, and it is not implemented.

### Forwarding

Every source operand is used in EX: ALU inputs, the load and store address,
store data, branch comparisons and the JALR base. So all forwarding goes into
EX:

| Path | Producer is in, during the consumer's EX cycle | Value forwarded | Destination |
|---|---|---|---|
| EX/MEM → EX | EX/MEM (it executed in the previous cycle) | its ALU result, link address or LUI/AUIPC value; **not a load**, whose data is only read in MEM | rs1 and rs2 of the instruction in EX |
| MEM/WB → EX | MEM/WB (being written back this cycle) | its result, including loaded data | rs1 and rs2 of the instruction in EX |
| register file | already written back | value read in ID (WB writes the register file before ID reads it) | — |

Without stalls, these positions correspond to producers one, two, and three
or more instructions ahead. When both EX/MEM and MEM/WB write the consumer's
register, EX/MEM wins because it holds the younger value. `x0` is never
forwarded.

**Load-use stall.** If the instruction in ID reads a register written by a
load in ID/EX, it waits one cycle in ID. This covers every use: an ALU
operand, a load or store address, store data, a branch operand or a JALR
base. After the stall the load is in MEM/WB when the consumer reaches EX, and
its data is forwarded from there. A load that is already in EX/MEM while the
consumer is in ID needs no stall.

**Not implemented:**

- A MEM/WB → MEM path for store data. It would remove the stall in `lw x1;
  sw x1, ...` (common in copy loops) by handing the loaded value to the store
  in MEM. It is left out to keep a single stall rule; that pair costs one
  cycle.
- Forwarding into ID. It isn't needed, because branches resolve in EX.

**Redirect penalty.** IF fetches from the predicted next PC. A redirect
happens when an instruction resolves a different next PC in EX than the one
predicted for it. The two younger instructions (in ID and being fetched) are
squashed, so each redirect costs two cycles. A correctly predicted taken
branch or jump costs nothing.

With `--no-forwarding` the pipeline uses no forwarding paths: an instruction
waits in ID until its producer has written back, up to two stall cycles.

### Branch prediction

IF knows only the PC of the instruction it fetches, so the predictor works
from the PC alone and returns the next fetch address. Two predictors are
available (`--predictor`):

- **`not-taken`**: always pc + 4. Every jump or taken branch whose target is not
  pc + 4 is a misprediction. This is the earlier baseline.
- **`bht`** (default): a branch history table for direction and a branch
  target buffer for targets.

| Structure | Entries | Index | Contents | Initial state |
|---|---|---|---|---|
| BHT | 256 two-bit saturating counters | `(pc >> 2) mod 256` | 0 strongly not taken … 3 strongly taken; taken if ≥ 2 | 1, weakly not taken |
| BTB | 64, direct-mapped | `(pc >> 2) mod 64` | valid bit, full-PC tag, target, kind (branch, JAL or JALR) | all invalid |

Sizes are constructor parameters (powers of two); the CLI uses the defaults.

Prediction for the instruction at `pc`:

1. BTB miss (no valid entry with tag `pc`): predict pc + 4. This covers every
   non-control instruction, because only taken control instructions are ever
   inserted.
2. BTB hit on a JAL or JALR: predict the stored target.
3. BTB hit on a conditional branch: predict the stored target if the BHT
   counter is ≥ 2, otherwise pc + 4.

Training happens in EX, when a control instruction resolves without a trap
(a trapping one never retires, so it does not train the predictor). A
conditional branch moves its counter up if taken and down if not, saturating
at 0 and 3. A taken branch or jump writes its BTB entry, replacing whatever
was in that slot. EX is evaluated before IF in each cycle, so a prediction in
the same cycle already sees the update.

**Aliasing.** The BHT is untagged: branches whose `pc >> 2` matches in the low
8 bits share one counter and can disturb each other. The BTB stores the full
PC as its tag, so an entry never matches a different instruction; a conflict
only evicts the older entry.

**Counter behaviour.** A 2-bit counter has hysteresis. In a strong state (0
or 3) one outcome against the prediction only weakens it, and the prediction
changes after two consecutive opposite outcomes. In a weak state (1 or 2) a
single opposite outcome changes it. So a loop branch that is taken many times
and then falls through once keeps predicting taken when the loop runs again.
A branch whose outcome alternates every time can be mispredicted on every
execution, for example starting from the weakly not-taken initial state.

**Limitations.** JALR is predicted with its last target; there is no return
address stack, so a function returning to different callers mispredicts.
There is no global or per-branch history, so the counter cannot learn
patterns beyond the recent direction of each branch. A wrong prediction never
affects results, only cycles; the differential test checks all four
combinations of forwarding and predictor.

Design decisions:

- **Computing is separate from committing.** `execute()` only describes what
  an instruction would do. The functional simulator commits immediately; the
  pipeline commits in WB, the only stage that changes registers, memory or the
  architectural PC. Squashing a wrong-path instruction means it never reaches
  WB.
- **Stores write memory in WB, not MEM.** With single-cycle memory this costs
  no cycles, and it keeps WB the only commit point, so stopping at any point
  (a trap, a fault or the instruction limit) leaves exactly the state after
  the last retired instruction.
- **Traps are precise.** A trapping or faulting instruction does not retire
  and changes nothing, and no younger instruction commits any effect. In the
  pipeline, traps and faults (including fetch faults, which travel down the
  pipeline as a token) act only when they reach WB, so a fault on a squashed
  wrong path never stops the program.
- **`arch` knows nothing about time.** Cycles and pipeline registers live in
  `timing` and `sim::PipelineSim`, so the instruction semantics are shared
  rather than reimplemented.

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

With `--mode pipeline` the same program runs on the pipeline, which also
reports cycles, CPI and prediction statistics. `--no-forwarding` and
`--predictor not-taken` select the simpler configurations:

```console
$ ./build/rv32i_simulator --mode pipeline benchmarks/binaries/fibonacci.bin
exited with code 0; 247587 instructions retired; 269492 cycles, CPI 1.09; branches 21891, mispredicted 10944 (accuracy 50.01%); jumps 21894, mispredicted 6 (accuracy 99.97%)
$ ./build/rv32i_simulator --mode pipeline --no-forwarding --predictor not-taken benchmarks/binaries/fibonacci.bin
exited with code 0; 247587 instructions retired; 384736 cycles, CPI 1.55; branches 21891, mispredicted 8361 (accuracy 61.81%); jumps 21894, mispredicted 21894 (accuracy 0.00%)
```

Options: `--mode functional|pipeline`, and for the pipeline only
`--no-forwarding` and `--predictor bht|not-taken`; `--max-instructions N`,
`--memory-size BYTES` (default 1 MiB), `--help` and `--version`.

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

There are 262 tests: unit tests for each component (including the hazard
unit and both predictors), cycle-exact pipeline tests with and without
forwarding and with each predictor (fill, stalls, forwarding paths,
mispredictions, faults, split and resumed runs), the differential test in all
four configurations, end-to-end runs of the three programs, and five smoke
tests of the executable. The instruction encodings used by the `execute()`,
simulator and CLI tests are generated with `llvm-mc` rather than written by
hand; their assembly sources sit next to the tests (`tests/unit/arch/*.s`,
`tests/unit/sim/*.s`, `tests/support/*.s`).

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

Pipeline cycles (CPI) in the four configurations, from the same executable
and binaries:

| Program | no forwarding, not-taken | no forwarding, BHT | forwarding, not-taken | forwarding, BHT |
|---|---|---|---|---|
| `sum_loop` | 7,034 (2.33) | 5,040 (1.67) | 5,021 (1.67) | 3,027 (1.00) |
| `fibonacci` | 384,736 (1.55) | 346,126 (1.40) | 308,102 (1.24) | 269,492 (1.09) |
| `bubble_sort` | 34,883 (1.79) | 33,187 (1.70) | 24,454 (1.25) | 22,046 (1.13) |

Next-PC prediction accuracy, the share of retired branches (or jumps) whose
predicted next PC was correct (the same with and without forwarding):

| Program | branches | not-taken | BHT | jumps | not-taken | BHT |
|---|---|---|---|---|---|---|
| `sum_loop` | 1,001 | 0.20% | 99.80% | 2 | 0.00% | 0.00% |
| `fibonacci` | 21,891 | 61.81% | 50.01% | 21,894 | 0.00% | 99.97% |
| `bubble_sort` | 4,285 | 62.29% | 82.82% | 329 | 0.00% | 98.48% |

Observations from these measurements:

- In `sum_loop` the BHT mispredicts 2 of 1,001 branches, against 999 with
  not-taken.
- With the BHT, jump accuracy is 99.97% in `fibonacci` and 98.48% in
  `bubble_sort`, against 0% with not-taken. In `sum_loop` both of its 2 jumps run only once,
  so the BTB has nothing to learn from.
- In `fibonacci` the BHT's conditional-branch accuracy (50.01%) is lower than
  not-taken's (61.81%): 10,944 against 8,361 mispredicted branches. Its cycle
  count is still lower (269,492 against 308,102 with forwarding), because jump
  mispredictions drop from 21,894 to 6. I have not analysed which branches
  cause the lower branch accuracy.

To reproduce:

```sh
for program in sum_loop fibonacci bubble_sort; do
  for forwarding in "" --no-forwarding; do
    for predictor in not-taken bht; do
      ./build/rv32i_simulator --mode pipeline $forwarding --predictor $predictor \
          benchmarks/binaries/$program.bin
    done
  done
done
```

Cycles beyond one per retired instruction come from: the four cycles it takes
to fill the pipeline; the stopping instruction (here the exiting `ECALL`),
which goes through all five stages and takes one more cycle but does not
retire; data-hazard stalls; and the two-cycle redirect penalty. With
forwarding the stalls are load-use stalls only.

The pipeline's `stall_cycles` counter counts cycles in which ID held an
instruction because of a data hazard. That is not always the number of extra
cycles: an instruction behind the stopping instruction can stall in ID in the
last cycles, which is counted even though it never retires and delays nothing.
This happens for `sum_loop` and `fibonacci` without forwarding, where one such
stall cycle is counted behind the exiting `ECALL`. Likewise, `flushes` counts
redirects in EX, which can include one by an instruction that never retires;
the branch and jump statistics count retired instructions only, in WB.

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
- Five-stage pipeline without forwarding: dependency stalls, fetch at pc + 4
  with a flush on each redirect, precise stops, cycle/stall/flush counters
- Differential test against the functional simulator
- Forwarding from EX/MEM and MEM/WB with a one-cycle load-use stall,
  switchable with `--no-forwarding`; differential test in both configurations
- Branch prediction: static not-taken and a 2-bit BHT with a direct-mapped
  BTB, selectable with `--predictor`; differential test in all four
  configurations; CPI and accuracy results above

Next:

- An architecture document with a pipeline diagram, and a first tagged release

## Repository layout

```
include/rv/   public headers, one directory per namespace (isa, arch, mem, sim, io, timing, predict)
src/          implementation, mirroring include/rv/
apps/rvsim/   main.cpp for the command-line driver
tests/        GoogleTest unit and integration tests
benchmarks/   test programs: C sources, startup code, linker script, prebuilt binaries
```
