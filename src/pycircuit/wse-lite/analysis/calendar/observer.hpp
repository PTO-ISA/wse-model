#pragma once

#include "../../loader/calendar/image.hpp"
#include "../../loader/replay.hpp"
#include "../swimlanes.hpp"
#include "statistics.hpp"
#include <optional>

namespace wse::cal {

template <class Wire> auto sample(const Wire &v) {
  check(v.isFullyKnown(), "unknown Calendar output");
  return v.value();
}

// A passive monitor. None of its predictions are connected to DUT inputs.
class Observer {
  const std::vector<Round> &rounds;
  const std::vector<Load> &loads;
  std::array<unsigned, 8> epochs{};
  unsigned index = 0, load = 0, tick = 0;
  Mask accepted = 0, done = 0, start = 0;
  std::array<Monitor, nodes> monitors{};
  Statistics stats{};
  std::optional<Trace> reference;
  Bits<links> previous{};
  Image local{};
  bool expect_fault = false;
  unsigned frozen = 0;

  const Image &image() const {
    const auto &r = rounds.at(index);
    return r.local_only() ? local : loads.at(load - 1).images.at(r.opcode);
  }

public:
  Observer(const Program &image, bool fault)
      : rounds(image.rounds), loads(image.loads), expect_fault(fault) {}

  bool finished() const { return index == rounds.size(); }
  unsigned number() const { return index + 1; }

  void observe(const Outputs &out, Mask cycle, Swimlanes *lanes,
               const Replay &program) {
    auto net = sample(out.result_41);
    auto domain = sample(out.result_40);
    if (net.faults.value()) {
      unsigned first = std::countr_zero(net.faults.value());
      auto receiver = sample(out.*statuses.at(first));
      check(expect_fault && net.faults.value() == bit(1) &&
                (frozen ? receiver.fault.value() && !receiver.done.value() &&
                              !receiver.rx_bytes.value()
                        : receiver.problem.value() == 4) &&
                net.sent == Bits<links>{} && !net.injected.value() &&
                !net.delivered.value(),
            "Calendar fault at core " + std::to_string(first) + " tick " +
                std::to_string(domain.tick.value()) + " code " +
                std::to_string(receiver.problem.value()));
      ++frozen;
      return;
    }
    if (finished())
      return;
    auto &r = rounds[index];
    auto &epoch = epochs[r.opcode];
    unsigned tag = epoch == 255 ? 1 : epoch + 1;
    const auto cmd = sample(out.result_82);
    if (cmd.kind.value() != 0) {
      check(!reference, "unexpected command during a round");
      if (cmd.kind.value() == 3) {
        check(cmd.opcode.value() == r.opcode, "unexpected Calendar launch");
        if (load < loads.size() && loads[load].first_round == number())
          ++load;
        reference.emplace(r, image());
        monitors = {};
        stats = {};
        tick = 0;
        accepted = done = 0;
        start = cycle + 1;
        if (lanes)
          lanes->begin(cycle);
      } else if (lanes) {
        lanes->configuring();
      }
      return;
    }
    if (!reference)
      return;
    check(domain.pyc_73657175656e6365.value() == number(),
          "unexpected Calendar sequence");
    bool active = domain.pyc_72656c65617365.value();
    if (active)
      check(accepted == r.members && domain.seen.value() == accepted &&
                domain.tick.value() == tick,
            "misaligned launch");
    auto event = active ? reference->at(r, tick++) : Event{};
    check(net.injected.value() == event.injected && net.sent == event.sent &&
              net.readable == previous &&
              net.delivered.value() == event.delivered,
          "Calendar traffic mismatch at tick " +
              std::to_string(domain.tick.value()));
    previous = net.sent;
    stats.network(domain, net, image());
    if (lanes)
      lanes->network(cycle, domain);
    for (unsigned n = 0; n < nodes; ++n) {
      auto s = sample(out.*statuses[n]);
      auto pe = sample(out.*wse::statuses[n]).pe0;
      bool accept = s.ready.value() && pe.accepted.value() &&
                    program.posted(n, pe.pc.value(), number());
      if (accept)
        accepted |= bit(n);
      if (!tick && (r.members & bit(n)))
        check(s.epoch.value() == epoch && !s.rx_posted.value(),
              "premature epoch");
      bool inject = net.injected.value() & bit(n);
      bool sink = r.operation && !r.tasks[n].rows;
      if (lanes)
        lanes->calendar_node(cycle, n, s, accept, inject,
                             net.delivered.value() & bit(n), sink);
      stats.node(s, monitors[n], r.tasks[n], inject, sink);
      monitors[n].observe(s, r.tasks[n], inject, event.landing[n], sink);
      if (s.done.value()) {
        check(s.rx_posted.value() && s.epoch.value() == tag &&
                  s.rx_bytes.value() == r.expected[n],
              "premature completion");
        done |= bit(n);
      }
    }
    if (domain.retire.value()) {
      check(!expect_fault && tick && done == r.members && net.empty.value(),
            "premature retirement");
      if (lanes)
        lanes->retire(cycle, image());
      epoch = tag;
      stats.report(r.opcode, epoch, cycle + 1 - start);
      ++index;
      reference.reset();
      return;
    }
  }
  bool frozen_ok() const { return frozen == 7; }
};
} // namespace wse::cal
