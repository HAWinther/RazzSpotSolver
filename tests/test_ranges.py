"""Early-hand accounting against game.h and physical-card range enumeration."""

import copy
from collections import Counter
from itertools import combinations, product
import json
import os
from pathlib import Path
import subprocess

import pytest
from pydantic import ValidationError

from backend.ranges import EarlyState, HandInput, propagate
from test_product import client, wait_job

ROOT = Path(__file__).resolve().parents[1]
RANKS = "A23456789TJQK"


def hand():
    return dict(
        boards=[["Ks", "7c", "8d"], ["2d", "6c", "9h"]],
        stakes=dict(ante=1, bring_in=1, small_bet=4, big_bet=8, bet_cap=1),
        starting_ranges=[
            dict(
                rule="custom",
                holdings=[
                    dict(ranks=list("A3"), weight=1),
                    dict(ranks=list("A4"), weight=0.5),
                ],
            ),
            dict(
                rule="custom",
                holdings=[
                    dict(ranks=list("A5"), weight=1),
                    dict(ranks=list("34"), weight=0.2),
                ],
            ),
        ],
        actions=[
            dict(action=a) for a in ["bring_in", "complete", "call", "bet", "call"]
        ],
    )


@pytest.fixture(scope="module")
def early_engine(tmp_path_factory):
    target = tmp_path_factory.mktemp("early-accounting") / "early-tree"
    compiler = os.environ.get(
        "CXX", "/usr/bin/clang++" if os.uname().sysname == "Darwin" else "c++"
    )
    subprocess.run(
        [
            compiler,
            "-std=c++17",
            "-O2",
            "-I",
            str(ROOT / "engine"),
            str(ROOT / "tests/early_tree_harness.cpp"),
            "-o",
            str(target),
        ],
        check=True,
        capture_output=True,
        timeout=180,
    )
    return target


@pytest.mark.parametrize("cap", [1, 2, 3, 4])
@pytest.mark.parametrize(
    "boards",
    [
        [["Ks", "7c", "8d"], ["Kc", "6c", "9h"]],
        [["Kc", "7c", "8d"], ["Ks", "6c", "9h"]],
        [["5d", "5c", "2s"], ["Ad", "3h", "4s"]],
    ],
)
def test_every_third_fourth_line_matches_game_h(tmp_path, early_engine, cap, boards):
    body = hand()
    body["actions"] = []
    body["boards"] = boards
    body["stakes"] = dict(ante=3, bring_in=2, small_bet=5, big_bet=10, bet_cap=cap)
    model = HandInput.model_validate(body)
    request = tmp_path / "tree.json"
    request.write_text(
        json.dumps(
            dict(
                boards=boards,
                rules=dict(
                    **body["stakes"], doors=[b[0] for b in boards], hu_bet_cap=cap
                ),
            )
        )
    )
    result = subprocess.run(
        [str(early_engine), str(request)],
        capture_output=True,
        text=True,
        check=True,
        timeout=30,
    )
    reference = {row["history"]: row for row in json.loads(result.stdout)}
    observed = {}

    def walk(state):
        observed[state.history] = state.view()
        for action in state.legal():
            next = copy.deepcopy(state)
            next.apply(action)
            walk(next)

    walk(EarlyState(model))
    assert set(observed) == set(reference)
    for history, expected in reference.items():
        assert {key: observed[history][key] for key in expected} == expected


def test_propagation_matches_physical_combinations_and_joint_marginals():
    body = hand()
    body["dead"] = ["Ah", "3h", "4h"]
    # Fourth-street seat 1 call: four distinct ranks <=8 survive at 0.5;
    # everything else remains at 0.1. The future 8 is not visible to the filter.
    body["actions"][-1]["filter"] = dict(
        rule="four_card_low", ceiling=8, keep=0.5, otherwise=0.1
    )
    result = propagate(HandInput.model_validate(body))
    assert result["spot"]["paid"] == [9, 9]
    assert result["spot"]["bet"] == 8
    assert result["spot"]["ranges"][0][0]["weight"] == pytest.approx(1)
    # A3 K7 never has four low ranks on fourth, and A4 has the same filter.
    assert result["spot"]["ranges"][0][1]["weight"] == pytest.approx(0.5)
    known = {c for b in body["boards"] for c in b} | set(body.get("dead", []))
    deck = [r + s for r in RANKS for s in "cdhs" if r + s not in known]
    physical = []
    for seat in range(2):
        rows = []
        for cards in combinations(deck, 2):
            key = "".join(sorted((c[0] for c in cards), key=RANKS.index))
            start = next(
                (
                    h["weight"]
                    for h in body["starting_ranges"][seat]["holdings"]
                    if "".join(h["ranks"]) == key
                ),
                0,
            )
            if not start:
                continue
            if seat == 0:
                distinct = {
                    r
                    for r in key + "".join(c[0] for c in body["boards"][0][:2])
                    if RANKS.index(r) < 8
                }
                start *= 0.5 if len(distinct) >= 4 else 0.1
            rows.append((cards, key, start))
        physical.append(rows)
    joint = [Counter(), Counter()]
    total = 0
    for (a, ka, wa), (b, kb, wb) in product(*physical):
        if set(a) & set(b):
            continue
        mass = wa * wb
        total += mass
        joint[0][ka] += mass
        joint[1][kb] += mass
    for seat, rows in enumerate(result["ranges"]):
        for row in rows:
            key = "".join(row["ranks"])
            assert row["physical_combinations"] == sum(
                k == key for cards, k, w in physical[seat]
            )
            assert row["joint_marginal_probability"] == pytest.approx(
                joint[seat][key] / total, abs=1e-12
            )
            assert row["unnormalized_mass"] == pytest.approx(
                row["physical_combinations"] * row["per_combination_weight"]
            )


def test_starting_rule_and_filters_use_only_cards_visible_at_action():
    body = hand()
    body["boards"] = [["3s", "4c", "Kd"], ["2d", "6c", "9h"]]
    body["starting_ranges"] = [dict(rule="three_card_low", ceiling=6), dict(rule="any")]
    body["actions"][-2]["filter"] = dict(
        rule="four_card_low", ceiling=6, keep=0.7, otherwise=0
    )
    result = propagate(HandInput.model_validate(body))
    pairs = {"".join(h["ranks"]) for h in result["spot"]["ranges"][0]}
    assert "A2" in pairs and "A4" not in pairs and "AA" not in pairs
    assert all(
        "K" not in pair for pair in pairs
    )  # Fifth K did not enter the fourth filter.


@pytest.mark.parametrize(
    "change",
    [
        "duplicate",
        "bad_suit",
        "empty",
        "incompatible",
        "fold",
        "partial",
        "tiny",
        "illegal",
        "bad_stakes",
    ],
)
def test_bad_hand_assumptions_are_explicit_errors(change):
    body = hand()
    if change == "duplicate":
        body["dead"] = ["Ks"]
    elif change == "bad_suit":
        body["boards"][0][0] = "Kx"
    elif change == "empty":
        body["starting_ranges"][0]["holdings"] = []
    elif change == "incompatible":
        body["boards"] = [["As", "Ac", "8d"], ["Ad", "6c", "9h"]]
        body["starting_ranges"] = [
            dict(rule="custom", holdings=[dict(ranks=list("A2"))])
        ] * 2
    elif change == "fold":
        body["actions"] = [dict(action="bring_in"), dict(action="fold")]
    elif change == "partial":
        body["actions"] = []
    elif change == "tiny":
        body["starting_ranges"][0]["holdings"][1]["weight"] = 1e-20
    elif change == "illegal":
        body["actions"][0]["action"] = "raise"
    elif change == "bad_stakes":
        body["stakes"]["bring_in"] = 4
    with pytest.raises((ValueError, ValidationError)):
        propagate(HandInput.model_validate(body))


def test_propagated_hand_solves_through_product_pipeline(client):
    body = hand()
    body["starting_ranges"] = [
        dict(rule="custom", holdings=[dict(ranks=list(pair))]) for pair in ["A3", "A4"]
    ]
    initial = copy.deepcopy(body)
    initial["actions"] = []
    state = client.post("/api/hand/state", json=initial)
    assert state.status_code == 200 and state.json()["actions"] == [
        "bring_in",
        "complete",
    ]
    response = client.post("/api/hand/propagate", json=body)
    assert response.status_code == 200, response.text
    result = response.json()
    assert result["spot"]["paid"] == [9, 9]
    request = dict(
        title="Third-street entered integration",
        spot=result["spot"],
        range_note=result["label"],
        options=dict(iterations=100, seconds=120, memory_mb=1024, threads=2),
    )
    job = client.post("/api/jobs", json=request)
    assert job.status_code == 200, job.text
    solved = wait_job(client, job.json()["id"])
    assert solved["range_note"] == "Assumption-based ranges"
    assert solved["result"]["quality"]["exploitability_percent_starting_pot"] < 1
    assert client.post(f"/api/jobs/{solved['id']}/browse", json={}).status_code == 200


def test_action_likelihoods_multiply_without_double_counting_combos():
    body = hand()
    body["boards"] = [["3s", "4c", "Kd"], ["2d", "6c", "9h"]]
    body["starting_ranges"][0] = dict(
        rule="custom", holdings=[dict(ranks=list(h)) for h in ["A2", "A4", "A7"]]
    )
    body["actions"][0]["filter"] = dict(
        rule="three_card_low", ceiling=6, keep=0.5, otherwise=0.2
    )
    body["actions"][-2]["filter"] = dict(
        rule="four_card_low", ceiling=6, keep=0.6, otherwise=0.2
    )
    result = propagate(HandInput.model_validate(body))
    weights = {"".join(h["ranks"]): h["weight"] for h in result["spot"]["ranges"][0]}
    assert weights == pytest.approx({"A2": 1, "A4": 1 / 3, "A7": 2 / 15})


@pytest.mark.parametrize("probability", [-0.1, 1.1, float("nan"), float("inf")])
def test_invalid_keep_probabilities_are_rejected(probability):
    body = hand()
    body["actions"][0]["filter"] = dict(keep=probability)
    with pytest.raises(ValidationError):
        HandInput.model_validate(body)
