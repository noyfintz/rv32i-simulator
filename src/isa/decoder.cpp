#include "rv/isa/instruction.hpp"
#include "rv/isa/decoder.hpp"
#include "rv/isa/encoding.hpp"

namespace rv::isa {
    namespace {
        // ------------------------------------------------------------------
        // Field extraction
        // ------------------------------------------------------------------
        constexpr uint32_t OPCODE_MASK = 0x7F;
        constexpr uint32_t FUNCT3_MASK = 0x7;
        constexpr uint32_t FUNCT7_MASK = 0x7F;
        constexpr uint32_t FUNCT12_MASK = 0xFFF;
        constexpr uint32_t REGISTER_MASK = 0x1F;
        constexpr uint32_t SHAMT_MASK = 0x1F;

        constexpr uint32_t opcode_of(const uint32_t raw)  { return raw & OPCODE_MASK; }
        constexpr uint32_t rd_of(const uint32_t raw)      { return (raw >> 7) & REGISTER_MASK; }
        constexpr uint32_t funct3_of(const uint32_t raw)  { return (raw >> 12) & FUNCT3_MASK; }
        constexpr uint32_t rs1_of(const uint32_t raw)     { return (raw >> 15) & REGISTER_MASK; }
        constexpr uint32_t rs2_of(const uint32_t raw)     { return (raw >> 20) & REGISTER_MASK; }
        constexpr uint32_t funct7_of(const uint32_t raw)  { return (raw >> 25) & FUNCT7_MASK; }
        constexpr uint32_t funct12_of(const uint32_t raw) { return (raw >> 20) & FUNCT12_MASK; }

        // Shift amount for SLLI/SRLI/SRAI: instr[24:20]. In RV32I, shamt[5]
        // must be zero, which the funct7 check in decode_op_imm() enforces.
        constexpr uint32_t shamt_of(const uint32_t raw)   { return (raw >> 20) & SHAMT_MASK; }

        // ------------------------------------------------------------------
        // Immediate extraction
        // ------------------------------------------------------------------

        // Sign extends the low "bit_width" bits of "value" to a full int32_t.
        constexpr int32_t sign_extend(const uint32_t value, const int bit_width) {
            const uint32_t mask = 1u << (bit_width - 1);
            return static_cast<int32_t>((value ^ mask) - mask);
        }

        // I-Type: imm[11:0] <- instr[31:20], sign-extended.
        constexpr int32_t extract_imm_i(const uint32_t raw) {
            return static_cast<int32_t>(raw) >> 20;
        }

        // S-Type: imm[11:5|4:0] <- instr[31:25|11:7], sign-extended.
        constexpr int32_t extract_imm_s(const uint32_t raw) {
            const uint32_t imm_4_0 = (raw >> 7) & 0x1F;
            const uint32_t imm_11_5 = (raw >> 25) & 0x7F;
            const uint32_t imm = (imm_11_5 << 5) | imm_4_0;
            return sign_extend(imm, 12);
        }

        // B-Type: imm[12|11|10:5|4:1] <- instr[31|7|30:25|11:8], sign-extended.
        // imm[0] is always 0 (targets are 2-byte aligned).
        constexpr int32_t extract_imm_b(const uint32_t raw) {
            const uint32_t imm_4_1 = (raw >> 8) & 0xF;
            const uint32_t imm_10_5 = (raw >> 25) & 0x3F;
            const uint32_t imm_11 = (raw >> 7) & 0x1;
            const uint32_t imm_12 = (raw >> 31) & 0x1;
            const uint32_t imm = (imm_12 << 12) | (imm_11 << 11) |
                                 (imm_10_5 << 5) | (imm_4_1 << 1);
            return sign_extend(imm, 13);
        }

        // U-Type: imm[31:12] <- instr[31:12], low 12 bits zero.
        constexpr int32_t extract_imm_u(const uint32_t raw) {
            return static_cast<int32_t>(raw & 0xFFFFF000);
        }

        // J-Type: imm[20|19:12|11|10:1] <- instr[31|19:12|20|30:21], sign-extended.
        // imm[0] is always 0.
        constexpr int32_t extract_imm_j(const uint32_t raw) {
            const uint32_t imm_10_1 = (raw >> 21) & 0x3FF;
            const uint32_t imm_11 = (raw >> 20) & 0x1;
            const uint32_t imm_19_12 = (raw >> 12) & 0xFF;
            const uint32_t imm_20 = (raw >> 31) & 0x1;
            const uint32_t imm = (imm_20 << 20) | (imm_19_12 << 12) |
                                 (imm_11 << 11) | (imm_10_1 << 1);
            return sign_extend(imm, 21);
        }

        // ------------------------------------------------------------------
        // Opcode handlers
        //
        // Each handler fills in only the fields its format actually defines.
        // Unused fields stay at their zero default.
        // ------------------------------------------------------------------

        // OP (R-Type): ADD, SUB, SLL, SLT, SLTU, XOR, SRL, SRA, OR, AND.
        // funct7 only distinguishes ADD/SUB and SRL/SRA; all other
        // combinations require funct7 == 0.
        void decode_op(const uint32_t raw, DecodedInstr& instr) {
            instr.fmt = Format::R;
            instr.rd = rd_of(raw);
            instr.rs1 = rs1_of(raw);
            instr.rs2 = rs2_of(raw);

            const uint32_t funct7 = funct7_of(raw);
            const bool is_default = funct7 == encoding::funct7::DEFAULT;
            const bool is_alt = funct7 == encoding::funct7::SUB_SRA;

            switch (funct3_of(raw)) {
                case encoding::funct3::ADD_SUB:
                    instr.op = is_default ? Op::ADD : is_alt ? Op::SUB : Op::ILLEGAL;
                    break;
                case encoding::funct3::SR:
                    instr.op = is_default ? Op::SRL : is_alt ? Op::SRA : Op::ILLEGAL;
                    break;
                case encoding::funct3::SLL:  instr.op = is_default ? Op::SLL  : Op::ILLEGAL; break;
                case encoding::funct3::SLT:  instr.op = is_default ? Op::SLT  : Op::ILLEGAL; break;
                case encoding::funct3::SLTU: instr.op = is_default ? Op::SLTU : Op::ILLEGAL; break;
                case encoding::funct3::XOR:  instr.op = is_default ? Op::XOR  : Op::ILLEGAL; break;
                case encoding::funct3::OR:   instr.op = is_default ? Op::OR   : Op::ILLEGAL; break;
                case encoding::funct3::AND:  instr.op = is_default ? Op::AND  : Op::ILLEGAL; break;
                default:                     instr.op = Op::ILLEGAL; break;
            }
        }

        // OP-IMM (I-Type): ADDI, SLTI, SLTIU, XORI, ORI, ANDI, SLLI, SRLI, SRAI.
        // Shift-immediates carry a 5-bit shamt instead of a 12-bit immediate;
        // instr[31:25] acts as funct7 to tell SRLI from SRAI.
        void decode_op_imm(const uint32_t raw, DecodedInstr& instr) {
            instr.fmt = Format::I;
            instr.rd = rd_of(raw);
            instr.rs1 = rs1_of(raw);
            instr.imm = extract_imm_i(raw);

            const uint32_t funct7 = funct7_of(raw);
            const bool is_default = funct7 == encoding::funct7::DEFAULT;
            const bool is_alt = funct7 == encoding::funct7::SUB_SRA;
            switch (funct3_of(raw)) {
                case encoding::funct3::ADD_SUB: instr.op = Op::ADDI;  break;
                case encoding::funct3::SLT:     instr.op = Op::SLTI;  break;
                case encoding::funct3::SLTU:    instr.op = Op::SLTIU; break;
                case encoding::funct3::XOR:     instr.op = Op::XORI;  break;
                case encoding::funct3::OR:      instr.op = Op::ORI;   break;
                case encoding::funct3::AND:     instr.op = Op::ANDI;  break;

                case encoding::funct3::SLL:
                    instr.op = is_default ? Op::SLLI : Op::ILLEGAL;
                    instr.imm = static_cast<int32_t>(shamt_of(raw));
                    break;
                case encoding::funct3::SR:
                    instr.op = is_default ? Op::SRLI : is_alt ? Op::SRAI : Op::ILLEGAL;
                    instr.imm = static_cast<int32_t>(shamt_of(raw));
                    break;

                default: instr.op = Op::ILLEGAL; break;
            }
        }

        // LOAD (I-Type): LB, LH, LW, LBU, LHU.
        void decode_load(const uint32_t raw, DecodedInstr& instr) {
            instr.fmt = Format::I;
            instr.rd = rd_of(raw);
            instr.rs1 = rs1_of(raw);
            instr.imm = extract_imm_i(raw);

            switch (funct3_of(raw)) {
                case encoding::funct3::LB:  instr.op = Op::LB;  break;
                case encoding::funct3::LH:  instr.op = Op::LH;  break;
                case encoding::funct3::LW:  instr.op = Op::LW;  break;
                case encoding::funct3::LBU: instr.op = Op::LBU; break;
                case encoding::funct3::LHU: instr.op = Op::LHU; break;
                default:                    instr.op = Op::ILLEGAL; break;
            }
        }

        // STORE (S-Type): SB, SH, SW. No destination register.
        void decode_store(const uint32_t raw, DecodedInstr& instr) {
            instr.fmt = Format::S;
            instr.rs1 = rs1_of(raw);
            instr.rs2 = rs2_of(raw);
            instr.imm = extract_imm_s(raw);

            switch (funct3_of(raw)) {
                case encoding::funct3::SB: instr.op = Op::SB; break;
                case encoding::funct3::SH: instr.op = Op::SH; break;
                case encoding::funct3::SW: instr.op = Op::SW; break;
                default:                   instr.op = Op::ILLEGAL; break;
            }
        }

        // BRANCH (B-Type): BEQ, BNE, BLT, BGE, BLTU, BGEU. No destination register.
        void decode_branch(const uint32_t raw, DecodedInstr& instr) {
            instr.fmt = Format::B;
            instr.rs1 = rs1_of(raw);
            instr.rs2 = rs2_of(raw);
            instr.imm = extract_imm_b(raw);

            switch (funct3_of(raw)) {
                case encoding::funct3::BEQ:  instr.op = Op::BEQ;  break;
                case encoding::funct3::BNE:  instr.op = Op::BNE;  break;
                case encoding::funct3::BLT:  instr.op = Op::BLT;  break;
                case encoding::funct3::BGE:  instr.op = Op::BGE;  break;
                case encoding::funct3::BLTU: instr.op = Op::BLTU; break;
                case encoding::funct3::BGEU: instr.op = Op::BGEU; break;
                default:                     instr.op = Op::ILLEGAL; break;
            }
        }

        // LUI / AUIPC (U-Type). The opcode alone identifies the instruction.
        void decode_upper_imm(const uint32_t raw, const Op op, DecodedInstr& instr) {
            instr.fmt = Format::U;
            instr.rd = rd_of(raw);
            instr.imm = extract_imm_u(raw);
            instr.op = op;
        }

        // JAL (J-Type).
        void decode_jal(const uint32_t raw, DecodedInstr& instr) {
            instr.fmt = Format::J;
            instr.rd = rd_of(raw);
            instr.imm = extract_imm_j(raw);
            instr.op = Op::JAL;
        }

        // JALR (I-Type). Decoding only: the target (rs1 + imm) & ~1 is
        // computed at execute time, since it depends on a register value.
        void decode_jalr(const uint32_t raw, DecodedInstr& instr) {
            instr.fmt = Format::I;
            instr.rd = rd_of(raw);
            instr.rs1 = rs1_of(raw);
            instr.imm = extract_imm_i(raw);
            instr.op = (funct3_of(raw) == encoding::funct3::JALR) ? Op::JALR : Op::ILLEGAL;
        }

        // MISC-MEM (I-Type): FENCE. The pred/succ/fm fields only matter for
        // multi-hart memory ordering, so they are not decoded. FENCE.I
        // (funct3 == 1) belongs to the Zifencei extension and is rejected.
        void decode_misc_mem(const uint32_t raw, DecodedInstr& instr) {
            instr.fmt = Format::I;
            instr.op = (funct3_of(raw) == encoding::funct3::FENCE) ? Op::FENCE : Op::ILLEGAL;
        }

        // SYSTEM (I-Type): ECALL, EBREAK. Both require rd == rs1 == funct3 == 0
        // and are told apart by funct12. Any other encoding (e.g. the CSR
        // instructions from Zicsr) is rejected for now.
        void decode_system(const uint32_t raw, DecodedInstr& instr) {
            instr.fmt = Format::I;

            const bool well_formed = funct3_of(raw) == encoding::funct3::PRIV &&
                                     rd_of(raw) == 0 && rs1_of(raw) == 0;
            if (!well_formed) {
                instr.op = Op::ILLEGAL;
                return;
            }

            switch (funct12_of(raw)) {
                case encoding::funct12::ECALL:  instr.op = Op::ECALL;  break;
                case encoding::funct12::EBREAK: instr.op = Op::EBREAK; break;
                default:                        instr.op = Op::ILLEGAL; break;
            }
        }

        // Canonical record for an undecodable word: only raw and pc survive,
        // so no stray register indices leak into later pipeline stages.
        DecodedInstr make_illegal(const uint32_t raw, const uint32_t pc) {
            DecodedInstr instr;
            instr.raw = raw;
            instr.pc = pc;
            return instr; // op = ILLEGAL, fmt = UNKNOWN by default
        }

    }

    DecodedInstr Decoder::decode(const uint32_t raw, const uint32_t pc) {
        DecodedInstr instr = make_illegal(raw, pc);

        switch (opcode_of(raw)) {
            case encoding::opcode::OP:       decode_op(raw, instr);                     break;
            case encoding::opcode::OP_IMM:   decode_op_imm(raw, instr);                 break;
            case encoding::opcode::LOAD:     decode_load(raw, instr);                   break;
            case encoding::opcode::STORE:    decode_store(raw, instr);                  break;
            case encoding::opcode::BRANCH:   decode_branch(raw, instr);                 break;
            case encoding::opcode::LUI:      decode_upper_imm(raw, Op::LUI, instr);     break;
            case encoding::opcode::AUIPC:    decode_upper_imm(raw, Op::AUIPC, instr);   break;
            case encoding::opcode::JAL:      decode_jal(raw, instr);                    break;
            case encoding::opcode::JALR:     decode_jalr(raw, instr);                   break;
            case encoding::opcode::MISC_MEM: decode_misc_mem(raw, instr);               break;
            case encoding::opcode::SYSTEM:   decode_system(raw, instr);                 break;
            default:                                                                    break;
        }

        // A recognised opcode with an invalid funct3/funct7 may have partially
        // populated fields; normalise so every ILLEGAL result looks the same.
        return (instr.op == Op::ILLEGAL) ? make_illegal(raw, pc) : instr;
    }
}
