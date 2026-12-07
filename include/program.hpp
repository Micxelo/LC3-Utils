#pragma once

#include <charconv>
#include <cstddef>
#include <istream>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#include "machine.hpp"

namespace lc3
{

/// @brief Read a textual .bin image. The first word is both load address and entry point.
inline void LoadProgram(Machine& machine, std::istream& input)
{
    std::optional<Word> origin;
    std::vector<Word>   image;
    std::size_t         lineNumber = 0;

    for (std::string line; std::getline(input, line);)
    {
        ++lineNumber;
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty())
            continue;

        Word        word{};
        const char* end    = line.data() + line.size();
        const auto  result = std::from_chars(line.data(), end, word, 2);
        if (line.size() != 16 || result.ec != std::errc{} || result.ptr != end)
            throw std::invalid_argument("Expected 16 binary digits on line " + std::to_string(lineNumber));

        if (!origin)
            origin = word;
        else
        {
            if (image.size() == Machine::AddressSpace - static_cast<std::size_t>(*origin))
                throw std::out_of_range("Program exceeds LC-3 address space");

            image.push_back(word);
        }
    }

    if (input.bad() || !input.eof())
        throw std::runtime_error("Could not read the LC-3 program image");
    if (!origin)
        throw std::invalid_argument("Program image is missing its load address");

    machine.Load(image, *origin);
}

}  // namespace lc3
