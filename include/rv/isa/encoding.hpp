#pragma once
#include <cstdint>

namespace rv::isa::encoding {

    // Opcode 7 bits, (6:0)
    namespace opcode {
        constexpr uint8_t LOAD = 0x03;      // 0000011 (I-Type: LB, LH, LW...)
        constexpr uint8_t OP_IMM = 0x13;    // 0010011 (I-Type: ADDI, SLTI, ANDI...)
        constexpr uint8_t AUIPC = 0x17;     // 0010111 (U-Type)
        constexpr uint8_t STORE = 0x23;     // 0100011 (S-Type: SB, SH, SW)
        constexpr uint8_t OP = 0x33;        // 0110011 (R-Type: ADD, SUB, AND...)
        constexpr uint8_t LUI = 0x37;       // 0110111 (U-Type)
        constexpr uint8_t BRANCH = 0x63;    // 1100011 (B-Type: BEQ, BNE...)
        constexpr uint8_t JALR = 0x67;      // 1100111 (I-Type)
        constexpr uint8_t JAL = 0x6F;       // 1101111 (J-Type)
        constexpr uint8_t SYSTEM = 0x73;    // 1110011 (I-Type: ECALL, EBREAK)
        constexpr uint8_t MISC_MEM = 0x0F;  // 0001111 (I-Type: FENCE)
    }

    // Funct3 3 bits, (14:12)
    namespace funct3 {
        // Branch operations
        constexpr uint8_t BEQ = 0x0;
        constexpr uint8_t BNE = 0x1;
        constexpr uint8_t BLT = 0x4;
        constexpr uint8_t BGE = 0x5;
        constexpr uint8_t BLTU = 0x6;
        constexpr uint8_t BGEU = 0x7;

        // Load operations
        constexpr uint8_t LB = 0x0;
        constexpr uint8_t LH = 0x1;
        constexpr uint8_t LW = 0x2;
        constexpr uint8_t LBU = 0x4;
        constexpr uint8_t LHU = 0x5;

        // Store operations
        constexpr uint8_t SB = 0x0;
        constexpr uint8_t SH = 0x1;
        constexpr uint8_t SW = 0x2;

        // ALU operations
        constexpr uint8_t ADD_SUB = 0x0;
        constexpr uint8_t SLL = 0x1;
        constexpr uint8_t SLT = 0x2;
        constexpr uint8_t SLTU = 0x3;
        constexpr uint8_t XOR = 0x4;
        constexpr uint8_t SR = 0x5; // SRL/SRA/SRLI/SRAI
        constexpr uint8_t OR = 0x6;
        constexpr uint8_t AND = 0x7;

        // Single-variant opcodes: RV32I defines funct3 == 0 as the only legal value
        constexpr uint8_t JALR  = 0x0;
        constexpr uint8_t FENCE = 0x0;
        constexpr uint8_t PRIV  = 0x0;  // ECALL / EBREAK (non-zero values are Zicsr)
    }

    // Funct7 7 bits (31:25)
    namespace funct7 {
        constexpr uint8_t DEFAULT = 0x00; // ADD, SRL
        constexpr uint8_t SUB_SRA = 0x20;
    }

    // Funct12 (bits 31:20), distinguishes SYSTEM instructions
    namespace funct12 {
        constexpr uint16_t ECALL  = 0x000;
        constexpr uint16_t EBREAK = 0x001;
    }
}