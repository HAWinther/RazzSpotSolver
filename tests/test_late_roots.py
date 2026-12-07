"""Late-root values and responses compared with every physical deal."""

import copy
import pytest
from physical_oracle import PhysicalOracle
from test_correctness import numerical_engine, run, small
from test_product import client


def spot_at(street):
    spot = small()
    if street >= 6:
        spot["game"] = "rank-hu-sixth-v1" if street == 6 else "rank-hu-seventh-v1"
        spot["boards"] = [list("2587"), list("269K")]
        spot["ranges"][1] = [
            dict(ranks=list(h), weight=w) for h, w in [("34", 3), ("3T", 1)]
        ]
    if street == 7:
        spot["ranges"] = [
            [
                dict(ranks=list(h), seventh=z, weight=w)
                for h, z, w in [("AA", "3", 2), ("A3", "A", 1), ("A3", "T", 0.4)]
            ],
            [
                dict(ranks=list(h), seventh=z, weight=w)
                for h, z, w in [("34", "T", 3), ("3T", "4", 1), ("A4", "3", 0.7)]
            ],
        ]
    return spot


@pytest.mark.parametrize("street", [5, 6, 7])
@pytest.mark.parametrize("prefix", [[], ["check", "bet"], ["bet", "raise"]])
def test_late_root_matches_physical_br(numerical_engine, tmp_path, street, prefix):
    spot = spot_at(street)
    spot["bet_cap"] = 2
    if prefix:
        spot["root_actions"] = prefix
        spot["paid"] = [16, 24] if prefix[0] == "check" else [24, 32]
    result = run(numerical_engine, tmp_path, spot, iterations=7)
    oracle = PhysicalOracle(spot, result["strategy"])
    value, br = oracle.quality()
    assert result["quality"]["value_seat0"] == pytest.approx(value, abs=1e-8)
    assert result["quality"]["best_response_values"] == pytest.approx(br, abs=1e-8)


def test_reach_weighted_sixth_extraction_matches_standalone(tmp_path):
    import json
    import os
    import subprocess
    from pathlib import Path

    root = Path(__file__).resolve().parents[1]
    target = tmp_path / "subtree-check"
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
            str(root / "engine"),
            str(root / "tests/sixth_consistency_harness.cpp"),
            "-o",
            str(target),
        ],
        check=True,
        capture_output=True,
        timeout=180,
    )
    request = tmp_path / "request.json"
    request.write_text(json.dumps(dict(spot=small())))
    result = subprocess.run(
        [str(target), str(request)],
        capture_output=True,
        text=True,
        check=True,
        timeout=120,
    )
    report = json.loads(result.stdout)
    copied = report["copied_standalone"]
    parent = report["parent_subtree"]
    fresh = report["fresh_standalone"]
    assert copied["value_seat0"] == pytest.approx(parent["value_seat0"], abs=1e-9)
    assert copied["best_response_values"] == pytest.approx(
        parent["best_response_values"], abs=1e-9
    )
    # Original and newly converged profiles may differ by their measured finite-solve errors.
    error = 2 * (parent["exploitability_chips"] + fresh["exploitability_chips"])
    assert abs(fresh["value_seat0"] - parent["value_seat0"]) <= error + 1e-8
    assert fresh["exploitability_percent_starting_pot"] < 0.1


@pytest.mark.parametrize("street", [5, 6, 7])
def test_new_root_saved_policy_browse_practice_and_resume(client, tmp_path, street):
    from test_product import wait_job

    spot = spot_at(street)
    spot["bet_cap"] = 2
    spot["root_actions"] = ["check", "bet"]
    spot["paid"] = [16, 24]
    body = dict(
        title=f"Facing bet on {street}",
        spot=spot,
        options=dict(
            iterations=150, seconds=120, memory_mb=1024, threads=2, keep_checkpoint=True
        ),
    )
    started = client.post("/api/jobs", json=body)
    assert started.status_code == 200, started.text
    solved = wait_job(client, started.json()["id"])
    browsed = client.post(f"/api/jobs/{solved['id']}/browse", json={})
    assert browsed.status_code == 200, browsed.text
    node = browsed.json()
    assert node["street"] == street and node["actions"] == ["fold", "call", "raise"]
    assert all(len(row["holding"]) == 2 for row in node["rows"])
    if street == 7:
        assert all(row["seventh"] is not None for row in node["rows"])
    session = client.post(
        "/api/sessions", json=dict(job_id=solved["id"], hero=node["actor"], seed=13)
    )
    assert session.status_code == 200, session.text
    view = session.json()["view"]
    assert not view["terminal"]
    assert view["pot"] == 40 and view["street"] == street
    hero = node["actor"]
    assert view["seats"][1 - hero]["cards"][:2] == [None, None]
    if street == 7:
        assert (
            view["seats"][1 - hero]["cards"][6] is None
            and view["seats"][hero]["cards"][6] is not None
        )
    advice = client.post(f"/api/sessions/{session.json()['id']}/advice", json={})
    assert advice.status_code == 200, advice.text
    continued = copy.deepcopy(body)
    continued["resume_job"] = solved["id"]
    continued["options"]["iterations"] = 1
    resumed = client.post("/api/jobs", json=continued)
    assert resumed.status_code == 200, resumed.text
    resumed = wait_job(client, resumed.json()["id"])
    assert resumed["result"]["starting_iterations"] == solved["result"]["iterations"]


@pytest.mark.parametrize("street", [5, 6, 7])
def test_root_betting_state_adds_chips_once_and_can_reset(client, street):
    spot = spot_at(street)
    spot["bet_cap"] = 4
    response = client.post("/api/spot/root-state", json=dict(spot=spot, action="check"))
    assert response.status_code == 200, response.text
    response = client.post(
        "/api/spot/root-state", json=dict(spot=response.json()["spot"], action="bet")
    )
    assert response.status_code == 200, response.text
    rooted = response.json()["spot"]
    assert rooted["paid"] == [16, 24] and rooted["root_actions"] == ["check", "bet"]
    assert response.json()["state"]["actor"] == 0
    response = client.post("/api/spot/root-state", json=dict(spot=rooted, reset=True))
    assert response.status_code == 200 and response.json()["spot"]["paid"] == [16, 16]
    assert "root_actions" not in response.json()["spot"]


@pytest.mark.parametrize(
    "change",
    [
        "closed",
        "fold",
        "underpaid",
        "missing_private_seventh",
        "duplicate_seventh",
        "too_many_known",
    ],
)
def test_invalid_late_roots_rejected_before_solving(client, change):
    spot = spot_at(7)
    if change == "closed":
        spot["root_actions"] = ["check", "check"]
    elif change == "fold":
        spot["root_actions"] = ["bet", "fold"]
    elif change == "underpaid":
        spot["root_actions"] = ["bet"]
        spot["paid"] = [0, 10]
    elif change == "missing_private_seventh":
        del spot["ranges"][0][0]["seventh"]
    elif change == "duplicate_seventh":
        spot["ranges"][0].append(copy.deepcopy(spot["ranges"][0][0]))
    elif change == "too_many_known":
        spot["boards"][0] = list("AAAA")
        spot["boards"][1] = list("AAA2")
    response = client.post("/api/spot/root-state", json=dict(spot=spot))
    assert response.status_code == 422, response.text


def test_hand_continues_to_facing_sixth_and_seventh_without_future_leak():
    from backend.ranges import HandInput, propagate
    from test_ranges import hand

    body = hand()
    body["continue_late"] = True
    body["boards"][0].append("Jc")
    body["boards"][1].append("Qh")
    # Entered sixth cards must not remove J/Q when reviewing fifth.
    fifth = propagate(HandInput.model_validate(body))
    assert all(len(b) == 3 for b in fifth["spot"]["boards"])
    body["actions"] += [dict(action="check"), dict(action="check")]
    sixth = propagate(HandInput.model_validate(body))
    assert sixth["spot"]["game"] == "rank-hu-sixth-v1"
    assert sixth["spot"]["paid"] == [9, 9]
    body["actions"] += [dict(action="bet")]
    facing = propagate(HandInput.model_validate(body))
    assert facing["spot"]["root_actions"] == ["bet"] and facing["spot"]["paid"] == [
        9,
        17,
    ]
    body["actions"] += [dict(action="call")]
    seventh = propagate(HandInput.model_validate(body))
    assert seventh["spot"]["game"] == "rank-hu-seventh-v1"
    assert seventh["spot"]["paid"] == [17, 17]
    assert all("seventh" in row for rows in seventh["spot"]["ranges"] for row in rows)
    # Condition on a seventh-street action using own private seventh, never opponent's.
    body["actions"] += [
        dict(
            action="bet",
            filter=dict(rule="four_card_low", ceiling=8, keep=0.8, otherwise=0.2),
        )
    ]
    facing = propagate(HandInput.model_validate(body))
    assert facing["spot"]["root_actions"] == ["bet"] and facing["spot"]["paid"] == [
        17,
        25,
    ]


def test_seventh_node_bundle_build_solve_import(client, tmp_path):
    import io
    import subprocess
    import tarfile

    body = dict(
        title="Seventh node round trip",
        spot=spot_at(7),
        options=dict(iterations=150, seconds=120, memory_mb=1024, threads=2),
    )
    response = client.post("/api/node-jobs", json=body)
    assert response.status_code == 200, response.text
    bundle = client.get(response.json()["download"]).content
    with tarfile.open(fileobj=io.BytesIO(bundle)) as archive:
        archive.extractall(tmp_path, filter="data")
    subprocess.run(
        ["bash", "run-node.sh", "2"],
        cwd=tmp_path,
        check=True,
        capture_output=True,
        timeout=180,
    )
    imported = client.post(
        "/api/import", content=(tmp_path / "results/spot-result.tar.gz").read_bytes()
    )
    assert imported.status_code == 200, imported.text
    job = imported.json()
    assert job["spot"]["game"] == "rank-hu-seventh-v1"
    result = client.post(f"/api/jobs/{job['id']}/browse", json={})
    assert result.status_code == 200 and result.json()["street"] == 7
