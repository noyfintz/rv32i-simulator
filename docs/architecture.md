# Architecture

This document describes the design of the RV32I simulator (v0.1.0): how the
two simulators share one implementation of the ISA, how the five-stage
pipeline is organised, how it stays architecturally correct, and what it
measures. Build and usage instructions are in the [README](../README.md).

## Two simulators, one set of semantics

| Layer | Namespace | Responsibility |
|---|---|---|
| Decode | `isa` | 32-bit word to `DecodedInstr`; invalid encodings become one illegal record |
| Semantics | `arch` | pure `execute()`: decoded instruction + operand values → `ExecResult` (rd value, memory access, next PC, trap); `RegisterFile` with `x0` hardwired |
| Memory | `mem` | flat little-endian memory; aligned accesses only; validates before writing |
| Drivers | `sim` | `FunctionalSim` (one instruction at a time) and `PipelineSim` (cycle by cycle); shared trap and memory-access helpers; CLI |
| Timing | `timing` | pipeline registers and the stateless hazard unit |
| Prediction | `predict` | `BranchPredictor` interface, `NotTakenPredictor`, `BhtPredictor` |

`execute()` never touches registers or memory; it only describes what an
instruction would do. `FunctionalSim` commits that description immediately.
`PipelineSim` calls the same function in EX and commits the result later, in
WB. Because the instruction semantics exist once, the two simulators can only
differ in timing, and the differential test checks that they never differ in
architectural state.

## Pipeline

```mermaid
flowchart LR
    PRED[["Branch predictor<br/>BHT: 256 x 2-bit counters<br/>BTB: 64 entries, direct-mapped"]]
    IF["IF<br/>fetch at fetch_pc"]
    IFID["IF/ID"]
    ID["ID<br/>decode, read registers"]
    IDEX["ID/EX"]
    EX["EX<br/>execute(), resolve next PC"]
    EXMEM["EX/MEM"]
    MEM["MEM<br/>loads"]
    MEMWB["MEM/WB"]
    WB["WB<br/>commit: registers, stores,<br/>PC, retirement, stops"]
    HU{{"Hazard unit<br/>forwarding sources,<br/>load-use stall"}}

    IF --> IFID --> ID --> IDEX --> EX --> EXMEM --> MEM --> MEMWB --> WB
    PRED -- "predicted next PC" --> IF
    EX -- "train (trap-free control instructions)" --> PRED
    EX == "misprediction: redirect fetch,<br/>squash ID and IF" ==> IF
    EXMEM -. "EX/MEM to EX (not loads)" .-> EX
    MEMWB -. "MEM/WB to EX (incl. load data)" .-> EX
    HU -. "operand sources" .-> EX
    HU -. "stall: hold IF/ID, bubble into ID/EX" .-> ID
```

| Stage | Work | Writes pipeline register |
|---|---|---|
| IF | fetch the word at `fetch_pc`; ask the predictor for the next fetch address | IF/ID: pc, raw word, predicted next PC (or a fetch-fault token) |
| ID | decode; read rs1/rs2; stall decision | ID/EX: decoded instruction, operand values, predicted next PC |
| EX | forward operands, `execute()`, compare the resolved next PC with the prediction, train the predictor | EX/MEM: `ExecResult`, mispredicted flag |
| MEM | perform loads (and record a load fault) | MEM/WB: result with the extended load value |
| WB | commit or stop | — |

Each cycle builds the next pipeline registers from the current ones,
evaluating WB first and IF last. So WB writes the register file before ID
reads it in the same cycle, and a predictor update in EX is visible to IF's
prediction in the same cycle. An invalid pipeline-register entry is a bubble.

### Commit model

WB is the only stage that changes architectural state: register writes,
stores, the architectural PC, retirement and stops. Stores write memory in WB
rather than MEM. With single-cycle memory this costs no cycles, and it means
that any stop (a trap, a fault or the instruction limit) leaves exactly the
state after the last retired instruction. Squashing an instruction therefore
needs no undo: it simply never reaches WB. A run stopped at the instruction
limit can be resumed; the in-flight instructions are kept.

### Data hazards and forwarding

All source operands are used in EX (ALU inputs, load and store addresses,
store data, branch operands, the JALR base), so forwarding goes into EX.

| Path | Producer is in, during the consumer's EX cycle | Value |
|---|---|---|
| EX/MEM to EX | EX/MEM | ALU result, link address or LUI/AUIPC value; not a load |
| MEM/WB to EX | MEM/WB | result, including loaded data |
| register file | already written back | value read in ID |

EX/MEM wins when both write the consumer's register; `x0` is never
forwarded. A load in ID/EX whose result the instruction in ID needs causes a
one-cycle **load-use stall**; afterwards the value comes from MEM/WB. Without
forwarding (`--no-forwarding`), an instruction waits in ID until its
producer has written back, up to two stall cycles. The hazard unit is a set
of pure functions of the current pipeline registers.

### Branch prediction and misprediction recovery

IF knows only the PC, so the predictor maps a PC to a next fetch address:

- **not-taken**: always pc + 4.
- **BHT** (default): a 2-bit saturating counter per BHT entry predicts the
  direction (taken if ≥ 2, initial value 1); the BTB holds a full-PC tag, the
  target and the kind (branch, JAL, JALR). A BTB miss predicts pc + 4; a hit
  on a jump predicts its last target; a hit on a branch predicts the target
  if the counter says taken. Both tables are indexed by `(pc >> 2)` modulo
  their size. The BHT is untagged, so branches can share a counter
  (aliasing); full BTB tags rule out false hits.

EX trains the predictor with each trap-free control instruction. If the
resolved next PC differs from the predicted one, fetch is redirected and the
two younger instructions (in ID and being fetched) are squashed: a two-cycle
penalty per misprediction. A correctly predicted taken branch or jump costs
nothing.

A 2-bit counter has hysteresis: in a strong state one opposite outcome only
weakens it, and two in a row change the prediction; in a weak state one
outcome changes it.

### Precise stops

Traps (ECALL, EBREAK, illegal instructions, misaligned jump targets) and
memory faults travel down the pipeline with their instruction and act in WB,
in program order. A fetch fault becomes a token carrying the faulting PC;
fetching is suspended until a redirect. A trap or fault on a squashed wrong
path therefore never stops the program. The ECALL exit convention
(`a7 = 93`, exit code in `a0`) is evaluated in WB from the register file.

## Testing

- **Differential test**: each test program runs on `FunctionalSim` and on
  `PipelineSim` in lock-step, in all four configurations (forwarding on or
  off, BHT or not-taken). After every retired instruction the registers, PC
  and retired count must match; memory is compared every 1,000 instructions
  and at the stop, together with every detail of the stop reason.
- **Cycle-exact tests** pin the timing of fill, stalls, each forwarding path,
  redirects, prediction and fault handling with small programs.
- **Unit tests** cover each component, including the hazard unit and both
  predictors. Instruction encodings in the tests are generated with `llvm-mc`.
- CI builds and tests in Release with `-Werror` using GCC and Clang; every
  change was also tested in Debug with AddressSanitizer and
  UndefinedBehaviorSanitizer.

## Results

The three test programs (`benchmarks/programs/`), run on the pipeline in all
four configurations. The baseline is the original pipeline: no forwarding,
not-taken prediction.

| Program | Configuration | Cycles | CPI | Stall cycles | Flushes | Branch accuracy | Jump accuracy | Cycles vs. baseline |
|---|---|---|---|---|---|---|---|---|
| `sum_loop` | no forwarding, not-taken (baseline) | 7,034 | 2.33 | 2,015 | 1,001 | 0.20% | 0.00% | — |
| | no forwarding, BHT | 5,040 | 1.67 | 2,015 | 4 | 99.80% | 0.00% | −28.3% |
| | forwarding, not-taken | 5,021 | 1.67 | 1 | 1,001 | 0.20% | 0.00% | −28.6% |
| | forwarding, BHT | 3,027 | 1.00 | 1 | 4 | 99.80% | 0.00% | −57.0% |
| `fibonacci` | no forwarding, not-taken (baseline) | 384,736 | 1.55 | 76,635 | 30,255 | 61.81% | 0.00% | — |
| | no forwarding, BHT | 346,126 | 1.40 | 76,635 | 10,950 | 50.01% | 99.97% | −10.0% |
| | forwarding, not-taken | 308,102 | 1.24 | 0 | 30,255 | 61.81% | 0.00% | −19.9% |
| | forwarding, BHT | 269,492 | 1.09 | 0 | 10,950 | 50.01% | 99.97% | −30.0% |
| `bubble_sort` | no forwarding, not-taken (baseline) | 34,883 | 1.79 | 11,486 | 1,945 | 62.29% | 0.00% | — |
| | no forwarding, BHT | 33,187 | 1.70 | 12,198 | 741 | 82.82% | 98.48% | −4.9% |
| | forwarding, not-taken | 24,454 | 1.25 | 1,057 | 1,945 | 62.29% | 0.00% | −29.9% |
| | forwarding, BHT | 22,046 | 1.13 | 1,057 | 741 | 82.82% | 98.48% | −36.8% |

Retired instructions: 3,013 (`sum_loop`), 247,587 (`fibonacci`), 19,502
(`bubble_sort`), identical in every configuration. Branches retired: 1,001,
21,891 and 4,285; jumps retired: 2, 21,894 and 329.

**Definitions.**

- **CPI**: cycles / retired instructions.
- **Stall cycles**: cycles in which ID held an instruction because of a data
  hazard. This can include an instruction behind the stopping instruction,
  so it is not necessarily the number of extra cycles.
- **Flushes**: redirects in EX. In all twelve runs it equals the number of
  mispredicted branches plus mispredicted jumps.
- **Branch / jump accuracy**: next-PC prediction accuracy, the share of
  retired conditional branches (or JAL/JALR) whose predicted next PC was
  correct.
- **Cycles vs. baseline**: change in cycles relative to the baseline row of
  the same program.

**Observations.**

- Forwarding removes all stalls in `fibonacci` and all but one in `sum_loop`;
  the remaining stalls are load-use stalls.
- With the BHT, `sum_loop` mispredicts 2 of 1,001 branches, against 999 with
  not-taken.
- In `fibonacci` the BHT's branch accuracy (50.01%) is lower than
  not-taken's (61.81%), but jump mispredictions drop from 21,894 to 6 and
  the cycle count is lower. Which branches cause the lower branch accuracy
  has not been analysed.
- In `bubble_sort` without forwarding, the BHT configuration has more stall
  cycles than not-taken (12,198 against 11,486). This has not been analysed.

**Reproducing.** Cycles, CPI and accuracy are printed by the CLI:

```sh
for program in sum_loop fibonacci bubble_sort; do
  for forwarding in --no-forwarding ""; do
    for predictor in not-taken bht; do
      ./build/rv32i_simulator --mode pipeline $forwarding --predictor $predictor \
          benchmarks/binaries/$program.bin
    done
  done
done
```

Stall cycles and flushes are available through `PipelineSim::counters()`.
This program prints every counter for all twelve runs (save it as
`pipeline_counters.cpp` in the repository root, after building):

```cpp
#include <cstdio>
#include <string>

#include "rv/io/loader.hpp"
#include "rv/predict/branch_predictor.hpp"
#include "rv/sim/pipeline_sim.hpp"

int main() {
    std::printf("program forwarding predictor retired cycles stalls flushes "
                "branches branch_mispredictions jumps jump_mispredictions\n");
    for (const char* program : {"sum_loop", "fibonacci", "bubble_sort"}) {
        for (const bool forwarding : {false, true}) {
            for (const char* predictor : {"not-taken", "bht"}) {
                rv::mem::Memory memory;
                rv::io::load_flat_binary(memory,
                                         std::string("benchmarks/binaries/") + program + ".bin");
                rv::sim::PipelineConfig config;
                config.forwarding = forwarding;
                rv::sim::PipelineSim sim(memory, 0, config, rv::predict::make_predictor(predictor));
                sim.run();
                const rv::sim::PipelineCounters& c = sim.counters();
                std::printf("%s %s %s %llu %llu %llu %llu %llu %llu %llu %llu\n", program,
                            forwarding ? "on" : "off", predictor,
                            static_cast<unsigned long long>(sim.instructions_retired()),
                            static_cast<unsigned long long>(c.cycles),
                            static_cast<unsigned long long>(c.stall_cycles),
                            static_cast<unsigned long long>(c.flushes),
                            static_cast<unsigned long long>(c.branches),
                            static_cast<unsigned long long>(c.branch_mispredictions),
                            static_cast<unsigned long long>(c.jumps),
                            static_cast<unsigned long long>(c.jump_mispredictions));
            }
        }
    }
}
```

```sh
c++ -std=c++17 -O2 -Iinclude pipeline_counters.cpp build/librv_core.a -o pipeline_counters
./pipeline_counters
```

## Assumptions and limitations

- **Ideal memory**: every access takes one cycle; fetch, load and store use
  independent ports, so there are no structural stalls and no caches.
- **In-order, single issue**: at most one instruction retires per cycle.
- **RV32I only**: no M, A, F, D or C extensions; CSR instructions decode as
  illegal. The only system call is exit (`a7 = 93`).
- **No self-modifying code**: an instruction fetched before an older store
  overwrites it runs with the old encoding (`FENCE.I` is not implemented).
- **Flat binaries only**: loaded and started at address 0; ELF files are
  rejected.
- **Branch prediction**: no global or per-branch history and no return
  address stack; JALR uses its last target.
- **Counters**: stall cycles and flushes can include work done for an
  instruction that never retires because an older one stops the run.
- **Test programs**: three small self-checking C programs; the results
  describe these programs, not general workloads.
