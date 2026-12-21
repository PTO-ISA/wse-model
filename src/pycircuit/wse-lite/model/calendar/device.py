# ruff: noqa: F823, F841, N802
"""Device-side Calendar launch and drained CalReg maintenance."""

from types import TaskRequest

from align import CalendarCommand, DomainStatus, Schedule, Window
from config import NODES
from pe import SyncCommand

import pycircuit as ac


@ac.struct
class Maintenance:
    first_round: ac.u32
    command: CalendarCommand


@ac.struct
class Post:
    members: ac.bits[NODES]
    request: TaskRequest


@ac.module
def EndpointImage(
    write: ac.u1,
    address: ac.u12,
    data: Post,
    pc: ac.u32,
    ctrl: SyncCommand,
    sequence: ac.u32,
) -> tuple[TaskRequest, ac.u3, ac.bits[NODES]]:
    # POST operands live beside the immutable PE 0 instruction at the same PC.
    posts: ac.table[4096, Post] = 0
    current = posts[pc[:12]]
    eligible = ctrl.kind == 5 and ctrl.offset == sequence + 1

    @ac.rule
    def install() -> None:
        if write and data.request.valid:
            posts[address] = data

    return (
        current.request,
        current.request.opcode if eligible else 0,
        current.members if eligible else 0,
    )


@ac.module
def DeviceCalendar(
    running: ac.u1,
    write: ac.u1,
    address: ac.u12,
    data: Maintenance,
    domain: DomainStatus,
    opcode: ac.u3,
    members: ac.bits[NODES],
) -> CalendarCommand:
    # Entries encode only the supplied CalReg loads. No launch or wait program.
    loads: ac.table[4096, Maintenance] = 0
    cursor: ac.u12 = 0
    entry = loads[cursor]
    idle = running and domain.opcode == 0 and domain.phase == 0
    install = idle and entry.first_round == domain.sequence + 1
    # Any member can reach POST first. The image verifier checks agreement.
    launch = CalendarCommand(
        kind=3 if idle and opcode != 0 else 0,
        opcode=opcode,
        node=0,
        index=0,
        window=Window(start=0, duration=0, source=0, ports=0),
        schedule=Schedule(members=members if opcode == 7 else 0, arm=0, deadline=0),
    )

    @ac.rule
    def step() -> None:
        if write and data.first_round != 0:
            loads[address] = data
        if install:
            cursor = cursor + 1

    return entry.command if install else launch
