"""Independent correctness guards restored for the shipped solver (phase 1)."""

from collections import Counter
import json
import os
from pathlib import Path
import subprocess

import pytest

from physical_oracle import PhysicalOracle, RANKS

ROOT = Path(__file__).resolve().parents[1]


@pytest.fixture(scope="session")
def numerical_engine(tmp_path_factory):
    override = os.environ.get("RAZZ_CORRECTNESS_ENGINE")
    if override:
        return Path(override)
    target = tmp_path_factory.mktemp("correctness-engine") / "check-engine"
    compiler = os.environ.get(
        "CXX", "/usr/bin/clang++" if os.uname().sysname == "Darwin" else "c++"
    )
    subprocess.run(
        [
            compiler,
            "-std=c++17",
            "-O2",
            "-pthread",
            "-I",
            str(ROOT / "engine"),
            str(ROOT / "tests/correctness_harness.cpp"),
            "-o",
            str(target),
        ],
        check=True,
        capture_output=True,
        timeout=180,
    )
    return target


def run(numerical_engine, tmp_path, spot, **kwargs):
    path = tmp_path / "request.json"
    path.write_text(json.dumps(dict(spot=spot, **kwargs)))
    process = subprocess.run(
        [str(numerical_engine), str(path)], capture_output=True, text=True, timeout=90
    )
    assert process.returncode == 0, process.stderr
    return json.loads(process.stdout)


def small():
    boards = [list("258"), list("269")]
    alive = Counter("AA3347TK")
    known = Counter(boards[0] + boards[1])
    return dict(
        game="rank-hu-fifth-v1",
        boards=boards,
        dead=[r for r in RANKS for _ in range(4 - known[r] - alive[r])],
        ranges=[
            [dict(ranks=list(h), weight=w) for h, w in [("AA", 2), ("A3", 1)]],
            [dict(ranks=list(h), weight=w) for h, w in [("34", 3), ("7T", 1)]],
        ],
        paid=[16, 16],
        bet=8,
        bet_cap=1,
    )


@pytest.mark.parametrize("cap,iterations", [(1, 0), (1, 8), (2, 4)])
def test_physical_world_best_responses_match_rank_solver(
    numerical_engine, tmp_path, cap, iterations
):
    spot = small()
    spot["bet_cap"] = cap
    result = run(numerical_engine, tmp_path, spot, iterations=iterations)
    oracle = PhysicalOracle(spot, result["strategy"])
    value, br = oracle.quality()
    assert (
        len(oracle.worlds) > 24
    )  # Actual physical deals; not one rank runout per world.
    assert result["quality"]["value_seat0"] == pytest.approx(value, abs=1e-8)
    assert result["quality"]["best_response_values"] == pytest.approx(br, abs=1e-8)


def test_seventh_card_cannot_be_seen_early(numerical_engine, tmp_path):
    spot = small()
    result = run(numerical_engine, tmp_path, spot, iterations=8)
    oracle = PhysicalOracle(spot, result["strategy"])
    legal = [oracle.evaluate(p, response=True) for p in range(2)]
    clairvoyant = [
        oracle.evaluate(p, response=True, clairvoyant=True) for p in range(2)
    ]
    assert result["quality"]["best_response_values"] == pytest.approx(legal, abs=1e-8)
    assert all(c >= v - 1e-9 for c, v in zip(clairvoyant, legal))
    assert max(c - v for c, v in zip(clairvoyant, legal)) > 0.01


@pytest.mark.parametrize("paid,expected", [([16, 16], [0, 0]), ([12, 20], [4, -4])])
@pytest.mark.parametrize("profile", ["check_call", "raise_call"])
def test_wheel_four_bet_prices_cap_and_split_pot(
    numerical_engine, tmp_path, paid, expected, profile
):
    boards = [list("345"), list("345")]
    stock = Counter("AA226789")
    known = Counter(boards[0] + boards[1])
    spot = dict(
        game="rank-hu-fifth-v1",
        boards=boards,
        dead=[r for r in RANKS for _ in range(4 - known[r] - stock[r])],
        ranges=[[dict(ranks=list("A2"))], [dict(ranks=list("A2"))]],
        paid=paid,
        bet=8,
        bet_cap=4,
    )
    result = run(numerical_engine, tmp_path, spot, profile=profile)
    assert result["quality"]["value_seat0"] == pytest.approx(expected[0], abs=1e-10)
    assert result["quality"]["best_response_values"] == pytest.approx(
        expected, abs=1e-10
    )
    assert result["quality"]["exploitability_chips"] == pytest.approx(0, abs=1e-10)
    # Explicit prices: four 8-chip bets each street, no fifth raise allowed.
    for tree in result["trees"]:
        node = tree[0]
        while not node["terminal"]:
            action = (
                "raise"
                if "raise" in node["actions"]
                else "bet" if "bet" in node["actions"] else "call"
            )
            node = tree[node["children"][node["actions"].index(action)]]
        assert node["folded"] == -1
        assert node["paid"] == [p + 3 * 4 * 8 for p in paid]
        # Every terminal utility uses total contributions, including unequal paid.
        for leaf in tree:
            if not leaf["terminal"] or leaf["folded"] != -1:
                continue
            assert leaf["paid"][0] - paid[0] == leaf["paid"][1] - paid[1]
            assert max(leaf["paid"][p] - paid[p] for p in range(2)) <= 3 * 4 * 8
