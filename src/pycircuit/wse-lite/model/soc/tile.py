# ruff: noqa: F821, N802
"""One mesh station with immutable PE programs and a local Calendar endpoint."""

from calendar import CalReg
from types import Ingress

from align import CalendarCommand, DomainStatus, Window
from config import NODES
from core import CoreStatus, MissingGroups
from device import EndpointImage, Post
from dma import CoreRequests
from node import Node, NodeStatus
from pgas import Forward
from program import Decode, Program, Words
from router import Station
from syncport import SyncPort

import pycircuit as ac


@ac.module
def Tile(
    running: ac.u1,
    traffic: ac.u1,
    preload: ac.u1,
    address: ac.u12,
    image: CoreRequests,
    post: Post,
    words: Words,
    command: CalendarCommand,
    write: ac.u1,
    domain: DomainStatus,
    own_bit: ac.bits[NODES],
    injected: ac.u1,
    delivery: Ingress,
    landed: ac.u1,
    faults: ac.bits[NODES],
    reserved: ac.u4,
    own: ac.u6,
    north: Forward,
    east: Forward,
    south: Forward,
    west: Forward,
    n_space: ac.u8,
    e_space: ac.u8,
    s_space: ac.u8,
    w_space: ac.u8,
    released: ac.u8,
) -> tuple[
    Forward,
    Forward,
    Forward,
    Forward,
    ac.u8,
    CoreStatus,
    ac.u8,
    ac.bits[68],
    ac.bits[601],
    ac.u3,
    ac.bits[NODES],
    Ingress,
    NodeStatus,
    ac.u1,
    ac.u1,
    Window,
    ac.u1,
]:
    raw = Program(
        running,
        traffic,
        preload,
        address,
        image,
        processor.pe0.pc,
        processor.pe1.pc,
        processor.pe2.pc,
        processor.pe3.pc,
    )
    reads, writes = SyncPort(raw, processor)
    task = Decode(raw, words)
    collective, opcode, members = EndpointImage(
        preload,
        address,
        post,
        processor.pe0.pc,
        task.pe0.ctrl,
        domain.sequence,
    )
    tx, status, reported, faulted, accepted = Node(
        collective,
        task.pe0.ctrl,
        domain,
        own,
        own_bit,
        injected,
        delivery,
        landed,
        faults,
        0xAAAAAAAAAAAAAAAAAAAA,
    )
    window, active = CalReg(command, write, own, domain)
    n, e, s, w, credit, processor = Station(
        task,
        accepted,
        reserved,
        own,
        north,
        east,
        south,
        west,
        n_space,
        e_space,
        s_space,
        w_space,
        released,
    )
    return (
        n,
        e,
        s,
        w,
        credit,
        processor,
        MissingGroups(task),
        reads,
        writes,
        opcode,
        members,
        tx,
        status,
        reported,
        faulted,
        window,
        active,
    )
