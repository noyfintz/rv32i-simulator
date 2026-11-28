#pragma once
#include <cstdint>

namespace rv::isa {
    enum class Format : uint8_t {
        R, I, S, B, U, J, UNKNOWN
    };

    // All RV32I base instructions + sentinel for invalid opcodes
    enum class Op : uint8_t {
        LUI, AUIPC,  // AUIPC: rd = PC + imm (imm is already shifted: low 12 bits zero)
        JAL, JALR,
        BEQ, BNE, BLT, BGE, BLTU, BGEU,
        LB, LH, LW, LBU, LHU,
        SB, SH, SW,
        ADDI, SLTI, SLTIU, XORI, ORI, ANDI, SLLI, SRLI, SRAI,
        ADD, SUB, SLL, SLT, SLTU, XOR, SRL, SRA, OR, AND,
        FENCE, ECALL, EBREAK,
        ILLEGAL
    };

    // Represents actual ALU operations (derived from Op)
    enum class ALUOp : uint8_t {
        ADD, SUB, AND, OR, XOR, SLL, SRL, SRA, SLT, SLTU,
        NONE
    };

    struct DecodedInstr {
        uint32_t raw = 0; // original 32 bit instruction word
        uint32_t pc = 0; // source PC (for branches/AUIPC)

        Op op = Op::ILLEGAL;
        Format fmt = Format::UNKNOWN;

        uint32_t rd = 0;
        uint32_t rs1 = 0;
        uint32_t rs2 = 0;
        int32_t imm = 0;
    };

    // Helper to derive ALU operation from the decoded instruction.
    constexpr ALUOp get_alu_op(Op op) {
        switch (op) {
            // ALU ADD
            case Op::ADD:
            case Op::ADDI:
            case Op::LB: case Op::LH: case Op::LW: case Op::LBU: case Op::LHU:
            case Op::SB: case Op::SH: case Op::SW:
            case Op::AUIPC:
            case Op::JAL: case Op::JALR:
                return ALUOp::ADD;

            // ALU SUB
            case Op::SUB:
            case Op::BEQ: case Op::BNE:
                return ALUOp::SUB;

            // Logics
            case Op::AND: case Op::ANDI:
                return ALUOp::AND;
            case Op::OR:  case Op::ORI:
                return ALUOp::OR;
            case Op::XOR: case Op::XORI:
                return ALUOp::XOR;

            // Shifts
            case Op::SLL: case Op::SLLI:
                return ALUOp::SLL;
            case Op::SRL: case Op::SRLI:
                return ALUOp::SRL;
            case Op::SRA: case Op::SRAI:
                return ALUOp::SRA;

            // Signed
            case Op::SLT: case Op::SLTI:
            case Op::BLT:  case Op::BGE:
                return ALUOp::SLT;

            // Unsigned
            case Op::SLTU: case Op::SLTIU:
            case Op::BLTU: case Op::BGEU:
                return ALUOp::SLTU;

            default:
                return ALUOp::NONE;
        }
    }

}

