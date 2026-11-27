# Source of the ENCODED_* constants in test_execute.cpp. Not part of the build.
#
# Regenerate (LLVM with the RISC-V backend, e.g. Homebrew llvm):
#   /opt/homebrew/opt/llvm/bin/llvm-mc --triple=riscv32 --show-encoding \
#       tests/unit/arch/execute_encodings.s
#
# llvm-mc prints each encoding as little-endian bytes: [0xb3,0x81,0x20,0x00]
# is the word 0x002081b3. Branch and jump operands are byte offsets from the
# instruction's own PC.

# Register ALU
add   x3, x1, x2
sub   x3, x1, x2
and   x3, x1, x2
or    x3, x1, x2
xor   x3, x1, x2
slt   x3, x1, x2
sltu  x3, x1, x2
sll   x3, x1, x2
srl   x3, x1, x2
sra   x3, x1, x2

# Immediate ALU
addi  x1, x2, -1
addi  x0, x0, 1
xori  x1, x2, -1
andi  x1, x2, -16
ori   x1, x2, 0x7f0
slti  x1, x2, -1
sltiu x1, x2, -1
slli  x1, x2, 4
srli  x1, x2, 4
srai  x1, x2, 4
srai  x1, x2, 0
srai  x1, x2, 31

# Upper immediates
lui   x1, 0xfffff
lui   x1, 0x12345
auipc x1, 1
auipc x1, 0xfffff

# Branches
beq   x1, x2, -8
bne   x1, x2, -8
blt   x1, x2, -8
bge   x1, x2, -8
bltu  x1, x2, -8
bgeu  x1, x2, -8
beq   x1, x2, 6

# Jumps
jal   x1, 16
jal   x1, -4
jal   x1, 6
jalr  x1, -4(x2)
jalr  x1, 0(x1)
jalr  x1, 0(x2)

# Loads and stores
lb    x10, -4(x11)
lh    x10, -4(x11)
lw    x10, -4(x11)
lbu   x10, -4(x11)
lhu   x10, -4(x11)
sb    x12, -4(x11)
sh    x12, -4(x11)
sw    x12, -4(x11)

# System
fence
ecall
ebreak
unimp
