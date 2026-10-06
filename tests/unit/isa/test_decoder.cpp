#include <gtest/gtest.h>
#include "rv/isa/decoder.hpp"

namespace {
    constexpr uint32_t ENCODED_ADD_X3_X1_X2 = 0x002081b3;   // add x3, x1, x2
    constexpr uint32_t ENCODED_SUB_X3_X1_X2 = 0x402081b3;   // sub x3, x1, x2

    constexpr uint32_t ENCODED_ADDI_X1_X0_5 = 0x00500093;    // addi x1, x0, 5
    constexpr uint32_t ENCODED_ADDI_X1_X0_NEG1 = 0xfff00093; // addi x1, x0, -1
    constexpr uint32_t ENCODED_SLLI_X2_X1_3 = 0x00309113;    // slli x2, x1, 3

    constexpr uint32_t ENCODED_SW_X5_OFFSET8_X6 = 0x00532423; // sw x5, 8(x6)
    constexpr uint32_t ENCODED_BEQ_X1_X2_OFFSET8 = 0x00208463; // beq x1, x2, +8
    constexpr uint32_t ENCODED_LUI_X5_0x12345 = 0x123452b7; // lui x5, 0x12345
    constexpr uint32_t ENCODED_JAL_X1_OFFSET16 = 0x010000ef; // jal x1, +16

    constexpr uint32_t ENCODED_SW_X5_NEG8_X6 = 0xfe532c23;  // sw x5, -8(x6)
    constexpr uint32_t ENCODED_BNE_X1_X2_NEG4 = 0xfe209ee3; // bne x1, x2, -4
    constexpr uint32_t ENCODED_JAL_X1_NEG4 = 0xffdff0ef;    // jal x1, -4

    constexpr uint32_t ENCODED_SRA_X5_X6_X7      = 0x407352b3; // sra x5, x6, x7
    constexpr uint32_t ENCODED_SRAI_X5_X6_4      = 0x40435293; // srai x5, x6, 4
    constexpr uint32_t ENCODED_ANDI_X7_X8_NEG16  = 0xff047393; // andi x7, x8, -16
    constexpr uint32_t ENCODED_LB_X10_NEG4_X11   = 0xffc58503; // lb x10, -4(x11)
    constexpr uint32_t ENCODED_AUIPC_X6_0xFFFFF  = 0xfffff317; // auipc x6, 0xFFFFF
    constexpr uint32_t ENCODED_JALR_X1_12_X2     = 0x00c100e7; // jalr x1, 12(x2)
    constexpr uint32_t ENCODED_FENCE             = 0x0ff0000f; // fence
    constexpr uint32_t ENCODED_ECALL             = 0x00000073; // ecall
    constexpr uint32_t ENCODED_EBREAK            = 0x00100073; // ebreak

    // Illegal encodings
    constexpr uint32_t ILLEGAL_ENCODINGS[] = {
        0xFFFFFFFF, // All ones (unmapped opcode)
        0x022081b3, // MUL (RV32M extension, funct7 = 0x01)
        0x40309113, // SLLI with funct7 = 0x20
        0x00c110e7, // JALR with funct3 = 1
        0x30009073, // CSR instruction (SYSTEM with funct3 != 0)
        0x0000b103  // LOAD with funct3 = 3
    };
}

using namespace rv::isa;

TEST(DecoderTest, RTypeInstructions) {
    // ADD
    auto decoded_instr = Decoder::decode(ENCODED_ADD_X3_X1_X2);
    EXPECT_EQ(decoded_instr.op, Op::ADD);
    EXPECT_EQ(decoded_instr.fmt, Format::R);
    EXPECT_EQ(decoded_instr.rd, 3u);
    EXPECT_EQ(decoded_instr.rs1, 1u);
    EXPECT_EQ(decoded_instr.rs2, 2u);

    // SUB
    decoded_instr = Decoder::decode(ENCODED_SUB_X3_X1_X2);
    EXPECT_EQ(decoded_instr.op, Op::SUB);

    // SRA (funct7 = 0x20 path)
    decoded_instr = Decoder::decode(ENCODED_SRA_X5_X6_X7);
    EXPECT_EQ(decoded_instr.op, Op::SRA);
    EXPECT_EQ(decoded_instr.fmt, Format::R);
    EXPECT_EQ(decoded_instr.rd, 5u);
    EXPECT_EQ(decoded_instr.rs1, 6u);
    EXPECT_EQ(decoded_instr.rs2, 7u);
}

TEST(DecoderTest, ITypeInstructions) {
    // ADDI positive imm
    auto decoded_instr = Decoder::decode(ENCODED_ADDI_X1_X0_5);
    EXPECT_EQ(decoded_instr.op, Op::ADDI);
    EXPECT_EQ(decoded_instr.fmt, Format::I);
    EXPECT_EQ(decoded_instr.rd, 1u);
    EXPECT_EQ(decoded_instr.rs1, 0u);
    EXPECT_EQ(decoded_instr.imm, 5);

    // ADDI negative imm
    decoded_instr = Decoder::decode(ENCODED_ADDI_X1_X0_NEG1);
    EXPECT_EQ(decoded_instr.op, Op::ADDI);
    EXPECT_EQ(decoded_instr.imm, -1);

    // ANDI negative imm
    decoded_instr = Decoder::decode(ENCODED_ANDI_X7_X8_NEG16);
    EXPECT_EQ(decoded_instr.op, Op::ANDI);
    EXPECT_EQ(decoded_instr.fmt, Format::I);
    EXPECT_EQ(decoded_instr.rd, 7u);
    EXPECT_EQ(decoded_instr.rs1, 8u);
    EXPECT_EQ(decoded_instr.imm, -16);

    // SLLI
    decoded_instr = Decoder::decode(ENCODED_SLLI_X2_X1_3);
    EXPECT_EQ(decoded_instr.op, Op::SLLI);
    EXPECT_EQ(decoded_instr.rd, 2u);
    EXPECT_EQ(decoded_instr.rs1, 1u);
    EXPECT_EQ(decoded_instr.imm, 3);

    // SRAI (shamt == 4, not 0x404; funct7 disambiguation)
    decoded_instr = Decoder::decode(ENCODED_SRAI_X5_X6_4);
    EXPECT_EQ(decoded_instr.op, Op::SRAI);
    EXPECT_EQ(decoded_instr.fmt, Format::I);
    EXPECT_EQ(decoded_instr.rd, 5u);
    EXPECT_EQ(decoded_instr.rs1, 6u);
    EXPECT_EQ(decoded_instr.imm, 4);
}

TEST(DecoderTest, LoadAndJalrInstructions) {
    // LB with negative offset
    auto decoded_instr = Decoder::decode(ENCODED_LB_X10_NEG4_X11);
    EXPECT_EQ(decoded_instr.op, Op::LB);
    EXPECT_EQ(decoded_instr.fmt, Format::I);
    EXPECT_EQ(decoded_instr.rd, 10u);
    EXPECT_EQ(decoded_instr.rs1, 11u);
    EXPECT_EQ(decoded_instr.rs2, 0u);
    EXPECT_EQ(decoded_instr.imm, -4);

    // JALR
    decoded_instr = Decoder::decode(ENCODED_JALR_X1_12_X2);
    EXPECT_EQ(decoded_instr.op, Op::JALR);
    EXPECT_EQ(decoded_instr.fmt, Format::I);
    EXPECT_EQ(decoded_instr.rd, 1u);
    EXPECT_EQ(decoded_instr.rs1, 2u);
    EXPECT_EQ(decoded_instr.rs2, 0u);
    EXPECT_EQ(decoded_instr.imm, 12);
}

TEST(DecoderTest, STypeInstructions) {
    auto decoded_instr = Decoder::decode(ENCODED_SW_X5_OFFSET8_X6);
    EXPECT_EQ(decoded_instr.op, Op::SW);
    EXPECT_EQ(decoded_instr.fmt, Format::S);
    EXPECT_EQ(decoded_instr.rd, 0u); // S-type has no rd
    EXPECT_EQ(decoded_instr.rs1, 6u);
    EXPECT_EQ(decoded_instr.rs2, 5u);
    EXPECT_EQ(decoded_instr.imm, 8);
}

TEST(DecoderTest, BTypeInstructions) {
    auto decoded_instr = Decoder::decode(ENCODED_BEQ_X1_X2_OFFSET8);
    EXPECT_EQ(decoded_instr.op, Op::BEQ);
    EXPECT_EQ(decoded_instr.fmt, Format::B);
    EXPECT_EQ(decoded_instr.rd, 0u); // B-type has no rd
    EXPECT_EQ(decoded_instr.rs1, 1u);
    EXPECT_EQ(decoded_instr.rs2, 2u);
    EXPECT_EQ(decoded_instr.imm, 8);
}

TEST(DecoderTest, UTypeInstructions) {
    // LUI
    auto decoded_instr = Decoder::decode(ENCODED_LUI_X5_0x12345);
    EXPECT_EQ(decoded_instr.op, Op::LUI);
    EXPECT_EQ(decoded_instr.fmt, Format::U);
    EXPECT_EQ(decoded_instr.rd, 5u);
    EXPECT_EQ(decoded_instr.rs1, 0u); // U-type has no rs1/rs2
    EXPECT_EQ(decoded_instr.rs2, 0u);
    EXPECT_EQ(decoded_instr.imm, 0x12345000);

    // AUIPC with top bit set
    decoded_instr = Decoder::decode(ENCODED_AUIPC_X6_0xFFFFF);
    EXPECT_EQ(decoded_instr.op, Op::AUIPC);
    EXPECT_EQ(decoded_instr.fmt, Format::U);
    EXPECT_EQ(decoded_instr.rd, 6u);
    EXPECT_EQ(decoded_instr.rs1, 0u);
    EXPECT_EQ(decoded_instr.rs2, 0u);
    EXPECT_EQ(decoded_instr.imm, static_cast<int32_t>(0xFFFFF000));
}

TEST(DecoderTest, JTypeInstructions) {
    auto decoded_instr = Decoder::decode(ENCODED_JAL_X1_OFFSET16);
    EXPECT_EQ(decoded_instr.op, Op::JAL);
    EXPECT_EQ(decoded_instr.fmt, Format::J);
    EXPECT_EQ(decoded_instr.rd, 1u);
    EXPECT_EQ(decoded_instr.rs1, 0u);
    EXPECT_EQ(decoded_instr.rs2, 0u);
    EXPECT_EQ(decoded_instr.imm, 16);
}

TEST(DecoderTest, SystemAndFenceInstructions) {
    auto decoded_instr = Decoder::decode(ENCODED_FENCE);
    EXPECT_EQ(decoded_instr.op, Op::FENCE);
    EXPECT_EQ(decoded_instr.fmt, Format::I);

    decoded_instr = Decoder::decode(ENCODED_ECALL);
    EXPECT_EQ(decoded_instr.op, Op::ECALL);
    EXPECT_EQ(decoded_instr.fmt, Format::I);

    decoded_instr = Decoder::decode(ENCODED_EBREAK);
    EXPECT_EQ(decoded_instr.op, Op::EBREAK);
    EXPECT_EQ(decoded_instr.fmt, Format::I);
}

TEST(DecoderTest, STypeSignExtendsNegativeImmediate) {
    auto decoded_instr = Decoder::decode(ENCODED_SW_X5_NEG8_X6);
    EXPECT_EQ(decoded_instr.op, Op::SW);
    EXPECT_EQ(decoded_instr.imm, -8);
}

TEST(DecoderTest, BTypeSignExtendsNegativeImmediate) {
    auto decoded_instr = Decoder::decode(ENCODED_BNE_X1_X2_NEG4);
    EXPECT_EQ(decoded_instr.op, Op::BNE);
    EXPECT_EQ(decoded_instr.imm, -4);
}

TEST(DecoderTest, JTypeSignExtendsNegativeImmediate) {
    auto decoded_instr = Decoder::decode(ENCODED_JAL_X1_NEG4);
    EXPECT_EQ(decoded_instr.op, Op::JAL);
    EXPECT_EQ(decoded_instr.imm, -4);
}

TEST(DecoderTest, IllegalInstructionsAreNormalised) {
    constexpr uint32_t TEST_PC = 0x1000;
    for (const uint32_t raw : ILLEGAL_ENCODINGS) {
        auto d = Decoder::decode(raw, TEST_PC);
        EXPECT_EQ(d.op, Op::ILLEGAL) << "Failed for encoding: 0x" << std::hex << raw;
        EXPECT_EQ(d.fmt, Format::UNKNOWN) << "Failed for encoding: 0x" << std::hex << raw;
        EXPECT_EQ(d.rd, 0u);
        EXPECT_EQ(d.rs1, 0u);
        EXPECT_EQ(d.rs2, 0u);
        EXPECT_EQ(d.imm, 0);
        EXPECT_EQ(d.raw, raw);
        EXPECT_EQ(d.pc, TEST_PC);
    }
}