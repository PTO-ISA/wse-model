#pragma once

#include "calreg.hpp"

namespace wse::cal {
using gfsim::Bits;
using Command = align::CalendarCommand;

// Serialize the supplied immutable images for the boot port. No launch records.
class Program {
  void append(const Load &load) {
    if (load.first_round > 1) {
      Command clear{};
      clear.kind = Bits<3>{4};
      entries.push_back({Bits<32>{load.first_round}, clear});
    }
    for (const auto &[opcode, table] : load.images)
      install(opcode, table, load.first_round);
  }

  void install(unsigned opcode, const Image &table, unsigned first_round) {
    Command cmd{};
    cmd.opcode = Bits<3>{opcode};
    cmd.kind = Bits<3>{1};
    for (unsigned n = 0; n < nodes; ++n) {
      unsigned slot = 0;
      cmd.node = Bits<6>{n};
      for (auto [time, window] : table.windows[n]) {
        cmd.index = Bits<6>{slot++};
        cmd.window = {Bits<32>{time}, Bits<32>{window.duration},
                      Bits<6>{window.source}, Bits<5>{window.ports}};
        entries.push_back({Bits<32>{first_round}, cmd});
      }
      // Terminate shorter tables on reload, including newly idle routers.
      if (first_round > 1 && slot < 64) {
        cmd.index = Bits<6>{slot};
        cmd.window = {};
        entries.push_back({Bits<32>{first_round}, cmd});
      }
    }
    cmd.kind = Bits<3>{2};
    cmd.schedule = {Bits<nodes>{table.members}, Bits<32>{table.arm},
                    Bits<32>{table.deadline}};
    entries.push_back({Bits<32>{first_round}, cmd});
  }

public:
  std::vector<Round> rounds;
  std::vector<Load> loads;
  std::vector<device::Maintenance> entries;

  Program(std::vector<Round> image, std::istream &input, bool inject_fault)
      : rounds(std::move(image)), loads(read_calreg(input)) {
    validate_inputs(rounds, loads);
    for (const auto &load : loads)
      append(load);
    check(entries.size() < 4096, "CalReg image exceeds preload space");
    if (inject_fault) {
      check(!rounds.empty() && rounds.front().expected[1],
            "expected Core 1 receiver");
      ++rounds.front().tasks[1].base;
    }
  }

  device::Post post(unsigned n, const pe::SyncCommand &ctrl) const {
    if (ctrl.kind.value() != 5)
      return {};
    const auto &r = rounds.at(ctrl.offset.value() - 1);
    const auto &t = r.tasks[n];
    types::TaskRequest req = {Bits<1>{1},
                              Bits<3>{r.opcode},
                              Bits<3>{r.operation},
                              Bits<3>{r.dtype},
                              Bits<2 * nodes>{static_cast<Mask>(t.route),
                                              static_cast<Mask>(t.route >> 64)},
                              Bits<32>{t.src},
                              Bits<32>{t.dst},
                              Bits<32>{t.rows},
                              Bits<32>{t.bytes},
                              Bits<32>{t.src_stride},
                              Bits<32>{t.dst_stride},
                              Bits<32>{t.base},
                              Bits<32>{t.capacity},
                              Bits<32>{t.local},
                              Bits<32>{r.expected[n]},
                              Bits<32>{r.total[n]},
                              Bits<1>{bool(r.fences & bit(n))}};
    return {Bits<nodes>{r.members}, req};
  }
};
} // namespace wse::cal
