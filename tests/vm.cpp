#include <array>
#include <cstdint>
#include <exception>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string_view>

#include "machine.hpp"
#include "program.hpp"
#include "iotraps.hpp"

namespace
{

using lc3::ConditionCode;
using lc3::Machine;
using lc3::Register;
using lc3::Word;

void Check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void TestImageAndReset()
{
    Machine machine;
    machine.WriteMemory(0x1234, 1);
    std::istringstream program{"\r\n0011000000000000\r\n0101000000100000\r\n\r\n0001000000100101\r\n1111000000100101"};
    lc3::LoadProgram(machine, program);
    Check(machine.GetProgramCounter() == 0x3000, "Program image sets entry PC");
    Check(machine.ReadMemory(0x1234) == 0, "Loading clears memory outside the program");

    machine.Step();  // AND R0, R0, #0
    machine.Step();  // ADD R0, R0, #5
    Check(machine.ReadRegister(Register::R0) == 5, "Run the assignment image");

    std::istringstream invalid{"0011000000000000\n0101000000100002\n"};
    try
    {
        lc3::LoadProgram(machine, invalid);
        Check(false, "Reject a non-binary digit");
    }
    catch (const std::invalid_argument&)
    {
    }
    std::istringstream tooLong{"1111111111111111\n0000000000000000\n0000000000000000\n"};
    try
    {
        lc3::LoadProgram(machine, tooLong);
        Check(false, "Reject an image that wraps past xFFFF");
    }
    catch (const std::out_of_range&)
    {
    }
    Check(machine.GetProgramCounter() == 0x3002, "Failed loads preserve PC");
    Check(machine.ReadRegister(Register::R0) == 5, "Failed loads preserve registers");

    machine.WriteMemory(0x3000, 0);
    machine.WriteMemory(0x6000, 1);
    machine.Halt();
    machine.Reset();
    Check(machine.GetProgramCounter() == 0x3000, "Reset restores entry PC");
    Check(machine.ReadRegister(Register::R0) == 0, "Reset zeroes registers");
    Check(machine.GetProcessorStatus() == 0x8002, "Reset restores user mode and Z");
    Check(machine.ReadMemory(0x3000) == 0x5020 && machine.ReadMemory(0x6000) == 0,
          "Reset restores the full initial memory image");
    Check(!machine.IsHalted(), "Reset resumes a halted VM");
}

void TestArithmetic()
{
    Machine machine;
    machine.Load(std::array<Word, 5>{0x1042, 0x103F, 0x5602, 0x58F0, 0x9B3F}, 0x3000);
    machine.WriteRegister(Register::R1, 0xFFFF);
    machine.WriteRegister(Register::R2, 1);
    machine.Step();
    Check(machine.ReadRegister(Register::R0) == 0 && machine.GetConditionCode() == ConditionCode::Zero,
          "ADD register wraps and updates Z");
    machine.Step();
    Check(machine.ReadRegister(Register::R0) == 0xFFFF && machine.GetConditionCode() == ConditionCode::Negative,
          "ADD imm5 sign-extends and updates N");
    machine.Step();
    Check(machine.ReadRegister(Register::R3) == 1 && machine.GetConditionCode() == ConditionCode::Positive,
          "AND register updates P");
    machine.Step();
    Check(machine.ReadRegister(Register::R4) == 0 && machine.GetConditionCode() == ConditionCode::Zero,
          "AND imm5 updates Z");
    machine.Step();
    Check(machine.ReadRegister(Register::R5) == 0xFFFF && machine.GetConditionCode() == ConditionCode::Negative,
          "NOT complements all 16 bits");
}

void TestMemoryInstructions()
{
    Machine machine;
    machine.Load(std::array<Word, 7>{0x21FE, 0xA40E, 0x687F, 0xE7FF, 0x3011, 0xB80A, 0x767E}, 0x3000);
    machine.WriteMemory(0x2FFF, 0xFECA);
    machine.WriteMemory(0x3010, 0xFF00);
    machine.WriteMemory(0xFFFF, 0x8000);
    machine.Step();
    Check(machine.ReadRegister(Register::R0) == 0xFECA && machine.GetConditionCode() == ConditionCode::Negative,
          "LD uses the incremented PC and a signed offset");
    machine.Step();
    Check(machine.ReadRegister(Register::R2) == 0 && machine.GetConditionCode() == ConditionCode::Zero,
          "LDI follows the pointer and sets the condition code");
    machine.Step();
    Check(machine.ReadRegister(Register::R4) == 0x8000 && machine.GetConditionCode() == ConditionCode::Negative,
          "LDR wraps the base plus offset");
    machine.Step();
    Check(machine.ReadRegister(Register::R3) == 0x3003 && machine.GetConditionCode() == ConditionCode::Negative,
          "LEA writes the effective address and preserves the condition code in the third edition");
    machine.Step();
    Check(machine.ReadMemory(0x3016) == 0xFECA, "ST writes the PC-relative word");
    machine.Step();
    Check(machine.ReadMemory(0xFF00) == 0x8000, "STI writes through the pointer");
    machine.Step();
    Check(machine.ReadMemory(0xFFFE) == 0x3003, "STR wraps the base plus offset");
    Check(machine.GetConditionCode() == ConditionCode::Negative, "Store instructions preserve condition codes");
}

void TestControlFlow()
{
    Machine machine;
    machine.Load(std::array<Word, 1>{0x0201}, 0xFFFF);  // BRp #1
    machine.WriteMemory(0, 0x05FE);                     // BRz #-2
    machine.Step();
    Check(machine.GetProgramCounter() == 0, "Untaken branch wraps the incremented PC");
    machine.Step();
    Check(machine.GetProgramCounter() == 0xFFFF, "Taken branch wraps a signed PC-relative target");

    machine.Load(std::array<Word, 5>{0x4802, 0x41C0, 0, 0xC1C0, 0xC040}, 0x3000);
    machine.Step();
    Check(machine.GetProgramCounter() == 0x3003 && machine.ReadRegister(Register::R7) == 0x3001, "JSR sets R7");
    machine.Step();
    Check(machine.GetProgramCounter() == 0x3001, "RET returns via R7");
    machine.WriteRegister(Register::R7, 0x3004);
    machine.Step();
    Check(machine.GetProgramCounter() == 0x3004 && machine.ReadRegister(Register::R7) == 0x3002,
          "JSRR R7 reads its target before replacing R7");
    machine.WriteRegister(Register::R1, 0x1234);
    machine.Step();
    Check(machine.GetProgramCounter() == 0x1234, "JMP reads its base register");
}

void TestGuestTrapsAndExceptions()
{
    Machine machine;
    machine.Load(std::array<Word, 4>{0xF040, 0x8000, 0xD000, 0xC001}, 0x3000);
    machine.WriteRegister(Register::R6, 0x5000);
    machine.WriteRegister(Register::R7, 0xABCD);
    machine.SetConditionCode(ConditionCode::Negative);
    machine.WriteMemory(0x0040, 0x2800);
    machine.WriteMemory(0x0041, 0x2900);
    machine.WriteMemory(0x2800, 0xF041);
    machine.WriteMemory(0x2801, 0x8000);
    machine.WriteMemory(0x2900, 0x8000);
    machine.WriteMemory(0x0100, 0x2801);
    machine.WriteMemory(0x0101, 0x2801);

    machine.Step(
        [](Machine& vm, std::uint8_t vector)
        {
            Check(vector == 0x40 && vm.GetProgramCounter() == 0x3001, "Trap handler receives vector and next PC");
            return false;
        });
    Check(machine.GetProgramCounter() == 0x2800 && machine.GetProcessorStatus() == 0x0004,
          "Guest TRAP enters supervisor mode via the vector table");
    Check(machine.ReadRegister(Register::R6) == 0x2FFE && machine.ReadMemory(0x2FFE) == 0x3001 &&
              machine.ReadMemory(0x2FFF) == 0x8004,
          "Guest TRAP saves PC and PSR on the supervisor stack");
    machine.Step();
    Check(machine.GetProgramCounter() == 0x2900 && machine.ReadRegister(Register::R6) == 0x2FFC,
          "Nested TRAP reuses the supervisor stack");
    machine.Step();
    Check(machine.GetProgramCounter() == 0x2801 && machine.GetProcessorStatus() == 0x0004,
          "Nested RTI returns to supervisor mode");
    machine.SetConditionCode(ConditionCode::Positive);
    machine.Step();
    Check(machine.GetProgramCounter() == 0x3001 && machine.GetProcessorStatus() == 0x8004,
          "Guest RTI restores PC, flags and privilege");
    Check(machine.ReadRegister(Register::R6) == 0x5000 && machine.ReadRegister(Register::R7) == 0xABCD,
          "Guest TRAP and RTI preserve user R6 and R7");

    machine.Step();
    Check(machine.GetProgramCounter() == 0x2801 && machine.ReadMemory(0x2FFE) == 0x3001,
          "User-mode RTI dispatches the privilege exception and saves the faulting PC");
    machine.WriteMemory(0x2FFE, 0x3002);
    machine.Step();
    machine.Step();
    Check(machine.GetProgramCounter() == 0x2801 && machine.ReadMemory(0x2FFE) == 0x3002,
          "Reserved opcode dispatches the illegal-opcode exception and saves the faulting PC");
    machine.WriteMemory(0x2FFE, 0x3003);
    machine.Step();
    try
    {
        machine.Step();
        Check(false, "Reject an instruction whose fixed bits are malformed");
    }
    catch (const std::runtime_error& error)
    {
        Check(std::string_view(error.what()).starts_with("Malformed LC-3 instruction"), "Report malformed instruction");
    }
    Check(machine.GetProgramCounter() == 0x3003, "A malformed instruction leaves PC at the bad word");
}

void TestTerminalTraps()
{
    Machine machine;
    machine.Load(std::array<Word, 6>{0xF020, 0xF021, 0xF022, 0xF024, 0xF023, 0xF025}, 0x3000);
    machine.SetConditionCode(ConditionCode::Negative);
    machine.WriteRegister(Register::R7, 0xABCD);
    std::istringstream         input{"\xE9Z"};
    std::ostringstream         output;
    const Machine::TrapHandler trap = [&](Machine& vm, std::uint8_t vector)
    { return lc3::HandleTerminalTrap(vm, vector, input, output); };

    machine.Step(trap);
    Check(machine.ReadRegister(Register::R0) == 0x00E9 && output.str().empty(), "GETC zero-extends without echoing");
    machine.WriteRegister(Register::R0, 0xFFE9);
    machine.Step(trap);
    Check(output.str() == "\xE9", "OUT emits the low byte");
    machine.Poke(0x4000, std::array<Word, 3>{'H', 'i', 0});
    machine.WriteRegister(Register::R0, 0x4000);
    machine.Step(trap);
    Check(output.str() == "\xE9Hi", "PUTS emits one character per word");
    machine.WriteMemory(0xFFFF, 0x4241);
    machine.WriteMemory(0x0000, 0x0043);
    machine.WriteRegister(Register::R0, 0xFFFF);
    machine.Step(trap);
    Check(output.str() == "\xE9HiABC", "PUTSP emits low then high byte and stops at NUL");
    machine.Run(trap);
    Check(output.str() == "\xE9HiABC\nInput a character> Z\n" && machine.ReadRegister(Register::R0) == 'Z',
          "IN prompts and echoes a character without requiring a newline");
    Check(machine.IsHalted() && machine.GetProgramCounter() == 0x3006, "HALT stops at the end of the image");
    Check(machine.ReadRegister(Register::R7) == 0xABCD && machine.GetProcessorStatus() == 0x8004,
          "Host TRAPs preserve R7 and PSR");
    machine.Step(trap);
    Check(machine.GetProgramCounter() == 0x3006, "Step is idle after HALT");
}

}  // namespace

int main()
{
    try
    {
        TestImageAndReset();
        TestArithmetic();
        TestMemoryInstructions();
        TestControlFlow();
        TestGuestTrapsAndExceptions();
        TestTerminalTraps();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
