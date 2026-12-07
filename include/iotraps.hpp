#pragma once

#include <cstddef>
#include <cstdint>
#include <istream>
#include <ostream>
#include <stdexcept>

#include "machine.hpp"

namespace lc3
{
namespace detail
{

inline unsigned char ReadTrapCharacter(std::istream& input, std::ostream& output)
{
    output.flush();
    const auto character = input.get();
    if (character == std::char_traits<char>::eof())
        throw std::runtime_error("TRAP could not read a character from the input stream");

    return static_cast<unsigned char>(character);
}

inline void WriteTrapString(const Machine& machine, std::ostream& output, bool packed)
{
    Word address = machine.ReadRegister(Register::R0);
    for (std::size_t words = 0; words < Machine::AddressSpace; ++words)
    {
        const Word word = machine.ReadMemory(address);
        const auto low  = static_cast<char>(word & 0x00FFu);
        if (word == 0 || (packed && low == '\0'))
            return;

        output.put(low);
        if (packed)
        {
            const auto high = static_cast<char>(word >> 8);
            if (high == '\0')
                return;
            output.put(high);
        }

        address = static_cast<Word>(address + 1);
    }

    throw std::runtime_error("Unterminated LC-3 string");
}

}  // namespace detail

/// @brief Supply host implementations for the six standard TRAP vectors.
inline bool HandleTerminalTrap(Machine& machine, std::uint8_t vector, std::istream& input, std::ostream& output)
{
    switch (vector)
    {
        case 0x20:  // GETC
            machine.WriteRegister(Register::R0, detail::ReadTrapCharacter(input, output));
            return true;

        case 0x21:  // OUT
            output.put(static_cast<char>(machine.ReadRegister(Register::R0) & 0x00FFu));
            return true;

        case 0x22:  // PUTS
            detail::WriteTrapString(machine, output, false);
            return true;

        case 0x23:  // IN
        {
            output << "\nInput a character> ";
            const auto character = detail::ReadTrapCharacter(input, output);
            machine.WriteRegister(Register::R0, character);
            output.put(static_cast<char>(character));
            output.put('\n');
            return true;
        }

        case 0x24:  // PUTSP
            detail::WriteTrapString(machine, output, true);
            return true;

        case 0x25:  // HALT
            machine.Halt();
            return true;

        default:
            return false;
    }
}

}  // namespace lc3
