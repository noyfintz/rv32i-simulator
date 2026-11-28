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

# TAKEN_BRANCH
beq   x0, x0, 8
addi  x2, x0, 9
addi  x3, x0, 3
ebreak

# NOT_TAKEN_BRANCH
bne   x0, x0, 8
addi  x2, x0, 9
ebreak

# TAKEN_BRANCH_TO_NEXT_INSTRUCTION
beq   x0, x0, 4
addi  x2, x0, 9
ebreak

# JAL_SKIPS_ONE
jal   x1, 8
addi  x2, x0, 9
ebreak

# CALL_AND_RETURN
jal   x1, 12
addi  x10, x10, 1
ebreak
addi  x10, x0, 41
jalr  x0, 0(x1)

# ILLEGAL_ON_WRONG_PATH
jal   x0, 8
.word 0xffffffff
ebreak

# FLUSH_CANCELS_STALL
addi  x1, x0, 5
beq   x0, x0, 8
add   x2, x1, x1
addi  x3, x0, 3
ebreak

# COUNTDOWN_LOOP
addi  x1, x0, 3
addi  x2, x0, 0
add   x2, x2, x1
addi  x1, x1, -1
bne   x1, x0, -8
ebreak

# FETCH_PAST_END (loaded into an 8-byte memory)
addi  x1, x0, 1
addi  x2, x0, 2

# FETCH_FAULT_ON_WRONG_PATH (loaded into a 16-byte memory)
jal   x0, 12
ebreak
.word 0
jal   x0, -8

# LOAD_FAULT
addi  x5, x0, -4
addi  x6, x0, 123
lw    x6, 0(x5)

# STORE_FAULT
addi  x1, x0, -1
addi  x5, x0, 0x101
sw    x1, 0(x5)

# MISALIGNED_JUMP_TARGET
addi  x5, x0, 0x102
jalr  x1, 0(x5)

# STORE_IN_FLIGHT_AT_LIMIT
addi  x1, x0, 1
sw    x2, 256(x0)
ebreak

# UNKNOWN_SYSCALL
addi  x17, x0, 64
ecall

# CONSECUTIVE_WRITES_TO_ONE_REGISTER
addi  x1, x0, 1
addi  x1, x0, 2
add   x4, x1, x1
ebreak

# OPERANDS_FROM_TWO_SOURCES
addi  x1, x0, 5
addi  x3, x0, 7
add   x4, x1, x3
ebreak

# JALR_BASE_FROM_PREVIOUS_INSTRUCTION
addi  x1, x0, 12
jalr  x0, 0(x1)
addi  x4, x0, 9
ebreak

# LOAD_THEN_STORE_OF_LOADED_VALUE
lw    x1, 256(x0)
sw    x1, 260(x0)
ebreak

# LOAD_THEN_BRANCH
lw    x1, 256(x0)
beq   x1, x0, 8
addi  x4, x0, 9
ebreak

# LOAD_THEN_JALR
lw    x1, 256(x0)
jalr  x0, 0(x1)
addi  x4, x0, 9
ebreak

# LOAD_TWO_AHEAD_OF_USE
lw    x1, 256(x0)
addi  x3, x0, 3
add   x4, x1, x1
ebreak

# ALU_THEN_LOAD_TO_SAME_REGISTER
addi  x1, x0, 5
lw    x1, 256(x0)
add   x4, x1, x1
ebreak

# LOAD_USE_LOOP
addi  x1, x0, 3
lw    x3, 256(x0)
add   x4, x4, x3
addi  x1, x1, -1
bne   x1, x0, -12
ebreak

# LOAD_THEN_STORE_TO_LOADED_ADDRESS
lw    x1, 256(x0)
sw    x2, 0(x1)
ebreak

# STALL_BEHIND_STOPPING_INSTRUCTION
ebreak
lw    x1, 256(x0)
add   x2, x1, x1

# COUNTDOWN_FROM_FIVE
addi  x1, x0, 5
addi  x2, x0, 0
add   x2, x2, x1
addi  x1, x1, -1
bne   x1, x0, -8
ebreak

# JUMP_IN_LOOP
addi  x1, x0, 3
jal   x0, 8
addi  x4, x0, 9
addi  x1, x1, -1
bne   x1, x0, -12
ebreak

# BRANCH_BEHIND_STOP
ebreak
beq   x0, x0, 8
