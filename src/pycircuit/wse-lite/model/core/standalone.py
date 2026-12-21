# ruff: noqa: F821, F823, F841, N802
"""Standalone Core. Only the test peer supplies external traffic."""

from config import PAYLOAD_BYTES
from core import CoreStatus, MissingGroups, Processor
from dma import CoreRequests
from pgas import Forward, Injection, Network, Packet
from program import Boot, Decode, Program, Startup
from syncport import SyncPort
from syncsram import SyncSram

import pycircuit as ac


@ac.module
def Response(request: Packet, valid: ac.u1) -> Packet:
    offset: ac.u32 = 0
    remaining = request.length - offset
    put = request.kind == 1
    last = put or remaining <= PAYLOAD_BYTES
    reply = Packet(
        kind=3 if put else 2,
        source=request.dest,
        dest=request.source,
        addr=offset,
        length=0 if put else (PAYLOAD_BYTES if remaining > PAYLOAD_BYTES else remaining),
        last=1 if last else 0,
        slot=request.slot,
    )

    @ac.rule
    def serve() -> None:
        if valid:
            offset = 0 if last else offset + PAYLOAD_BYTES

    return reply


@ac.module
def TestPeer(tx: Injection) -> Network:
    # The isolated core has eight outstanding tags. Queue one response
    # stream per GET or final PUT beat, in request order.
    pending = ac.queue[Packet](
        depth=8,
        latency=1,
        ready_policy="local_occupancy",
        in_valid=tx.req_valid and tx.request.last,
        in_data=tx.request,
        out_ready=reply.last,
    )
    reply = Response(pending.data, pending.valid)
    return Network(
        sent=Forward(port=5 if pending.valid else 0, packet=reply),
        req_take=1,
        rsp_take=0,
        queued=0,
        stalled=0,
        requests=0,
        responses=0,
    )


@ac.module
def Core(boot: Boot, image0: CoreRequests, own: ac.u6) -> tuple[Injection, CoreStatus, ac.u1]:
    running, traffic, write = Startup(boot)
    raw = Program(
        running,
        traffic,
        write,
        boot.address,
        image0,
        status.pe0.pc,
        status.pe1.pc,
        status.pe2.pc,
        status.pe3.pc,
    )
    addresses, writes = SyncPort(raw, status)
    words = SyncSram(addresses, writes)
    task = Decode(raw, words)
    net = TestPeer(tx)
    tx, status = Processor(task, own, net, ~MissingGroups(task), 0)
    return tx, status, running & status.done
