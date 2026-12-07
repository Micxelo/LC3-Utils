#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <variant>

#include "types.hpp"

namespace lc3
{

/// @brief Extract the bits from start to end (inclusive) from a value, with 0 <= start <= end < 32.
[[nodiscard]] constexpr Word Bits(Word value, std::size_t start, std::size_t end) noexcept
{
    const std::uint32_t mask = (std::uint32_t{1} << (end - start + 1)) - 1;
    return static_cast<Word>((static_cast<std::uint32_t>(value) >> start) & mask);
}

/// @brief Sign-extend a value of a given width to 16 bits.
[[nodiscard]] constexpr std::int16_t SignExtend(Word value, std::size_t width) noexcept
{
    const std::uint32_t mask = (std::uint32_t{1} << width) - 1;
    const std::uint32_t sign = std::uint32_t{1} << (width - 1);

    const std::uint32_t raw = static_cast<std::uint32_t>(value) & mask;

    const std::int32_t result =
        (raw & sign) ? static_cast<std::int32_t>(raw) - static_cast<std::int32_t>(std::uint32_t{1} << width) :
                       static_cast<std::int32_t>(raw);

    return static_cast<std::int16_t>(result);
}

enum class Opcode : std::uint8_t
{
    ADD = 0b0001,
    AND = 0b0101,
    NOT = 0b1001,

    LD  = 0b0010,
    LDI = 0b1010,
    LDR = 0b0110,
    LEA = 0b1110,
    ST  = 0b0011,
    STI = 0b1011,
    STR = 0b0111,

    BR  = 0b0000,
    JMP = 0b1100,  // RET is JMP R7
    JSR = 0b0100,  // Shared by JSR and JSRR.

    // 0b1101 is reserved

    TRAP = 0b1111,
    RTI  = 0b1000,
};

struct Br
{
    std::uint8_t nzp;  // Mask of the N, Z, and P condition-code bits.
    std::int16_t offset;
};

struct AddReg
{
    std::uint8_t dr;
    std::uint8_t sr1;
    std::uint8_t sr2;
};

struct AddImm5
{
    std::uint8_t dr;
    std::uint8_t sr1;
    std::int16_t imm;
};

struct Ld
{
    std::uint8_t dr;
    std::int16_t offset;
};

struct St
{
    std::uint8_t sr;
    std::int16_t offset;
};

struct Jsr
{
    std::int16_t offset;
};

struct Jsrr
{
    std::uint8_t base;
};

struct AndReg
{
    std::uint8_t dr;
    std::uint8_t sr1;
    std::uint8_t sr2;
};

struct AndImm5
{
    std::uint8_t dr;
    std::uint8_t sr1;
    std::int16_t imm;
};

struct Ldr
{
    std::uint8_t dr;
    std::uint8_t base;
    std::int16_t offset;
};

struct Str
{
    std::uint8_t sr;
    std::uint8_t base;
    std::int16_t offset;
};

struct Rti
{
};

struct Not
{
    std::uint8_t dr;
    std::uint8_t sr;
};

struct Ldi
{
    std::uint8_t dr;
    std::int16_t offset;
};

struct Sti
{
    std::uint8_t sr;
    std::int16_t offset;
};

struct Jmp
{
    std::uint8_t base;
};

struct Lea
{
    std::uint8_t dr;
    std::int16_t offset;
};

struct Trap
{
    std::uint8_t vector;
};

// clang-format off

// LC3 instructions
using Instruction = std::variant<
    Br,
    AddReg,
    AddImm5,
    Ld,
    St,
    Jsr,
    Jsrr,
    AndReg,
    AndImm5,
    Ldr,
    Str,
    Rti,
    Not,
    Ldi,
    Sti,
    Jmp,
    Lea,
    Trap
>;

// clang-format on

class DecodedInstruction
{
public:
    [[nodiscard]] constexpr Opcode GetOpcode() const noexcept
    {
        return static_cast<Opcode>(Bits(raw_, 12, 15));
    }
    [[nodiscard]] constexpr const Instruction& GetInstruction() const noexcept
    {
        return instruction_;
    }
    [[nodiscard]] constexpr Word GetRaw() const noexcept
    {
        return raw_;
    }

private:
    constexpr DecodedInstruction(Word raw, Instruction instruction) noexcept
        : raw_(raw), instruction_(std::move(instruction))
    {
    }

    Word        raw_;
    Instruction instruction_;

    friend constexpr std::optional<DecodedInstruction> Decode(Word raw) noexcept;
};

/// @brief Decode a raw LC3 instruction into its opcode and operands.
/// @returns An optional containing the decoded instruction if the raw instruction is valid, or std::nullopt for a
/// reserved opcode or a mismatch in the fixed bits.
[[nodiscard]] constexpr std::optional<DecodedInstruction> Decode(Word raw) noexcept
{
    const auto opcode    = static_cast<Opcode>(Bits(raw, 12, 15));
    const auto bits11To9 = static_cast<std::uint8_t>(Bits(raw, 9, 11));
    const auto bits8To6  = static_cast<std::uint8_t>(Bits(raw, 6, 8));

    switch (opcode)
    {
        case Opcode::BR:
            return DecodedInstruction{raw, Br{bits11To9, SignExtend(raw, 9)}};

        case Opcode::ADD:
        case Opcode::AND:
        {
            if (Bits(raw, 5, 5) != 0)
            {
                const auto imm = SignExtend(raw, 5);
                if (opcode == Opcode::ADD)
                    return DecodedInstruction{raw, AddImm5{bits11To9, bits8To6, imm}};

                return DecodedInstruction{raw, AndImm5{bits11To9, bits8To6, imm}};
            }

            if (Bits(raw, 3, 4) != 0)
                return std::nullopt;

            const auto sr2 = static_cast<std::uint8_t>(Bits(raw, 0, 2));
            if (opcode == Opcode::ADD)
                return DecodedInstruction{raw, AddReg{bits11To9, bits8To6, sr2}};

            return DecodedInstruction{raw, AndReg{bits11To9, bits8To6, sr2}};
        }

        case Opcode::LD:
            return DecodedInstruction{raw, Ld{bits11To9, SignExtend(raw, 9)}};

        case Opcode::LDI:
            return DecodedInstruction{raw, Ldi{bits11To9, SignExtend(raw, 9)}};

        case Opcode::LEA:
            return DecodedInstruction{raw, Lea{bits11To9, SignExtend(raw, 9)}};

        case Opcode::ST:
            return DecodedInstruction{raw, St{bits11To9, SignExtend(raw, 9)}};

        case Opcode::STI:
            return DecodedInstruction{raw, Sti{bits11To9, SignExtend(raw, 9)}};

        case Opcode::JSR:
            if (Bits(raw, 11, 11) != 0)
                return DecodedInstruction{raw, Jsr{SignExtend(raw, 11)}};

            if (Bits(raw, 9, 10) != 0 || Bits(raw, 0, 5) != 0)
                return std::nullopt;

            return DecodedInstruction{raw, Jsrr{bits8To6}};

        case Opcode::LDR:
            return DecodedInstruction{raw, Ldr{bits11To9, bits8To6, SignExtend(raw, 6)}};

        case Opcode::STR:
            return DecodedInstruction{raw, Str{bits11To9, bits8To6, SignExtend(raw, 6)}};

        case Opcode::RTI:
            if (Bits(raw, 0, 11) != 0)
                return std::nullopt;

            return DecodedInstruction{raw, Rti{}};

        case Opcode::NOT:
            if (Bits(raw, 0, 5) != 0x3F)
                return std::nullopt;

            return DecodedInstruction{raw, Not{bits11To9, bits8To6}};

        case Opcode::JMP:
            if (bits11To9 != 0 || Bits(raw, 0, 5) != 0)
                return std::nullopt;

            return DecodedInstruction{raw, Jmp{bits8To6}};

        case Opcode::TRAP:
            if (Bits(raw, 8, 11) != 0)
                return std::nullopt;

            return DecodedInstruction{raw, Trap{static_cast<std::uint8_t>(Bits(raw, 0, 7))}};
    }

    return std::nullopt;
}

}  // namespace lc3
