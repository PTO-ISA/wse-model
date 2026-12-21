#pragma once
#include "execution_monitor.hpp"
#ifndef WSE_CORE_ONLY
#include "calendar/observer.hpp"
#endif
#include <optional>

namespace wse {

// Has access to sampled outputs and the reference image only.
struct Observer {
  const Replay &program;
  unsigned first;
  Swimlanes *trace;
  ExecutionMonitor execution{program};
#ifndef WSE_CORE_ONLY
  std::optional<cal::Observer> calendar;
  PgasMonitor transfers;
#endif
  Mask issued = 0, stalls = 0, hops = 0, gets = 0, puts = 0, reads = 0,
       writes = 0;

  bool sample(const Outputs &out, Mask cycle, bool finished) {
#ifndef WSE_CORE_ONLY
    auto round = calendar->number();
    calendar->observe(out, cycle, trace, program);
    if (calendar->frozen_ok()) {
      std::cout << "PASS receive range fault and freeze\n";
      return true;
    }
    check(!finished || calendar->finished(), "unfinished Calendar rounds");
    auto sent = out.result_41.value().sent;
    unsigned edge = 0;
#endif
    for (unsigned i = 0; i < statuses.size(); ++i) {
      unsigned n = first + i;
      const auto &s = (out.*statuses[i]).value();
      const auto &pg = s.pgas;
      execution.observe(n, s, cycle, trace);
      check(!finished || s.done.value(), "early device completion");
#ifndef WSE_CORE_ONLY
      transfers.observe(n, pg);
#endif
      if (trace)
        trace->node(cycle, n, s);
      if (pg.sent.port.value()) {
        check(pg.sent.port.value() == 5 && pg.sent.packet.dest.value() == n,
              "invalid ejection");
      }
#ifndef WSE_CORE_ONLY
      unsigned req = pg.requests.value(), rsp = pg.responses.value();
      check(!(req & rsp), "two PGAS packets on one link");
      // Match the hardware bit vector's sorted (source,destination) order.
      for (unsigned dir : {1u, 4u, 2u, 3u}) {
        if ((dir == 1 && n < cols) || (dir == 4 && n % cols == 0) ||
            (dir == 2 && n % cols == cols - 1) ||
            (dir == 3 && n >= nodes - cols))
          continue;
        bool reserved = sent.word(edge / 64) & bit(edge % 64);
        ++edge;
        unsigned port = bit(dir - 1);
        if (!reserved && !((req | rsp) & port))
          continue;
        check(!reserved || !((req | rsp) & port),
              "PGAS collided with Calendar");
        unsigned neighbor = dir == 1   ? n - cols
                            : dir == 4 ? n - 1
                            : dir == 2 ? n + 1
                                       : n + cols;
        if (trace)
          trace->hop(cycle, n, dir, neighbor,
                     reserved       ? "Forward"
                     : (rsp & port) ? "PGAS response"
                                    : "PGAS request",
                     reserved ? round : 0);
        if (!reserved) {
          transfers.hop(n, dir, bool(rsp & port));
          ++hops;
        }
      }
#endif
      stalls += pg.stalled.value();
      auto bytes = [](const types::Access &a) {
        return a.valid.value() ? a.size.value() : 0;
      };
      reads += bytes(pg.get_read) + bytes(pg.put_read);
      writes += bytes(pg.get_done) + bytes(pg.put_done);
      if (!pg.launched.value())
        continue;
      const auto &row = s.dma.selected;
      const bool put = row.kind.value() == Put;
#ifndef WSE_CORE_ONLY
      transfers.issue(n, put, row.peer.value(), row.local_addr.value(),
                      row.remote_addr.value(), row.length.value(),
                      row.slot.value());
#endif
      (put ? puts : gets) += row.length.value();
      ++issued;
    }
    return false;
  }

  void report() const {
#ifdef WSE_CORE_ONLY
    check(reads == puts && writes == gets, "incomplete local DMA");
    std::cout << "core,id," << first << ",remote_responses,synthetic\n";
#else
    transfers.verify_paths();
    check(reads == gets + puts && writes == reads, "incomplete PGAS transfer");
#endif
    execution.report();
    std::cout << "mesh,issued_dma_rows," << issued << ",get_bytes," << gets
              << ",put_bytes," << puts << ",pgas_hops," << hops
              << ",pgas_stall_node_cycles," << stalls << '\n';
  }
};
} // namespace wse
