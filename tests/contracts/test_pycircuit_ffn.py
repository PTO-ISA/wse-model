"""Check the standalone replay input against the semantic FFN fixture."""

import json
from collections import Counter
from pathlib import Path

import pytest

from wse_model.calendar.collective import Collective
from wse_model.fixtures import ffn_example

WORKLOAD = Path(__file__).resolve().parents[2] / "src/pycircuit/wse-lite/workloads/ffn_allgather"


@pytest.mark.contract
def test_ffn_routes_and_remote_bytes() -> None:
    example = ffn_example()
    streams = json.loads((WORKLOAD / "workload.json").read_text())["pes"]
    assert {pe["core_id"] for pe in streams} == example.members
    for key in (0, 1):
        shape = example.geometry(key)
        received: Counter[int] = Counter()
        for pe in streams:
            source = pe["core_id"]
            (post,) = (
                op
                for op in pe["instructions"]
                if op["op"] == "CALENDAR_POST_RECEIVE" and op["round"] == key + 1
            )
            assert post["opcode"] == Collective.ALL_GATHER
            assert (post["row_count"], post["row_bytes"]) == (shape.row_count, shape.row_bytes)
            # Lite lands its own copy in the fabric. The canonical fixture
            # performs Step4s locally, so only the source L bit may differ.
            route = int(post["routebits"], 0)
            reference = example.table.entry(key, source).route_bits.to_int()
            assert route == reference | (1 << (2 * source))
            for dest in example.members - {source}:
                if route & (1 << (2 * dest)):
                    received[dest] += post["row_count"] * post["row_bytes"]
        for dest in example.members:
            assert received[dest] == example.table.entry(key, dest).expected_rx_bytes
