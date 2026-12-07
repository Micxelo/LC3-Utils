#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

#include "instruction.hpp"
#include "types.hpp"

namespace lc3
{

enum class ConditionCode : std::uint8_t
{
    Positive = 1u << 0,
    Zero     = 1u << 1,
    Negative = 1u << 2
};

enum class Register : std::uint8_t
{
    R0 = 0,
    R1 = 1,
    R2 = 2,
    R3 = 3,
    R4 = 4,
    R5 = 5,
    R6 = 6,
    R7 = 7
};

class Machine final
{
public:
    static constexpr std::size_t Addressability = sizeof(Word);
    static constexpr std::size_t AddressSpace   = std::size_t{1} << (Addressability * 8);

    // The handler sees the incremented PC. Return false without changing state to use the guest vector table.
    using TrapHandler = std::function<bool(Machine&, std::uint8_t)>;

private:
    static constexpr Word ConditionCodeMask      = 0x0007;
    static constexpr Word UserModeBit            = 0x8000;
    static constexpr Word InitialStatus          = UserModeBit | static_cast<Word>(ConditionCode::Zero);
    static constexpr Word InitialSupervisorStack = 0x3000;
    static constexpr Word PrivilegeException     = 0x0100;
    static constexpr Word IllegalOpcodeException = 0x0101;

    std::array<Word, AddressSpace> memory_{};
    std::array<Word, AddressSpace> initialMemory_{};
    std::array<Word, 8>            registers_{};

    Word programCounter_{};
    Word entryPoint_{};
    Word processorStatus_{InitialStatus};
    Word savedStackPointer_{InitialSupervisorStack};  // R6 holds the active stack pointer.
    bool halted_{false};

public:
    void Load(std::span<const Word> image, Word entryPoint)
    {
        if (image.size() > AddressSpace - static_cast<std::size_t>(entryPoint))
            throw std::out_of_range("Image size exceeds LC3 address space");

        initialMemory_.fill(0);
        std::copy(image.begin(), image.end(), initialMemory_.begin() + entryPoint);
        entryPoint_ = entryPoint;
        Reset();
    }

    void Reset()
    {
        memory_ = initialMemory_;
        registers_.fill(0);

        programCounter_    = entryPoint_;
        processorStatus_   = InitialStatus;
        savedStackPointer_ = InitialSupervisorStack;
        halted_            = false;
    }

    /// @brief Execute one instruction from the current PC. A halted machine remains idle until reset.
    void Step(const TrapHandler& handleTrap = {})
    {
        if (halted_)
            return;

        const auto address = programCounter_;
        const auto raw     = ReadMemory(address);
        const auto decoded = Decode(raw);
        if (!decoded)
        {
            if (Bits(raw, 12, 15) != 0xD)
                throw std::runtime_error("Malformed LC-3 instruction at address " + std::to_string(address));

            EnterSupervisor(IllegalOpcodeException, address);
            return;
        }

        programCounter_         = AddOffset(address, 1);
        const auto& instruction = decoded->GetInstruction();
        if (const auto* trap = std::get_if<Trap>(&instruction); trap && handleTrap && handleTrap(*this, trap->vector))
            return;

        std::visit([this](const auto& operation) { Execute(operation); }, instruction);
    }

    /// @brief Resume at the current PC and execute until halted.
    void Run(const TrapHandler& handleTrap = {})
    {
        while (!halted_)
            Step(handleTrap);
    }

    [[nodiscard]] constexpr Word ReadMemory(Word address) const noexcept
    {
        return memory_[static_cast<std::size_t>(address)];
    }

    void WriteMemory(Word address, Word value) noexcept
    {
        memory_[static_cast<std::size_t>(address)] = value;
    }

    /// @brief Peek at a range of memory without modifying the machine state.
    /// @exception std::out_of_range if the range exceeds the LC3 address space.
    [[nodiscard]] std::span<const Word> Peek(Word address, std::size_t length) const
    {
        if (length > AddressSpace - static_cast<std::size_t>(address))
            throw std::out_of_range("Peek range exceeds LC3 address space");

        return std::span<const Word>(memory_.data() + address, length);
    }

    /// @brief Poke a range of memory.
    /// @exception std::out_of_range if the range exceeds the LC3 address space.
    void Poke(Word address, std::span<const Word> data)
    {
        if (data.size() > AddressSpace - static_cast<std::size_t>(address))
            throw std::out_of_range("Poke range exceeds LC3 address space");

        if (!data.empty())
            std::memmove(memory_.data() + address, data.data(), data.size_bytes());
    }

    [[nodiscard]] constexpr Word ReadRegister(Register reg) const noexcept
    {
        return registers_[static_cast<std::size_t>(reg)];
    }

    [[nodiscard]] constexpr Word ReadRegister(std::uint8_t index) const noexcept
    {
        return ReadRegister(static_cast<Register>(index));
    }

    void WriteRegister(Register reg, Word value) noexcept
    {
        registers_[static_cast<std::size_t>(reg)] = value;
    }

    [[nodiscard]] constexpr Word GetProgramCounter() const noexcept
    {
        return programCounter_;
    }

    void SetProgramCounter(Word value) noexcept
    {
        programCounter_ = value;
    }

    [[nodiscard]] constexpr Word GetProcessorStatus() const noexcept
    {
        return processorStatus_;
    }

    [[nodiscard]] constexpr ConditionCode GetConditionCode() const noexcept
    {
        return static_cast<ConditionCode>(processorStatus_ & ConditionCodeMask);
    }

    /// @brief Set the condition code.
    /// @exception std::invalid_argument if the condition code is not one of the valid values.
    void SetConditionCode(ConditionCode cc)
    {
        if (cc != ConditionCode::Negative && cc != ConditionCode::Zero && cc != ConditionCode::Positive)
            throw std::invalid_argument("Invalid condition code");

        processorStatus_ = static_cast<Word>((processorStatus_ & ~ConditionCodeMask) | static_cast<Word>(cc));
    }

    [[nodiscard]] constexpr bool IsHalted() const noexcept
    {
        return halted_;
    }

    void Halt() noexcept
    {
        halted_ = true;
    }

private:
    [[nodiscard]] static constexpr Word AddOffset(Word base, std::int16_t offset) noexcept
    {
        return static_cast<Word>(base + offset);
    }

    /// @brief Write a result to a register and update the condition code.
    /// @param index The register index (0-7).
    /// @param value The value to write.
    void WriteResult(std::uint8_t index, Word value)
    {
        WriteRegister(static_cast<Register>(index), value);
        if (value == 0)
            SetConditionCode(ConditionCode::Zero);
        else if ((value & 0x8000u) != 0)
            SetConditionCode(ConditionCode::Negative);
        else
            SetConditionCode(ConditionCode::Positive);
    }

    void JumpToSubroutine(Word target) noexcept
    {
        WriteRegister(Register::R7, programCounter_);
        programCounter_ = target;
    }

    void RestoreProcessorStatus(Word status) noexcept
    {
        if (((processorStatus_ ^ status) & UserModeBit) != 0)
            std::swap(registers_[static_cast<std::size_t>(Register::R6)], savedStackPointer_);

        processorStatus_ = status;
    }

    void EnterSupervisor(Word vectorAddress, Word returnAddress) noexcept
    {
        const Word previousStatus = processorStatus_;
        RestoreProcessorStatus(static_cast<Word>(previousStatus & ~UserModeBit));
        const Word stack = AddOffset(ReadRegister(Register::R6), -2);
        WriteMemory(AddOffset(stack, 1), previousStatus);
        WriteMemory(stack, returnAddress);
        WriteRegister(Register::R6, stack);
        programCounter_ = ReadMemory(vectorAddress);
    }

    void Execute(Br instr) noexcept
    {
        if ((instr.nzp & static_cast<std::uint8_t>(GetConditionCode())) != 0)
            programCounter_ = AddOffset(programCounter_, instr.offset);
    }

    void Execute(AddReg instr)
    {
        WriteResult(instr.dr, static_cast<Word>(ReadRegister(instr.sr1) + ReadRegister(instr.sr2)));
    }

    void Execute(AddImm5 instr)
    {
        WriteResult(instr.dr, AddOffset(ReadRegister(instr.sr1), instr.imm));
    }

    void Execute(AndReg instr)
    {
        WriteResult(instr.dr, static_cast<Word>(ReadRegister(instr.sr1) & ReadRegister(instr.sr2)));
    }

    void Execute(AndImm5 instr)
    {
        WriteResult(instr.dr, static_cast<Word>(ReadRegister(instr.sr1) & static_cast<Word>(instr.imm)));
    }

    void Execute(Not instr)
    {
        WriteResult(instr.dr, static_cast<Word>(~ReadRegister(instr.sr)));
    }

    void Execute(Ld instr)
    {
        WriteResult(instr.dr, ReadMemory(AddOffset(programCounter_, instr.offset)));
    }

    void Execute(Ldi instr)
    {
        WriteResult(instr.dr, ReadMemory(ReadMemory(AddOffset(programCounter_, instr.offset))));
    }

    void Execute(Ldr instr)
    {
        WriteResult(instr.dr, ReadMemory(AddOffset(ReadRegister(instr.base), instr.offset)));
    }

    void Execute(Lea instr) noexcept
    {
        WriteRegister(static_cast<Register>(instr.dr), AddOffset(programCounter_, instr.offset));
    }

    void Execute(St instr) noexcept
    {
        WriteMemory(AddOffset(programCounter_, instr.offset), ReadRegister(instr.sr));
    }

    void Execute(Sti instr) noexcept
    {
        WriteMemory(ReadMemory(AddOffset(programCounter_, instr.offset)), ReadRegister(instr.sr));
    }

    void Execute(Str instr) noexcept
    {
        WriteMemory(AddOffset(ReadRegister(instr.base), instr.offset), ReadRegister(instr.sr));
    }

    void Execute(Jmp instr) noexcept
    {
        programCounter_ = ReadRegister(instr.base);
    }

    void Execute(Jsr instr) noexcept
    {
        JumpToSubroutine(AddOffset(programCounter_, instr.offset));
    }

    void Execute(Jsrr instr) noexcept
    {
        JumpToSubroutine(ReadRegister(instr.base));
    }

    void Execute(Rti) noexcept
    {
        if ((processorStatus_ & UserModeBit) != 0)
        {
            EnterSupervisor(PrivilegeException, AddOffset(programCounter_, -1));
            return;
        }

        const Word stack  = ReadRegister(Register::R6);
        const Word target = ReadMemory(stack);
        const Word status = ReadMemory(AddOffset(stack, 1));
        WriteRegister(Register::R6, AddOffset(stack, 2));
        RestoreProcessorStatus(status);
        programCounter_ = target;
    }

    void Execute(Trap instruction) noexcept
    {
        EnterSupervisor(instruction.vector, programCounter_);
    }
};

}  // namespace lc3
