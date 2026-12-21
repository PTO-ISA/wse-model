// This executable has no simulator instance and links no device implementation.
#include "../interface/capture.hpp"
#include "../interface/status.hpp"
#include "../loader/boot.hpp"
#include "observer.hpp"
#include <filesystem>
#include <iostream>

namespace {
using namespace wse;

// Reconstruct a sample from changes relative to the preceding cycle.
// A record ends with the sentinel block number, including on idle cycles.
void read_sample(std::ifstream &file, Outputs &out) {
  auto *data = reinterpret_cast<char *>(&out);
  uint32_t next = 0;
  for (;;) {
    uint32_t i;
    file.read(reinterpret_cast<char *>(&i), sizeof(i));
    if (i == blocks)
      return;
    check(i >= next && i < blocks, "invalid capture block");
    size_t pos = i * block_size;
    file.read(data + pos, std::min(block_size, sizeof(out) - pos));
    next = i + 1;
  }
}

void analyze(std::ifstream &file, Observer &observer, bool fault_test) {
  Outputs out{};
  file.exceptions(std::ios::badbit | std::ios::failbit);
  for (Mask cycle = 1;; ++cycle) {
    read_sample(file, out);

    bool done = completed(out);
    if (observer.sample(out, cycle, done)) {
      check(fault_test, "unexpected fault capture");
      break;
    }
    if (done) {
      check(!fault_test, "expected receive fault");
      observer.report();
      break;
    }
  }
  check(file.peek() == EOF, "trailing capture records");
}
} // namespace

int main(int argc, char **argv) {
  try {
    check(argc == 2 || argc == 3,
          "expected capture directory and optional trace path");
    const std::filesystem::path dir(argv[1]);
    std::ifstream file(dir / "outputs.bin", std::ios::binary);
    std::ifstream source(dir / "program.txt");
    std::string header;
    unsigned first;
    size_t width{};
    file.read(reinterpret_cast<char *>(&width), sizeof(width));
    check(file.good() && std::getline(source, header) &&
              (std::istringstream(header) >> first) && width == sizeof(Outputs),
          "missing or incompatible capture");
    BootImage image(source, first);
    bool fault = image.program.inject_fault();
    std::optional<Swimlanes> trace;
    if (argc == 3)
      trace.emplace(argv[2], first);
    Observer observer{image.program, first, trace ? &*trace : nullptr};
#ifndef WSE_CORE_ONLY
    observer.calendar.emplace(image.config, fault);
#endif
    analyze(file, observer, fault);
    if (trace)
      trace->finish();
  } catch (const std::exception &error) {
    std::cerr << "FAIL offline analysis: " << error.what() << '\n';
    return 1;
  }
}
