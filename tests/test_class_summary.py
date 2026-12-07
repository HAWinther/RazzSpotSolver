"""Conditional range weights and EVs cross-checked with physical worlds."""

from collections import defaultdict
from functools import lru_cache
import json
import os
from pathlib import Path
import subprocess

import pytest
from physical_oracle import PhysicalOracle, rank_pair
from test_correctness import small
from test_late_roots import spot_at

ROOT = Path(__file__).resolve().parents[1]


@pytest.fixture(scope="module")
def summary_engine(tmp_path_factory):
    target = tmp_path_factory.mktemp("class-summary") / "summary"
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
            str(ROOT / "tests/class_summary_harness.cpp"),
            "-lz",
            "-o",
            str(target),
        ],
        check=True,
        capture_output=True,
        timeout=180,
    )
    return target


def invoke(summary_engine, tmp_path, **body):
    body.setdefault("policy", str(tmp_path / "policy.razz"))
    request = tmp_path / "request.json"
    request.write_text(json.dumps(body))
    result = subprocess.run(
        [str(summary_engine), str(request)], capture_output=True, text=True, timeout=120
    )
    assert result.returncode == 0, result.stderr
    return json.loads(result.stdout)


def test_class_priorities_and_river_has_no_draws(summary_engine, tmp_path):
    cases = [
        ("A2345", "made_6"),
        ("A2346", "made_6"),
        ("A2347", "made_7"),
        ("A2348", "made_8"),
        ("A2349", "made_9"),
        ("A234T", "worse_made"),
        ("A2344", "four_to_6"),
        ("A2377", "four_to_7"),
        ("A2388", "four_to_8"),
        ("A2K99", "paired"),
        ("AA23K", "bricked"),
        ("A23455", "made_6"),
        ("AAA2344", "paired"),
        ("AAA2234", "bricked"),
    ]
    labels = invoke(
        summary_engine, tmp_path, classify=[dict(cards=c) for c, _ in cases]
    )
    assert labels == [label for _, label in cases]


def physical_node(oracle, view, selection):
    """Enumerate physical reaching worlds and roll out a forced current action."""
    spot = oracle.spot
    hero = view["actor"]

    # state = street, actor, target, bets, round paid, total paid, pending, history, terminal, folded
    def actions(state):
        return (
            ["check", "bet"]
            if not state[2]
            else ["fold", "call"] + (["raise"] if state[3] < spot["bet_cap"] else [])
        )

    def policy(i, state):
        hands = oracle.worlds[i][0]
        street, actor = state[:2]
        return oracle.lookup[
            (
                state[7],
                tuple(h[5][0] for h in hands) if street >= 6 else (),
                rank_pair(hands[actor][:2]),
                hands[actor][6][0] if street == 7 else None,
            )
        ][1]

    def advance(i, state, action):
        street, actor, target, bets, rp, paid, pending, hist, _, _ = state
        rp = list(rp)
        paid = list(paid)
        pending = list(pending)
        hist += f"{street}:{actor}:{action};"
        if action == "fold":
            return (
                street,
                actor,
                target,
                bets,
                tuple(rp),
                tuple(paid),
                tuple(pending),
                hist,
                True,
                actor,
            )
        if action in ["bet", "raise"]:
            target += spot["bet"]
            bets += 1
            pending = [True, True]
        if action != "check":
            paid[actor] += target - rp[actor]
            rp[actor] = target
        pending[actor] = False
        terminal = False
        if any(pending):
            actor = 1 - actor
        elif street == 7:
            terminal = True
        else:
            street += 1
            actor = oracle.opener(oracle.worlds[i][0], street)
            target = bets = 0
            rp = [0, 0]
            pending = [True, True]
        return (
            street,
            actor,
            target,
            bets,
            tuple(rp),
            tuple(paid),
            tuple(pending),
            hist,
            terminal,
            -1,
        )

    @lru_cache(None)
    def rollout(i, state):
        if state[8]:
            paid = state[5]
            if state[9] >= 0:
                return -paid[hero] if state[9] == hero else paid[1 - hero]
            win = oracle.worlds[i][2] if hero == 0 else 1 - oracle.worlds[i][2]
            return -paid[hero] + sum(paid) * win
        return sum(
            p * rollout(i, advance(i, state, a))
            for a, p in zip(actions(state), policy(i, state))
        )

    masses = defaultdict(float)
    evs = defaultdict(lambda: [0.0] * len(view["actions"]))
    for i, (hands, _, _) in enumerate(oracle.worlds):
        if view["street"] >= 6 and [h[5][0] for h in hands] != selection.get(
            "sixth", spot["boards"][0][-1:] + spot["boards"][1][-1:]
        ):
            continue
        if (
            view["street"] == 7
            and selection.get("seventh")
            and hands[hero][6][0] != selection["seventh"]
        ):
            continue
        state = (
            oracle.street,
            oracle.opener(hands, oracle.street),
            0,
            0,
            (0, 0),
            tuple(spot["paid"]),
            (True, True),
            "",
            False,
            -1,
        )
        for action in spot.get("root_actions", []):
            state = advance(i, state, action)
        state = (*state[:5], tuple(spot["paid"]), state[6], "", False, -1)
        mass = oracle.weights[i]
        for event in view["history"].strip(";").split(";") if view["history"] else []:
            street, p, action = event.split(":")
            assert (state[0], state[1]) == (int(street), int(p))
            mass *= policy(i, state)[actions(state).index(action)]
            state = advance(i, state, action)
        assert state[:2] == (view["street"], hero)
        key = (
            rank_pair(hands[hero][:2]),
            hands[hero][6][0] if view["street"] == 7 else None,
        )
        masses[key] += mass
        if mass:
            for a, action in enumerate(view["actions"]):
                evs[key][a] += mass * rollout(i, advance(i, state, action))
    z = sum(masses.values())
    return {key: mass / z for key, mass in masses.items()}, {
        key: [value / masses[key] for value in values]
        for key, values in evs.items()
        if masses[key] > 0
    }


def assert_summary(view, expected_weights, expected_evs):
    summary = view["summary"]
    assert summary["reachable"] and summary["evs_computed"]
    assert sum(g["frequency"] for g in summary["classes"]) == pytest.approx(
        1, abs=1e-12
    )
    node_pi = [0.0] * len(view["actions"])
    node_evs = node_pi[:]
    value = 0
    for row in view["rows"]:
        key = (tuple(row["holding"]), row["seventh"])
        weight = expected_weights.get(key, 0)
        assert row["range_probability"] == pytest.approx(weight, abs=1e-11)
        if weight:
            assert row["action_evs"] == pytest.approx(expected_evs[key], abs=1e-8)
            for a in range(len(node_pi)):
                node_pi[a] += weight * row["probabilities"][a]
                node_evs[a] += weight * expected_evs[key][a]
                value += weight * row["probabilities"][a] * expected_evs[key][a]
    assert summary["action_frequencies"] == pytest.approx(node_pi, abs=1e-11)
    assert summary["action_evs"] == pytest.approx(node_evs, abs=1e-8)
    assert summary["policy_ev"] == pytest.approx(value, abs=1e-8)
    for a in range(len(node_pi)):
        assert sum(
            g["frequency"] * g["action_frequencies"][a]
            for g in summary["classes"]
            if g["frequency"]
        ) == pytest.approx(node_pi[a], abs=1e-11)
        assert sum(
            g["frequency"] * g["action_evs"][a]
            for g in summary["classes"]
            if g["frequency"]
        ) == pytest.approx(node_evs[a], abs=1e-8)
    assert sum(
        g["frequency"] * g["policy_ev"] for g in summary["classes"] if g["frequency"]
    ) == pytest.approx(value, abs=1e-8)


@pytest.mark.parametrize("street", [5, 6, 7])
def test_class_weights_and_evs_match_physical_worlds(summary_engine, tmp_path, street):
    spot = spot_at(street)
    views = [dict(include_evs=True)]
    if street == 5:
        views += [
            dict(include_evs=True, sixth=["7", "K"]),
            dict(seventh="T", include_evs=True),
            dict(history="5:0:check;", include_evs=True),
            dict(history="5:0:check;5:1:check;", sixth=["7", "K"], include_evs=True),
            dict(
                history="5:0:check;5:1:check;6:0:check;6:1:check;",
                sixth=["7", "K"],
                seventh="T",
                include_evs=True,
            ),
        ]
    elif street == 6:
        views += [dict(history="6:0:check;6:1:check;", seventh="T", include_evs=True)]
    else:
        views += [dict(seventh="T", include_evs=True)]
    result = invoke(summary_engine, tmp_path, spot=spot, views=views)
    oracle = PhysicalOracle(spot, result["strategy"])
    root = result["views"][0]
    assert root["summary"]["policy_ev"] == pytest.approx(
        result["quality"]["value_seat0"] * (1 if root["actor"] == 0 else -1), abs=1e-8
    )

    for selection, view in zip(views, result["views"]):
        weights, evs = physical_node(oracle, view, selection)
        assert_summary(view, weights, evs)
    if street == 5:
        assert result["views"][0]["summary"] == result["views"][1]["summary"]
        assert result["views"][0]["summary"] == result["views"][2]["summary"]
        shares = {
            g["id"]: g["frequency"] for g in result["views"][0]["summary"]["classes"]
        }
        assert shares["four_to_8"] == pytest.approx(14 / 30)
        assert shares["made_8"] == pytest.approx(16 / 30)


def test_unreached_branch_has_no_fabricated_frequencies_or_evs(
    summary_engine, tmp_path
):
    views = [dict(include_evs=False), dict(history="5:0:bet;", include_evs=True)]
    result = invoke(summary_engine, tmp_path, spot=small(), passive=True, views=views)
    reached, unreached = result["views"]
    assert reached["summary"]["reachable"] and not reached["summary"]["evs_computed"]
    summary = unreached["summary"]
    assert not summary["reachable"]
    assert summary["action_frequencies"] is None and summary["policy_ev"] is None
    assert all(
        row["range_probability"] == 0 and row["action_evs"] is None
        for row in unreached["rows"]
    )
