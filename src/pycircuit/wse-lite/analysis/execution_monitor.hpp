#pragma once
#include "../loader/replay.hpp"
#include "checker.hpp"
#include "swimlanes.hpp"
#include <bit>
#include <iostream>

namespace wse {
class ExecutionMonitor {
  using Op = Replay::Op;
  struct Progress {
    Mask since = 1;
    const Op *issued = nullptr;
  };
  const Replay &image;
  std::array<Progress, Replay::count> progress_by_pe{};
  std::array<std::array<DescriptorMonitor, tags>, nodes> monitors{};
  size_t remaining;
  Mask cube = 0, vec = 0, lsu = 0, pto_issued = 0;
  Mask submitted = 0, completed = 0, notifications = 0, wait_cycles = 0,
       peak = 0;

public:
  explicit ExecutionMonitor(const Replay &source)
      : image(source), remaining(source.size()) {}

  // Compare each hardware completion against the previous accepted instruction,
  // including bubbles, back-to-back issues and the last one after PC
  // exhaustion.
  void observe(unsigned n, const core::CoreStatus &s, Mask cycle,
               Swimlanes *trace) {
    for (unsigned i = 0; i < pes; ++i) {
      auto &stream = progress_by_pe[n * pes + i];
      const auto &e = s.*engines[i];
      const Op *op = stream.issued;
      auto retire = [&](const pe::Token &done, const char *unit,
                        Mask &counter) {
        if (!done.opcode.value())
          return;
        check(op && done.ticket == op->cmd.pto.ticket &&
                  done.opcode == op->cmd.pto.opcode &&
                  done.shared == op->cmd.pto.shared && stream.since == cycle,
              "unexpected PTO completion");
        if (trace)
          trace->pto(n, i, op->name, unit, done, cycle, op->record);
        ++counter;
        op = nullptr;
      };
      retire(e.cube, "Cube", cube);
      retire(e.vec, "Vec", vec);
      retire(e.lsu, "LSU", lsu);
      check(!op, "missing PTO completion");
      stream.issued = nullptr;
    }
    const auto &hw = s.dma;
    auto &watch = monitors[n];
    if (s.pgas.launched.value())
      watch[hw.selected.slot.value()].observe(hw.selected);
    peak = std::max(peak, Mask(std::popcount(s.pgas.outstanding.value())));
    for (unsigned tag = 0; tag < tags; ++tag) {
      const auto &event = hw.*completions[tag];
      check(!event.notify.value() || event.finished.value(),
            "early DMA notification");
      if (!event.finished.value())
        continue;
      check(!(s.pgas.outstanding.value() & bit(tag)),
            "DMA row still in flight");
      auto &monitor = watch[tag];
      monitor.finish(event);
      if (trace) {
        auto &d = monitor.command.desc;
        trace->dma(n, tag,
                   monitor.command.kind.value() == Put ? "DMA_PUT" : "DMA_GET",
                   event.event_id.value(), monitor.start, cycle,
                   d.rows.value() * d.length.value(),
                   event.notify.value() ? int(event.offset.value()) : -1,
                   event.value.value());
      }
      if (event.notify.value()) {
        ++notifications;
      }
      ++completed;
    }
    for (unsigned pe = 0; pe < pes; ++pe) {
      auto &stream = progress_by_pe[n * pes + pe];
      const auto &execution = s.*engines[pe];
      auto *op = image.at(n * pes + pe, execution.pc.value());
      check(bool(execution.halted.value()) == !op, "unexpected PE halt");
      if (!op)
        continue;
      if (hw.fault.value() & bit(pe))
        throw std::runtime_error("Core " + std::to_string(n) + " PE " +
                                 std::to_string(pe) + " rejected " + op->name +
                                 " request " +
                                 std::to_string(op->cmd.desc.event_id.value()));
      if (!execution.accepted.value()) {
        if (op->name.starts_with("WAIT") || op->name == "BARRIER")
          ++wait_cycles;
        continue;
      }
      if (op->cmd.kind.value() == Get || op->cmd.kind.value() == Put) {
        auto bits = (hw.allocated.value() >> (pe * 2)) & 3;
        check(bits == 1 || bits == 2, "invalid slot grant");
        watch[2 * pe + (bits == 2)].submitted(op->cmd, cycle);
        ++submitted;
      }
      if (op->cmd.pto.opcode.value()) {
        stream.issued = op;
        ++pto_issued;
      }
      if (trace && !stream.issued)
        trace->pe(n, pe, op->external ? "External WAIT_FLAG" : op->name,
                  op->cmd.desc.event_id.value(), stream.since, cycle,
                  op->offset, op->value, op->group);
      --remaining;
      stream.since = cycle + 1;
    }
  }

  void report() const {
    check(submitted == completed && !remaining, "unfinished PE program");
    check(pto_issued == cube + vec + lsu, "missing PTO instruction");
    if (pto_issued)
      std::cout << "pto,completed," << pto_issued << ",cube," << cube << ",vec,"
                << vec << ",lsu," << lsu << '\n';
    std::cout << "pypto,mode," << (image.auto_release() ? "traffic" : "program")
              << ",dma_completed," << completed << ",notifications,"
              << notifications << ",peak_core_inflight," << peak
              << ",wait_pe_cycles," << wait_cycles << '\n';
  }
};
} // namespace wse
