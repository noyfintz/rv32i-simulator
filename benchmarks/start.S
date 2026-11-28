# Program entry: calls main and exits with its return value (a7 = 93, exit).
#
# Execution-environment assumptions (provided by rv::sim::FunctionalSim):
#  - sp is initialised to the top of memory, 16-byte aligned;
#  - memory starts zeroed, so .bss needs no clearing;
#  - gp is unused (programs are linked without relaxation).

    .section .text.start, "ax"
    .globl _start
_start:
    call  main
    li    a7, 93
    ecall
