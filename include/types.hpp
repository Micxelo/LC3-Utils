#pragma once

#include <cstdint>

namespace lc3
{

using Word = std::uint16_t;
static_assert(sizeof(Word) == 2, "Word must be 2 bytes");

}  // namespace lc3
