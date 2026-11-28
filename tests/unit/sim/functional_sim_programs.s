# Source of the ENCODED_* constants in test_functional_sim.cpp. Not part of the build.
#
# Regenerate (LLVM with the RISC-V backend, e.g. Homebrew llvm):
#   /opt/homebrew/opt/llvm/bin/llvm-mc --triple=riscv32 --show-encoding \
#       tests/unit/sim/functional_sim_programs.s
#
# llvm-mc prints each encoding as little-endian bytes: [0x93,0x00,0x50,0x00]
# is the word 0x00500093. Branch and jump operands are byte offsets from the
# instruction's own PC.

# Straight-line ALU
addi  x1, x0, 5
addi  x2, x1, -7
addi  x0, x0, 1

# Store, then load back with sign and zero extension
addi  x1, x0, 0x80
addi  x5, x0, 0x100
sb    x1, 0(x5)
lb    x2, 0(x5)
lbu   x3, 0(x5)
sw    x2, 4(x5)
lw    x4, 4(x5)

# Countdown loop: x2 = 3 + 2 + 1
addi  x1, x0, 3
addi  x2, x0, 0
add   x2, x2, x1
addi  x1, x1, -1
bne   x1, x0, -8

# Call and return
jal   x1, 12
addi  x10, x10, 1
addi  x10, x0, 41
jalr  x0, 0(x1)

# Exit and syscalls (a7 = x17, a0 = x10)
addi  x17, x0, 93
addi  x10, x0, 42
addi  x10, x0, 7
addi  x10, x0, -1
addi  x17, x0, 64
ecall
ebreak

# Misaligned jump target
addi  x5, x0, 0x102
jalr  x1, 0(x5)

# Memory faults
addi  x5, x0, -4
addi  x6, x0, 123
lw    x6, 0(x5)
addi  x1, x0, -1
addi  x5, x0, 0x101
sw    x1, 0(x5)
jal   x0, 64

# Halfword store, then load back with sign and zero extension
addi  x1, x0, -2
addi  x6, x0, 0x7ff
sh    x1, 0(x5)
sh    x6, 2(x5)
lh    x2, 0(x5)
lhu   x3, 0(x5)
lh    x4, 2(x5)

# PC-relative result from a non-zero entry PC
auipc x7, 0

# Infinite loop
jal   x0, 0
