# ruff: noqa: F823, F841, N802
"""Preload-only program port. Each PE addresses its own immutable command image."""

from dma import Command, CoreRequests
from pe import SyncCommand

import pycircuit as ac


@ac.struct
class Boot:
    write: ac.u1
    address: ac.u12
    start: ac.u1
    traffic: ac.u1


@ac.struct
class Words:
    pe0: ac.u32
    pe1: ac.u32
    pe2: ac.u32
    pe3: ac.u32


@ac.module
def Startup(boot: Boot) -> tuple[ac.u1, ac.u1, ac.u1]:
    running: ac.u1 = 0
    traffic: ac.u1 = 0

    @ac.rule
    def launch() -> None:
        if not running and boot.start:
            running = 1
            traffic = boot.traffic

    return running, traffic, boot.write & ~running


@ac.module
def Fetch(running: ac.u1, write: ac.u1, address: ac.u12, data: Command, pc: ac.u32) -> Command:
    # A zero command after the last instruction retains barrier membership.
    code: ac.table[4096, Command] = 0
    empty: ac.table[1, Command] = 0

    @ac.rule
    def load() -> None:
        if write and (
            data.kind != 0
            or data.ctrl.kind != 0
            or data.pto.opcode != 0
            or data.ctrl.membership != 0
        ):
            code[address] = data

    return code[pc[:12]] if running else empty[0]


@ac.module
def Program(
    running: ac.u1,
    traffic: ac.u1,
    write: ac.u1,
    address: ac.u12,
    data: CoreRequests,
    pc0: ac.u32,
    pc1: ac.u32,
    pc2: ac.u32,
    pc3: ac.u32,
) -> CoreRequests:
    p0 = Fetch(running, write, address, data.pe0, pc0)
    p1 = Fetch(running, write, address, data.pe1, pc1)
    p2 = Fetch(running, write, address, data.pe2, pc2)
    p3 = Fetch(running, write, address, data.pe3, pc3)
    return CoreRequests(auto_release=traffic, pe0=p0, pe1=p1, pe2=p2, pe3=p3)


def with_word(cmd: Command, word: ac.u32) -> Command:
    c = cmd.ctrl
    ctrl = SyncCommand(
        kind=c.kind,
        group=c.group,
        membership=c.membership,
        offset=c.offset,
        value=c.value,
        word=word,
    )
    return Command(
        kind=cmd.kind,
        fixed=cmd.fixed,
        slot=cmd.slot,
        desc=cmd.desc,
        pto=cmd.pto,
        ctrl=ctrl,
    )


@ac.module
def Decode(raw: CoreRequests, words: Words) -> CoreRequests:
    return CoreRequests(
        auto_release=raw.auto_release,
        pe0=with_word(raw.pe0, words.pe0),
        pe1=with_word(raw.pe1, words.pe1),
        pe2=with_word(raw.pe2, words.pe2),
        pe3=with_word(raw.pe3, words.pe3),
    )
