#include <cstdint>
#include <exception>
#include <fstream>
#include <iostream>
#include <stdexcept>

#include "iotraps.hpp"
#include "machine.hpp"
#include "program.hpp"

int main(int argc, char* argv[])
{
    if (argc != 2)
    {
        std::cerr << "Usage: " << argv[0] << " program.bin\n";
        return 2;
    }

    try
    {
        std::ifstream program(argv[1]);
        if (!program)
            throw std::runtime_error("Could not open the program image");

        lc3::Machine machine;
        lc3::LoadProgram(machine, program);
        machine.Run([](lc3::Machine& vm, std::uint8_t vector)
                    { return lc3::HandleTerminalTrap(vm, vector, std::cin, std::cout); });
        if (!std::cout.flush())
            throw std::runtime_error("Could not write the LC-3 output");

        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << argv[1] << ": " << error.what() << '\n';
        return 1;
    }
}
