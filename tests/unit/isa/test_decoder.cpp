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

    constexpr uint32_t ENCODED_ILLEGAL_INSTR = 0xFFFFFFFF;

    constexpr uint32_t ENCODED_SW_X5_NEG8_X6 = 0xfe532c23;  // sw x5, -8(x6)
    constexpr uint32_t ENCODED_BNE_X1_X2_NEG4 = 0xfe209ee3; // bne x1, x2, -4
    constexpr uint32_t ENCODED_JAL_X1_NEG4 = 0xffdff0ef;    // jal x1, -4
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
}

TEST(DecoderTest, ITypeInstructions) {
    // Sign extends pos imm
    auto decoded_instr = Decoder::decode(ENCODED_ADDI_X1_X0_5);
    EXPECT_EQ(decoded_instr.op, Op::ADDI);
    EXPECT_EQ(decoded_instr.fmt, Format::I);
    EXPECT_EQ(decoded_instr.rd, 1u);
    EXPECT_EQ(decoded_instr.rs1, 0u);
    EXPECT_EQ(decoded_instr.imm, 5);

    // I-Type Sign Extends Negative Immediate
    decoded_instr = Decoder::decode(ENCODED_ADDI_X1_X0_NEG1);
    EXPECT_EQ(decoded_instr.op, Op::ADDI);
    EXPECT_EQ(decoded_instr.imm, -1);

    // Shift left logical imm
    decoded_instr = Decoder::decode(ENCODED_SLLI_X2_X1_3);
    EXPECT_EQ(decoded_instr.op, Op::SLLI);
    EXPECT_EQ(decoded_instr.rd, 2u);
    EXPECT_EQ(decoded_instr.rs1, 1u);
    EXPECT_EQ(decoded_instr.imm, 3);
}

TEST(DecoderTest, STypeInstructions) {
    // sw
    auto decoded_instr = Decoder::decode(ENCODED_SW_X5_OFFSET8_X6);
    EXPECT_EQ(decoded_instr.op, Op::SW);
    EXPECT_EQ(decoded_instr.fmt, Format::S);
    EXPECT_EQ(decoded_instr.rs1, 6u);
    EXPECT_EQ(decoded_instr.rs2, 5u);
    EXPECT_EQ(decoded_instr.imm, 8);
}

TEST(DecoderTest, BTypeInstructions) {
    // beq
    auto decoded_instr = Decoder::decode(ENCODED_BEQ_X1_X2_OFFSET8);
    EXPECT_EQ(decoded_instr.op, Op::BEQ);
    EXPECT_EQ(decoded_instr.fmt, Format::B);
    EXPECT_EQ(decoded_instr.rs1, 1u);
    EXPECT_EQ(decoded_instr.rs2, 2u);
    EXPECT_EQ(decoded_instr.imm, 8);
}

TEST(DecoderTest, UTypeInstructions) {
    // lui
    auto decoded_instr = Decoder::decode(ENCODED_LUI_X5_0x12345);
    EXPECT_EQ(decoded_instr.op, Op::LUI);
    EXPECT_EQ(decoded_instr.fmt, Format::U);
    EXPECT_EQ(decoded_instr.rd, 5u);
    EXPECT_EQ(decoded_instr.imm, 0x12345000);
}

TEST(DecoderTest, JTypeInstructions) {
    // jal
    auto decoded_instr = Decoder::decode(ENCODED_JAL_X1_OFFSET16);
    EXPECT_EQ(decoded_instr.op, Op::JAL);
    EXPECT_EQ(decoded_instr.fmt, Format::J);
    EXPECT_EQ(decoded_instr.rd, 1u);
    EXPECT_EQ(decoded_instr.imm, 16);
}

TEST(DecoderTest, IllegalInstruction) {
    auto decoded_instr = Decoder::decode(ENCODED_ILLEGAL_INSTR);
    EXPECT_EQ(decoded_instr.op, Op::ILLEGAL);
}

TEST(DecoderTest, STypeSignExtendsNegativeImmediate) {
    auto d = Decoder::decode(ENCODED_SW_X5_NEG8_X6);
    EXPECT_EQ(d.op, Op::SW);
    EXPECT_EQ(d.imm, -8);
}

TEST(DecoderTest, BTypeSignExtendsNegativeImmediate) {
    auto d = Decoder::decode(ENCODED_BNE_X1_X2_NEG4);
    EXPECT_EQ(d.op, Op::BNE);
    EXPECT_EQ(d.imm, -4);
}

TEST(DecoderTest, JTypeSignExtendsNegativeImmediate) {
    auto d = Decoder::decode(ENCODED_JAL_X1_NEG4);
    EXPECT_EQ(d.op, Op::JAL);
    EXPECT_EQ(d.imm, -4);
}