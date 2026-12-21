# ruff: noqa: N802
"""The ideal Sync SRAM sees only PE loads/stores and completed DMA notifications."""

from core import CoreStatus
from dma import Completion, CoreRequests
from pe import WordWrite

import pycircuit as ac


def signal(port: WordWrite) -> ac.bits[50]:
    return ac.concat(port.valid, port.offset[2:19], port.value)


def notify(port: Completion) -> ac.bits[50]:
    return ac.concat(port.notify, port.offset[2:19], port.value)


@ac.module
def SyncPort(head: CoreRequests, status: CoreStatus) -> tuple[ac.bits[68], ac.bits[601]]:
    active = (
        status.pe0.store.valid
        | status.pe1.store.valid
        | status.pe2.store.valid
        | status.pe3.store.valid
        | status.dma.c0.notify
        | status.dma.c1.notify
        | status.dma.c2.notify
        | status.dma.c3.notify
        | status.dma.c4.notify
        | status.dma.c5.notify
        | status.dma.c6.notify
        | status.dma.c7.notify
    )
    # Active bit, four 17-bit read indices, twelve (enable, index, data) lanes.
    addresses = ac.concat(
        head.pe3.ctrl.offset[2:19],
        head.pe2.ctrl.offset[2:19],
        head.pe1.ctrl.offset[2:19],
        head.pe0.ctrl.offset[2:19],
    )
    return addresses, ac.concat(
        active,
        notify(status.dma.c7),
        notify(status.dma.c6),
        notify(status.dma.c5),
        notify(status.dma.c4),
        notify(status.dma.c3),
        notify(status.dma.c2),
        notify(status.dma.c1),
        notify(status.dma.c0),
        signal(status.pe3.store),
        signal(status.pe2.store),
        signal(status.pe1.store),
        signal(status.pe0.store),
    )
