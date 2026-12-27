#pragma once

#include <cstdint>
#include <string>

namespace krkrsdl3
{
// Owned values from one outer game iteration. No SDL or UI state.
struct RuntimeSnapshot
{
    std::string version;
    std::string backend;
    int width = 0, height = 0;
    int pixelWidth = 0, pixelHeight = 0;
    double frameMs = 0, logicMs = 0, renderMs = 0;
    std::uint64_t frame = 0;
};
}
