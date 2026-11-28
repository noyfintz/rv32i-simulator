#!/bin/sh
# Rebuilds the prebuilt benchmark binaries in benchmarks/binaries/.
#
# Requires LLVM with the RISC-V backend and LLD. Defaults to Homebrew paths;
# override with LLVM_BIN and LLD_BIN. Not used by the normal build or CI:
# the binaries are committed as test fixtures.
#
# Fails if a program uses an instruction outside the RV32I subset that the
# simulator implements.
set -eu

LLVM_BIN=${LLVM_BIN:-/opt/homebrew/opt/llvm/bin}
LLD_BIN=${LLD_BIN:-/opt/homebrew/opt/lld/bin}
CLANG="$LLVM_BIN/clang"
OBJCOPY="$LLVM_BIN/llvm-objcopy"
OBJDUMP="$LLVM_BIN/llvm-objdump"
LINKER="$LLD_BIN/ld.lld"

ROOT=$(cd "$(dirname "$0")" && pwd)
OUTPUT="$ROOT/binaries"
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

for tool in "$CLANG" "$OBJCOPY" "$OBJDUMP" "$LINKER"; do
    [ -x "$tool" ] || { echo "error: $tool not found (set LLVM_BIN / LLD_BIN)" >&2; exit 1; }
done

# -mno-relax: no gp-relative relaxation. -fno-builtin: no implicit memcpy/memset calls.
CFLAGS="--target=riscv32-unknown-elf -march=rv32i -mabi=ilp32 -mno-relax -O2
        -ffreestanding -fno-builtin -nostdlib -fno-unwind-tables -fno-asynchronous-unwind-tables"

# RV32I instructions the simulator implements (FENCE, ECALL and EBREAK included).
RV32I_MNEMONICS="lui auipc jal jalr beq bne blt bge bltu bgeu lb lh lw lbu lhu sb sh sw
    addi slti sltiu xori ori andi slli srli srai add sub sll slt sltu xor srl sra or and
    fence ecall ebreak"

mkdir -p "$OUTPUT"
# shellcheck disable=SC2086
"$CLANG" $CFLAGS -c "$ROOT/start.S" -o "$WORK/start.o"

for source in "$ROOT"/programs/*.c; do
    name=$(basename "$source" .c)
    # shellcheck disable=SC2086
    "$CLANG" $CFLAGS -c "$source" -o "$WORK/$name.o"
    "$LINKER" -T "$ROOT/link.ld" "$WORK/start.o" "$WORK/$name.o" -o "$WORK/$name.elf"

    # Disassemble to a file, not a pipe, so set -e sees an objdump failure
    # (POSIX sh has no pipefail). An empty list would make the check vacuous.
    "$OBJDUMP" -d --no-show-raw-insn -M no-aliases "$WORK/$name.elf" > "$WORK/$name.dis"
    awk -F'\t' '/^ +[0-9a-f]+:/ { split($2, field, " "); print field[1] }' "$WORK/$name.dis" |
        sort -u > "$WORK/$name.mnemonics"
    if [ ! -s "$WORK/$name.mnemonics" ]; then
        echo "error: no instructions found in the disassembly of $name" >&2
        exit 1
    fi
    for mnemonic in $(cat "$WORK/$name.mnemonics"); do
        case " $(echo $RV32I_MNEMONICS) " in
            *" $mnemonic "*) ;;
            *) echo "error: $name uses unsupported instruction '$mnemonic'" >&2; exit 1 ;;
        esac
    done

    "$OBJCOPY" -O binary "$WORK/$name.elf" "$OUTPUT/$name.bin"
    chmod 644 "$OUTPUT/$name.bin"
    echo "built $name.bin ($(wc -c < "$OUTPUT/$name.bin" | tr -d ' ') bytes)"
done

{
    echo "Benchmark binaries were built by benchmarks/build.sh with:"
    "$CLANG" --version | head -n 1
    "$LINKER" --version
} > "$OUTPUT/TOOLCHAIN.txt"
