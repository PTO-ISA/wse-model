#pragma once

#include "workload.hpp"
#ifndef WSE_CORE_ONLY
#include "calendar/workload.hpp"
#endif
#include <map>
#include <set>
#include <sstream>
#include <vector>

namespace wse {

// Immutable decoded image for preload and read-only reference checks.
class Replay {
public:
  static constexpr unsigned count = nodes * pes;
  struct Op {
    std::string name, record;
    bool external = false;
    dma::Command cmd{};
    unsigned offset{}, value{}, group{};
  };

private:
  struct PE {
    std::vector<Op> code;
    unsigned membership = 0;
    const Op *at(unsigned address) const {
      check(address <= code.size(), "PE fetched beyond program");
      return address == code.size() ? nullptr : &code[address];
    }
  };
  std::array<PE, count> streams;
  unsigned first_core;
  bool traffic = false;
  bool inject = false;
  size_t instruction_count = 0;

  static dma::Command decode(std::istream &row, const std::string &name) {
    using gfsim::Bits;
    dma::Command cmd{};
    Mask id = 0;
    if (name == "DMA_GET" || name == "DMA_PUT") {
      int slot = -1, notify = -1;
      unsigned peer{}, rows{}, bytes{}, src{}, ss{}, dst{}, ds{}, value{};
      row >> id >> slot >> peer >> rows >> bytes >> src >> ss >> dst >> ds >>
          notify >> value;
      check(slot >= -1 && slot < int(tags) && peer < nodes && rows && bytes,
            "bad DMA descriptor");
      check(notify >= -1, "invalid DMA notification");
      if (notify >= 0)
        check_sync_offset(notify);
      cmd.kind = Bits<3>{name == "DMA_GET" ? Get : Put};
      cmd.fixed = Bits<1>{slot >= 0};
      cmd.slot = Bits<1>{unsigned(slot >= 0 ? slot % 2 : 0)};
      cmd.desc = {
          Bits<64>{id},         Bits<6>{peer},
          Bits<32>{rows},       Bits<32>{bytes},
          Bits<32>{src},        Bits<32>{dst},
          Bits<32>{ss},         Bits<32>{ds},
          Bits<1>{notify >= 0}, Bits<32>{unsigned(notify >= 0 ? notify : 0)},
          Bits<32>{value}};
    } else if (name == "WAIT_EVENT" || name == "RELEASE_EVENT") {
      row >> id;
      cmd.kind = Bits<3>{name == "WAIT_EVENT" ? WaitEvent : ReleaseEvent};
      cmd.desc.event_id = Bits<64>{id};
    } else if (name == "WAIT_ALL") {
      cmd.kind = Bits<3>{WaitAll};
    } else {
      throw std::runtime_error("unknown PE instruction " + name);
    }
    return cmd;
  }

public:
  Replay(std::istream &input, unsigned selected) : first_core(selected) {
    using gfsim::Bits;
    check(selected < nodes && selected + images.size() <= nodes,
          "invalid Core");
    std::array<std::set<unsigned>, 8> members;
    std::string line;
    std::getline(input, line);
    inject = line == "fault-test";
    check(inject || line == "traffic" || line == "program",
          "expected decoded PE workload");
    traffic = line == "traffic";
    std::set<std::pair<unsigned, Mask>> ids;
    while (std::getline(input, line)) {
      std::istringstream row(line);
      std::string first;
      row >> first;
      if (first == "CALREG")
        break;
      if (first == "GROUP") {
        unsigned id, member;
        check(bool(row >> id) && members.at(id).empty(), "invalid group");
        while (row >> member) {
          check(member < count && members[id].insert(member).second,
                "invalid PE member");
          streams[member].membership |= bit(id);
        }
        check(!members[id].empty(), "empty group");
        continue;
      }
      unsigned lane = std::stoul(first);
      check(lane / pes >= first_core && lane / pes < first_core + images.size(),
            "invalid PE");
      auto &op = streams[lane].code.emplace_back();
      check(streams[lane].code.size() < 4096,
            "PE program exceeds 4095 instructions plus halt");
      row >> op.name;
      if (op.name == "EXTERNAL_FLAG") {
        op.external = true;
        op.name = "WAIT_FLAG";
      }
      if (op.name == "PTO") {
        unsigned shared{};
        row >> op.name >> shared;
        auto it = std::find(opcodes.begin() + 1, opcodes.end(), op.name);
        check(it != opcodes.end() && shared <= 3,
              "unsupported PTO op " + op.name);
        auto ticket = streams[lane].code.size();
        op.cmd.pto = {gfsim::Bits<5>{unsigned(it - opcodes.begin())},
                      gfsim::Bits<32>{ticket}, gfsim::Bits<2>{shared}};
        std::getline(row >> std::ws, op.record);
      } else if (op.name == "WAIT_FLAG" || op.name == "SIGNAL") {
        row >> op.offset >> op.value;
        check_sync_offset(op.offset);
        op.cmd.ctrl.kind = Bits<3>{op.external           ? 4u
                                   : op.name == "SIGNAL" ? 1u
                                                         : 2u};
        op.cmd.ctrl.offset = Bits<32>{op.offset};
        op.cmd.ctrl.value = Bits<32>{op.value};
#ifndef WSE_CORE_ONLY
      } else if (op.name.starts_with("CALENDAR_")) {
        check(lane % pes == 0, "only PE 0 owns the Calendar endpoint");
        row >> op.offset;
        check(op.offset, "invalid calendar round");
        unsigned kind = 7;
        if (op.name == "CALENDAR_POST_RECEIVE") {
          kind = 5;
          std::getline(row >> std::ws, op.record);
        } else if (op.name == "CALENDAR_ALIGN")
          kind = 6;
        else if (op.name == "CALENDAR_DRAIN_SEND")
          op.value = 1;
        else if (op.name == "CALENDAR_WAIT_ROUND")
          op.value = 2;
        else
          check(op.name == "CALENDAR_WAIT_RECEIVE",
                "unknown Calendar operation");
        op.cmd.ctrl.kind = Bits<3>{kind};
        op.cmd.ctrl.offset = Bits<32>{op.offset};
        op.cmd.ctrl.value = Bits<32>{op.value};
#endif
      } else if (op.name == "BARRIER") {
        row >> op.group;
        op.cmd.ctrl.kind = Bits<3>{3};
        op.cmd.ctrl.group = Bits<3>{op.group};
        check(members.at(op.group).contains(lane), "PE is not a group member");
      } else {
        op.cmd = decode(row, op.name);
        if (op.cmd.kind.value() == Get || op.cmd.kind.value() == Put)
          check(ids.emplace(lane / pes, op.cmd.desc.event_id.value()).second,
                "duplicate request ID on the same Core");
      }
      check(bool(row), "incomplete PE instruction");
      ++instruction_count;
    }
    check(instruction_count, "no PE instructions");
  }

#ifndef WSE_CORE_ONLY
  std::vector<cal::Round> calendar_rounds() const {
    // Programs are grouped by PE, not by time. Assemble the round images
    // without imposing an order on independent PE streams.
    std::map<unsigned, cal::Round> images;
    for (unsigned n = 0; n < nodes; ++n)
      for (const auto &op : streams[n * pes].code)
        if (op.cmd.ctrl.kind.value() == 5) {
          std::istringstream row(op.record);
          images[op.offset].post(n, row);
        }
    std::vector<cal::Round> rounds;
    for (auto &[id, image] : images) {
      check(id == rounds.size() + 1,
            "Calendar rounds must start at one without gaps");
      rounds.push_back(std::move(image));
    }
    for (unsigned n = 0; n < nodes; ++n) {
      std::vector<unsigned> expected;
      for (unsigned i = 0; i < rounds.size(); ++i) {
        if (rounds[i].members & bit(n))
          expected.push_back(i + 1);
      }
      size_t next = 0;
      bool posted = false;
      unsigned fence = 0;
      for (const auto &op : streams[n * pes].code) {
        auto kind = op.cmd.ctrl.kind.value();
        if (kind < 5)
          continue;
        if (kind == 7) {
          check(std::find(expected.begin(), expected.begin() + next,
                          op.offset) != expected.begin() + next,
                "Calendar wait before alignment");
          if (op.offset == fence && op.value == 2)
            fence = 0;
        } else {
          check(!fence && next < expected.size() &&
                    op.offset == expected[next] && kind == (posted ? 6u : 5u),
                "expected Calendar post and align in member order");
          if (posted) {
            if (rounds[op.offset - 1].fences & bit(n))
              fence = op.offset;
            ++next;
          }
          posted = !posted;
        }
      }
      check(!fence, "fenced Calendar member must WAIT_ROUND");
      check(next == expected.size(),
            "missing Calendar member on Core " + std::to_string(n));
    }
    return rounds;
  }
#endif

  size_t size() const { return instruction_count; }
  const Op *at(unsigned lane, unsigned pc) const {
    return streams.at(lane).at(pc);
  }

  bool posted(unsigned n, unsigned pc, unsigned round) const {
    auto *op = streams[n * pes].at(pc);
    return op && op->cmd.ctrl.kind.value() == 5 && op->offset == round;
  }

  bool inject_fault() const { return inject; }
  bool auto_release() const { return traffic; }

  size_t depth() const {
    size_t rows = 1;
    for (const auto &stream : streams)
      rows = std::max(rows, stream.code.size() + 1);
    return rows;
  }

  // Zip PE streams by static address during preload. No fetch feedback.
  dma::CoreRequests image(unsigned n, size_t address) const {
    auto word = [&](unsigned pe) {
      const auto &stream = streams[n * pes + pe];
      auto cmd = address < stream.code.size() ? stream.code[address].cmd
                                              : dma::Command{};
      cmd.ctrl.membership = gfsim::Bits<8>{stream.membership};
      return cmd;
    };
    return {{}, word(0), word(1), word(2), word(3)};
  }
};
} // namespace wse
