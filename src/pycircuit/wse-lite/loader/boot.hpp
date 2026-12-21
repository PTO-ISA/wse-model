#pragma once

#include "replay.hpp"
#ifndef WSE_CORE_ONLY
#include "calendar/image.hpp"
#endif

namespace wse {

// Only the startup path sees decoded instructions, endpoints or maintenance.
struct BootImage {
  unsigned first;
  Replay program;
#ifndef WSE_CORE_ONLY
  cal::Program config;
#endif

  BootImage(std::istream &input, unsigned first)
#ifdef WSE_CORE_ONLY
      : first(first), program(input, first) {
    check(!program.inject_fault(), "fault injection requires SoC");
  }
#else
      : first(first), program(input, first),
        config(program.calendar_rounds(), input, program.inject_fault()) {
  }
#endif

  size_t depth() const {
#ifdef WSE_CORE_ONLY
    return program.depth();
#else
    return std::max(program.depth(), config.entries.size());
#endif
  }

  Inputs idle() const {
    Inputs pins{};
#ifdef WSE_CORE_ONLY
    pins.own = decltype(pins.own)::known(gfsim::Bits<6>{first});
#else
    pins.maintenance = decltype(pins.maintenance)::known({});
    for (auto port : cal::posts)
      pins.*port = decltype(pins.post0)::known({});
#endif
    pins.boot = decltype(pins.boot)::known({});
    for (auto port : images)
      pins.*port = decltype(pins.image0)::known({});
    return pins;
  }

  void preload(Inputs &pins, unsigned addr) const {
    using gfsim::Bits;
    pins.boot =
        decltype(pins.boot)::known({Bits<1>{1}, Bits<12>{addr}, {}, {}});
    for (unsigned i = 0; i < images.size(); ++i) {
      auto data = program.image(first + i, addr);
      pins.*images[i] = decltype(pins.image0)::known(data);
#ifndef WSE_CORE_ONLY
      pins.*cal::posts[i] =
          decltype(pins.post0)::known(config.post(i, data.pe0.ctrl));
#endif
    }
#ifndef WSE_CORE_ONLY
    pins.maintenance = decltype(pins.maintenance)::known(
        addr < config.entries.size() ? config.entries[addr]
                                     : device::Maintenance{});
#endif
  }

  void start(Inputs &pins) const {
    using gfsim::Bits;
    pins.boot = decltype(pins.boot)::known(
        {{}, {}, Bits<1>{1}, Bits<1>{program.auto_release()}});
  }
};
} // namespace wse
