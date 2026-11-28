#include "rv/arch/execute.hpp"

#include <cassert>
#include <stdexcept>
#include <string>

namespace rv::arch {
    namespace {
        using isa::DecodedInstr;
        using isa::Op;

        constexpr uint32_t SIGN_BIT = 0x80000000u;
        constexpr uint32_t SHIFT_AMOUNT_MASK = 0x1F;
        constexpr uint32_t INSTRUCTION_ALIGNMENT_MASK = 0x3;

        // ------------------------------------------------------------------
        // Bit manipulation: unsigned operations only, so nothing depends on
        // implementation-defined signed conversions or shifts in C++17.
        // ------------------------------------------------------------------

        // An invalid width is a simulator bug: throws std::logic_error, also in
        // Release builds. The switch stays default-less so -Wswitch flags any
        // new AccessWidth.
        constexpr uint32_t truncate_to_width(const uint32_t value, const AccessWidth width) {
            switch (width) {
                case AccessWidth::Byte: return value & 0xFFu;
                case AccessWidth::Half: return value & 0xFFFFu;
                case AccessWidth::Word: return value;
            }
            throw std::logic_error("truncate_to_width: invalid AccessWidth " +
                                   std::to_string(static_cast<unsigned>(width)));
        }

        constexpr uint32_t sign_extend_from(const uint32_t value, const uint32_t bit_count) {
            const uint32_t sign_bit = 1u << (bit_count - 1);
            return (value ^ sign_bit) - sign_bit;
        }

        // Flipping the sign bit maps INT32_MIN..INT32_MAX monotonically onto
        // 0..UINT32_MAX, so an unsigned comparison gives the signed order.
        constexpr bool signed_less_than(const uint32_t lhs, const uint32_t rhs) {
            return (lhs ^ SIGN_BIT) < (rhs ^ SIGN_BIT);
        }

        // Logical shift, then fill the vacated high bits with the sign bit.
        constexpr uint32_t shift_right_arithmetic(const uint32_t value,
                                                  const uint32_t shift_amount) {
            const uint32_t shifted = value >> shift_amount;
            if ((value & SIGN_BIT) == 0) {
                return shifted;
            }
            return shifted | ~(0xFFFFFFFFu >> shift_amount);
        }

        // ------------------------------------------------------------------
        // ALU and branch comparison
        // ------------------------------------------------------------------

        // Shifts use only the low 5 bits of rhs (RV32I spec), which also
        // keeps every C++ shift below 32 bits.
        uint32_t alu_compute(const isa::ALUOp alu_op, const uint32_t lhs, const uint32_t rhs) {
            const uint32_t shift_amount = rhs & SHIFT_AMOUNT_MASK;
            switch (alu_op) {
                case isa::ALUOp::ADD:  return lhs + rhs;
                case isa::ALUOp::SUB:  return lhs - rhs;
                case isa::ALUOp::AND:  return lhs & rhs;
                case isa::ALUOp::OR:   return lhs | rhs;
                case isa::ALUOp::XOR:  return lhs ^ rhs;
                case isa::ALUOp::SLL:  return lhs << shift_amount;
                case isa::ALUOp::SRL:  return lhs >> shift_amount;
                case isa::ALUOp::SRA:  return shift_right_arithmetic(lhs, shift_amount);
                case isa::ALUOp::SLT:  return signed_less_than(lhs, rhs) ? 1u : 0u;
                case isa::ALUOp::SLTU: return lhs < rhs ? 1u : 0u;
                case isa::ALUOp::NONE: break;
            }
            assert(false && "alu_compute called for an instruction without an ALU operation");
            return 0;
        }

        // Compared directly rather than through the SUB/SLT ALU ops that
        // get_alu_op() maps branches to: the intent reads more clearly.
        bool branch_condition_holds(const Op op, const uint32_t rs1_value,
                                    const uint32_t rs2_value) {
            switch (op) {
                case Op::BEQ:  return rs1_value == rs2_value;
                case Op::BNE:  return rs1_value != rs2_value;
                case Op::BLT:  return signed_less_than(rs1_value, rs2_value);
                case Op::BGE:  return !signed_less_than(rs1_value, rs2_value);
                case Op::BLTU: return rs1_value < rs2_value;
                case Op::BGEU: return rs1_value >= rs2_value;
                default:       break;
            }
            assert(false && "branch_condition_holds called for a non-branch");
            return false;
        }

        // ------------------------------------------------------------------
        // Result builders
        // ------------------------------------------------------------------

        ExecResult fall_through(const DecodedInstr& instr) {
            ExecResult result;
            result.next_pc = instr.pc + 4;
            return result;
        }

        ExecResult write_rd(const DecodedInstr& instr, const uint32_t value) {
            ExecResult result = fall_through(instr);
            result.writes_rd = true;
            result.rd_value = value;
            return result;
        }

        ExecResult raise_trap(const Trap trap, const uint32_t next_pc) {
            ExecResult result;
            result.trap = trap;
            result.next_pc = next_pc;
            return result;
        }

        // Without the C extension, targets must be 4-byte aligned. The trap
        // belongs to the jump itself, which then does not retire: no link
        // write (RISC-V unprivileged spec, "instruction-address-misaligned").
        ExecResult transfer_control(const DecodedInstr& instr, const uint32_t target,
                                    const bool links) {
            ExecResult result;
            result.branch_taken = true;
            result.next_pc = target;
            if ((target & INSTRUCTION_ALIGNMENT_MASK) != 0) {
                result.trap = Trap::MisalignedTarget;
                return result;
            }
            if (links) {
                result.writes_rd = true;
                result.rd_value = instr.pc + 4;
            }
            return result;
        }

        // ------------------------------------------------------------------
        // Per-category handlers
        // ------------------------------------------------------------------

        ExecResult execute_register_alu(const DecodedInstr& instr, const uint32_t rs1_value,
                                        const uint32_t rs2_value) {
            return write_rd(instr, alu_compute(isa::get_alu_op(instr.op), rs1_value, rs2_value));
        }

        // For SLLI/SRLI/SRAI the decoder stores the shift amount in imm.
        ExecResult execute_immediate_alu(const DecodedInstr& instr, const uint32_t rs1_value) {
            const auto immediate = static_cast<uint32_t>(instr.imm);
            return write_rd(instr, alu_compute(isa::get_alu_op(instr.op), rs1_value, immediate));
        }

        // rd_value stays 0: the caller fills it in with extend_load() after
        // performing the access.
        ExecResult execute_load(const DecodedInstr& instr, const uint32_t rs1_value) {
            ExecResult result = write_rd(instr, 0);
            result.memory.kind = MemoryOpKind::Load;
            result.memory.address = rs1_value + static_cast<uint32_t>(instr.imm);
            result.memory.sign_extend = (instr.op == Op::LB || instr.op == Op::LH);
            switch (instr.op) {
                case Op::LB: case Op::LBU: result.memory.width = AccessWidth::Byte; break;
                case Op::LH: case Op::LHU: result.memory.width = AccessWidth::Half; break;
                case Op::LW:               result.memory.width = AccessWidth::Word; break;
                default: assert(false && "execute_load called for a non-load"); break;
            }
            return result;
        }

        ExecResult execute_store(const DecodedInstr& instr, const uint32_t rs1_value,
                                 const uint32_t rs2_value) {
            ExecResult result = fall_through(instr);
            result.memory.kind = MemoryOpKind::Store;
            result.memory.address = rs1_value + static_cast<uint32_t>(instr.imm);
            switch (instr.op) {
                case Op::SB: result.memory.width = AccessWidth::Byte; break;
                case Op::SH: result.memory.width = AccessWidth::Half; break;
                case Op::SW: result.memory.width = AccessWidth::Word; break;
                default:     assert(false && "execute_store called for a non-store"); break;
            }
            result.memory.store_value = truncate_to_width(rs2_value, result.memory.width);
            return result;
        }

        ExecResult execute_branch(const DecodedInstr& instr, const uint32_t rs1_value,
                                  const uint32_t rs2_value) {
            if (!branch_condition_holds(instr.op, rs1_value, rs2_value)) {
                return fall_through(instr);
            }
            return transfer_control(instr, instr.pc + static_cast<uint32_t>(instr.imm), false);
        }

        ExecResult execute_jal(const DecodedInstr& instr) {
            return transfer_control(instr, instr.pc + static_cast<uint32_t>(instr.imm), true);
        }

        // The target is computed from rs1_value, the value before this
        // instruction's own link write, so rd == rs1 is safe.
        ExecResult execute_jalr(const DecodedInstr& instr, const uint32_t rs1_value) {
            const uint32_t target = (rs1_value + static_cast<uint32_t>(instr.imm)) & ~1u;
            return transfer_control(instr, target, true);
        }
    }

    ExecResult execute(const DecodedInstr& instr, const uint32_t rs1_value,
                       const uint32_t rs2_value) {
        switch (instr.op) {
            case Op::ADD: case Op::SUB: case Op::SLL: case Op::SLT: case Op::SLTU:
            case Op::XOR: case Op::SRL: case Op::SRA: case Op::OR:  case Op::AND:
                return execute_register_alu(instr, rs1_value, rs2_value);

            case Op::ADDI: case Op::SLTI: case Op::SLTIU: case Op::XORI: case Op::ORI:
            case Op::ANDI: case Op::SLLI: case Op::SRLI:  case Op::SRAI:
                return execute_immediate_alu(instr, rs1_value);

            case Op::LB: case Op::LH: case Op::LW: case Op::LBU: case Op::LHU:
                return execute_load(instr, rs1_value);

            case Op::SB: case Op::SH: case Op::SW:
                return execute_store(instr, rs1_value, rs2_value);

            case Op::BEQ: case Op::BNE: case Op::BLT: case Op::BGE: case Op::BLTU: case Op::BGEU:
                return execute_branch(instr, rs1_value, rs2_value);

            case Op::JAL:
                return execute_jal(instr);
            case Op::JALR:
                return execute_jalr(instr, rs1_value);

            // The decoder stores U-type immediates already shifted left by 12.
            case Op::LUI:
                return write_rd(instr, static_cast<uint32_t>(instr.imm));
            case Op::AUIPC:
                return write_rd(instr, instr.pc + static_cast<uint32_t>(instr.imm));

            // A single hart with no caches observes its own memory accesses
            // in program order, so FENCE has nothing to do.
            case Op::FENCE:
                return fall_through(instr);

            case Op::ECALL:
                return raise_trap(Trap::Ecall, instr.pc + 4);
            case Op::EBREAK:
                return raise_trap(Trap::Ebreak, instr.pc + 4);
            case Op::ILLEGAL:
                return raise_trap(Trap::IllegalInstruction, instr.pc + 4);
        }
        assert(false && "execute called with an unknown Op");
        return raise_trap(Trap::IllegalInstruction, instr.pc + 4);
    }

    uint32_t extend_load(const uint32_t raw_value, const AccessWidth width,
                         const bool sign_extend) {
        const uint32_t value = truncate_to_width(raw_value, width);
        if (!sign_extend || width == AccessWidth::Word) {
            return value;
        }
        return sign_extend_from(value, 8u * static_cast<uint32_t>(width));
    }
}
