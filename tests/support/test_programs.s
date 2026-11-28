# Source of the encodings in test_programs.hpp. Not part of the build.
#
# Regenerate (LLVM with the RISC-V backend, e.g. Homebrew llvm):
#   /opt/homebrew/opt/llvm/bin/llvm-mc --triple=riscv32 --show-encoding \
#       tests/support/test_programs.s
#
# Branch and jump operands are byte offsets from the instruction's own PC.

# INDEPENDENT_ADDS
addi  x1, x0, 1
addi  x2, x0, 2
addi  x3, x0, 3
addi  x4, x0, 4
ebreak

# CONSUMER_THREE_BEHIND_PRODUCER
addi  x1, x0, 5
addi  x2, x0, 2
addi  x3, x0, 3
add   x4, x1, x1
ebreak

# STORE_THEN_LOAD
sw    x0, 256(x0)
lw    x2, 256(x0)
ebreak

# STORE_BEHIND_BREAKPOINT
addi  x1, x0, 7
ebreak
sw    x1, 256(x0)

# EXIT_42
addi  x17, x0, 93
addi  x10, x0, 42
ecall

# ILLEGAL_AFTER_ADD
addi  x1, x0, 5
.word 0xffffffff

# DEPENDENT_PAIR
addi  x1, x0, 5
add   x2, x1, x1
ebreak

# CONSUMER_TWO_BEHIND_PRODUCER
addi  x1, x0, 5
addi  x3, x0, 3
add   x2, x1, x1
ebreak

# STORE_DATA_DEPENDENCY
addi  x1, x0, 7
sw    x1, 256(x0)
ebreak

# BRANCH_OPERAND_DEPENDENCY
addi  x1, x0, 1
beq   x1, x0, 8
addi  x2, x0, 9
ebreak

# X0_NEVER_STALLS
addi  x0, x0, 1
add   x2, x0, x0
ebreak

# LOAD_USE
lw    x1, 256(x0)
add   x2, x1, x1
ebreak
