#include "../interface/capture.hpp"
#include "../interface/status.hpp"
#include "../loader/boot.hpp"
#include <chrono>
#include <iostream>
#include <optional>
#include <sys/resource.h>

namespace {
using namespace wse;
auto level(bool high) {
  return gfsim::wire<gfsim::Bits<1>>::known(gfsim::Bits<1>{high});
}

class Simulation {
  pyc_dut dut;
  Inputs pins;
  void edge(bool high) {
    pins.pyc_7079635f636c6b = level(high);
    dut.drive(pins);
    check(dut.system().Step() == gfsim::SimStepResult::Running,
          "simulation step failed");
  }
  void pulse() {
    edge(false);
    edge(true);
  }

public:
  const Mask setup_cycles;

  explicit Simulation(const BootImage &image)
      : pins(image.idle()), setup_cycles(image.depth() + 2) {
    dut.system().Build();
    dut.system().Reset();
    pins.pyc_7079635f727374 = level(true);
    pulse();
    pins.pyc_7079635f727374 = level(false);
    const auto idle = pins;
    for (unsigned addr = 0; addr < image.depth(); ++addr) {
      image.preload(pins, addr);
      pulse();
    }
    pins = idle;
    image.start(pins);
    pulse();
    pins.boot = decltype(pins.boot)::known({});
  }

  // No runtime access to the boot image or writable input pins.
  Mask run(Capture *capture, Mask limit, unsigned tail) {
    for (Mask cycle = 1;; ++cycle) {
      edge(false);
      const auto out = dut.sample();
      if (capture)
        capture->record(out);
      auto error = fault(out);
      if (error) {
        // Optionally sample a frozen device for post-mortem analysis.
        while (capture && tail > 0) {
          --tail;
          edge(true);
          edge(false);
          capture->record(dut.sample());
        }
        if (capture)
          capture->finish();
        throw DeviceFault(error);
      }
      if (completed(out))
        return cycle;
      check(!limit || cycle < limit, "cycle limit exceeded");
      edge(true);
    }
  }
};
} // namespace

int main(int argc, char **argv) {
  try {
    // Generated transactional tables use large stack frames.
    rlimit stack{};
    constexpr rlim_t required = 64 * 1024 * 1024;
    check(getrlimit(RLIMIT_STACK, &stack) == 0,
          "cannot inspect simulator stack");
    if (stack.rlim_cur < required) {
      stack.rlim_cur = required;
      check(setrlimit(RLIMIT_STACK, &stack) == 0,
            "need 64 MiB simulator stack");
    }

    unsigned first = 0, tail = 0;
    Mask limit = 0;
    std::optional<Capture> capture;
    for (int i = 1; i < argc; ++i) {
      std::string_view arg(argv[i]);
      if (arg == "--clock-only")
        continue;
      check(i + 1 < argc, "missing argument");
      const char *value = argv[++i];
      if (arg == "--capture")
        capture.emplace(value);
      else if (arg == "--max-cycles")
        limit = std::stoull(value);
      else if (arg == "--fault-tail")
        tail = std::stoul(value);
#ifdef WSE_CORE_ONLY
      else if (arg == "--core-id")
        first = std::stoul(value);
#endif
      else
        throw std::runtime_error("unknown simulation option");
    }

    // Discard the host image before starting the execution clock.
    Simulation sim{BootImage{std::cin, first}};
    const auto start = std::chrono::steady_clock::now();
    auto cycles = sim.run(capture ? &*capture : nullptr, limit, tail);
    if (capture)
      capture->finish();
    double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start)
            .count();
    std::cout << "benchmark,wall_seconds," << seconds << ",cycles," << cycles
              << ",setup_cycles," << sim.setup_cycles << ",cycles_per_second,"
              << cycles / seconds << '\n';
  } catch (const DeviceFault &e) {
    std::cerr << "FAIL " << e.what() << '\n';
    return 2;
  } catch (const std::exception &e) {
    std::cerr << "FAIL " << e.what() << '\n';
    return 1;
  }
}
