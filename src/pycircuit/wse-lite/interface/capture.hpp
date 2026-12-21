#pragma once
#include "ports.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <type_traits>

namespace wse {
// Private same-build transfer between the simulator and the offline tool.
// Record changed blocks of the sampled output pins, including known masks.
// No signal decoding, predicted events, or callbacks into the simulator.
static_assert(std::is_trivially_copyable_v<Outputs>);
constexpr size_t block_size = 128;
constexpr uint32_t blocks = (sizeof(Outputs) + block_size - 1) / block_size;

class Capture {
  std::ofstream file;
  Outputs previous{};

public:
  explicit Capture(const char *path) {
    file.exceptions(std::ios::failbit | std::ios::badbit);
    file.open(path, std::ios::binary);
    const size_t width = sizeof(Outputs);
    file.write(reinterpret_cast<const char *>(&width), sizeof(width));
  }

  void record(const Outputs &out) {
    auto *data = reinterpret_cast<const char *>(&out);
    auto *last = reinterpret_cast<char *>(&previous);
    for (uint32_t i = 0; i < blocks; ++i) {
      size_t pos = i * block_size;
      size_t size = std::min(block_size, sizeof(out) - pos);
      if (std::memcmp(data + pos, last + pos, size) == 0)
        continue;
      file.write(reinterpret_cast<const char *>(&i), sizeof(i));
      file.write(data + pos, size);
      std::memcpy(last + pos, data + pos, size);
    }
    file.write(reinterpret_cast<const char *>(&blocks), sizeof(blocks));
  }

  void finish() { file.close(); }
};
} // namespace wse
