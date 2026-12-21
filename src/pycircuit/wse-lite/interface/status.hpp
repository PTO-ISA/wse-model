#pragma once

#include "ports.hpp"
#include <set>
#include <stdexcept>

namespace wse {
struct DeviceFault : std::runtime_error {
  using std::runtime_error::runtime_error;
};

inline bool completed(const Outputs &out) {
#ifdef WSE_CORE_ONLY
  const auto &done = out.result_2;
#else
  const auto &done = out.result_83;
#endif
  if (!done.isFullyKnown())
    throw std::runtime_error("unknown device completion");
  return done.value().value();
}

// Only terminal interface failures. Never select a winner or drive a response.
// The current tops expose individual DMA faults and Sync SRAM write strobes.
inline const char *fault(const Outputs &out) {
#ifndef WSE_CORE_ONLY
  if (!out.result_41.isFullyKnown() || !out.result_40.isFullyKnown())
    return "unknown network status";
  if (out.result_41.value().faults.value() ||
      out.result_40.value().fault.value())
    return "Calendar fault";
#else
  if (!out.result_0.isFullyKnown())
    return "unknown Core injection";
#endif
  std::set<unsigned> writes;
  for (auto port : statuses) {
    if (!(out.*port).isFullyKnown())
      return "unknown Core status";
    const auto &s = (out.*port).value();
    if (s.dma.fault.value())
      return "DMA fault";
    // Addresses are range-checked at preload. Both sources commit to the
    // same ideal multi-port array. A duplicate is fatal before this edge.
    for (auto engine : engines) {
      const auto &w = (s.*engine).store;
      if (w.valid.value() && !writes.insert(w.offset.value()).second)
        return "simultaneous writes to one Sync SRAM word";
    }
    for (auto slot : completions) {
      const auto &w = s.dma.*slot;
      if (w.notify.value() && !writes.insert(w.offset.value()).second)
        return "simultaneous writes to one Sync SRAM word";
    }
  }
  return nullptr;
}
} // namespace wse
