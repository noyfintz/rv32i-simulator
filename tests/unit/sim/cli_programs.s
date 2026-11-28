# Source of the ENCODED_* constants in test_cli.cpp. Not part of the build.
#
# Regenerate (LLVM with the RISC-V backend, e.g. Homebrew llvm):
#   /opt/homebrew/opt/llvm/bin/llvm-mc --triple=riscv32 --show-encoding \
#       tests/unit/sim/cli_programs.s

addi  x17, x0, 93
addi  x10, x0, 42
addi  x10, x0, 0x1ff
ecall
jal   x0, 0
ebreak
addi  x10, x0, 21
add   x10, x10, x10
addi  x1, x0, 5
addi  x2, x0, 0
add   x2, x2, x1
addi  x1, x1, -1
bne   x1, x0, -8
