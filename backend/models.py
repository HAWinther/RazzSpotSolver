"""Validated inputs for heads-up fifth-to-seventh conditional spots."""

from collections import Counter
from typing import Any, Literal

from pydantic import BaseModel, ConfigDict, Field

RANKS = "A23456789TJQK"


class Options(BaseModel):
    model_config = ConfigDict(extra="forbid")
    iterations: int = Field(default=500, ge=1, le=1_000_000)
    seconds: int = Field(default=1800, ge=1, le=28800)
    memory_mb: int = Field(default=10240, ge=64, le=10240)
    threads: int = Field(default=8, ge=1, le=128)
    target_pot_fraction: float = Field(default=0.01, gt=0, le=0.01)
    grading_pot_fraction: float = Field(default=0.01, gt=0, le=0.01)
    local_target_pot_fraction: float = Field(default=0.01, gt=0, le=0.01)
    stop_when: Literal["global", "local", "both"] = "global"
    keep_checkpoint: bool = False


class SolveInput(BaseModel):
    model_config = ConfigDict(extra="forbid")
    title: str = Field(default="Razz spot", min_length=1, max_length=120)
    spot: dict[str, Any]
    range_note: str = Field(
        default="User-specified conditional analysis ranges.", max_length=300
    )
    options: Options = Field(default_factory=Options)
    resume_job: str | None = None
    training_source_job: str | None = None


def normalize_spot(value: dict) -> dict:
    allowed = {
        "game",
        "boards",
        "ranges",
        "dead",
        "paid",
        "bet",
        "bet_cap",
        "range_weighting",
        "root_actions",
    }
    if set(value) - allowed:
        raise ValueError("Unknown spot field")
    game = value.get("game", "rank-hu-fifth-v1")
    street = {
        "rank-hu-fifth-v1": 5,
        "rank-hu-sixth-v1": 6,
        "rank-hu-seventh-v1": 7,
    }.get(game)
    if street is None:
        raise ValueError("Choose a heads-up fifth, sixth or seventh-street root")
    if (
        value.get("range_weighting", "per-physical-combination")
        != "per-physical-combination"
    ):
        raise ValueError("Range weights apply per physical combination")
    boards = value.get("boards")
    if not isinstance(boards, list) or len(boards) != 2:
        raise ValueError("Enter two exposed boards")
    if any(
        not isinstance(b, list) or len(b) != (3 if street == 5 else 4) for b in boards
    ):
        raise ValueError("Fifth needs three exposed ranks; sixth/seventh need four")
    dead = value.get("dead", [])
    if not isinstance(dead, list):
        raise ValueError("Dead cards must be a list of ranks")
    known = [r for board in boards for r in board] + dead
    if any(not isinstance(r, str) or r not in RANKS or len(r) != 1 for r in known):
        raise ValueError("Use ranks A23456789TJQK, without suits")
    counts = Counter(known)
    if any(n > 4 for n in counts.values()) or 52 - len(known) < (
        8 if street == 5 else 6
    ):
        raise ValueError("Public/dead cards exceed the deck or leave too few cards")
    ranges = value.get("ranges", [None, None])
    if not isinstance(ranges, list) or len(ranges) != 2:
        raise ValueError("Provide two ranges")
    normalized = []
    for entries in ranges:
        if entries is None:
            normalized.append(None)
            continue
        if not isinstance(entries, list) or not 1 <= len(entries) <= (
            1183 if street == 7 else 91
        ):
            raise ValueError(
                "Each range needs 1–91 holdings (up to 1183 hole-pair/seventh types on seventh)"
            )
        seen, rows = set(), []
        for entry in entries:
            if not isinstance(entry, dict) or set(entry) - (
                {"ranks", "weight", "seventh"} if street == 7 else {"ranks", "weight"}
            ):
                raise ValueError("Holdings contain ranks and weight only")
            ranks = entry.get("ranks")
            if (
                not isinstance(ranks, list)
                or len(ranks) != 2
                or any(
                    not isinstance(r, str) or len(r) != 1 or r not in RANKS
                    for r in ranks
                )
            ):
                raise ValueError("A holding needs two ranks, such as A2 or 33")
            ranks = sorted(ranks, key=RANKS.index)
            seventh = entry.get("seventh") if street == 7 else None
            if street == 7 and (
                not isinstance(seventh, str)
                or len(seventh) != 1
                or seventh not in RANKS
            ):
                raise ValueError("Seventh-street holdings need a private seventh rank")
            key = "".join(ranks) + ("/" + seventh if seventh else "")
            if key in seen:
                raise ValueError(f"Duplicate holding {key}")
            seen.add(key)
            if any(
                holding_count > 4 - counts[r]
                for r, holding_count in Counter(
                    ranks + ([seventh] if seventh else [])
                ).items()
            ):
                raise ValueError(f"Holding {key} conflicts with public/dead cards")
            weight = entry.get("weight", 1.0)
            if (
                isinstance(weight, bool)
                or not isinstance(weight, (int, float))
                or not 1e-12 <= weight <= 1e12
            ):
                raise ValueError(
                    "Positive range weights must be between 1e-12 and 1e12; omit excluded hands"
                )
            row = {"ranks": ranks, "weight": float(weight)}
            if seventh:
                row["seventh"] = seventh
            rows.append(row)
        normalized.append(rows)
    paid = value.get("paid", [9, 9])
    if (
        not isinstance(paid, list)
        or len(paid) != 2
        or any(type(x) is not int or not 0 <= x <= 1_000_000 for x in paid)
        or sum(paid) < 1
    ):
        raise ValueError(
            "Enter two nonnegative committed amounts with a positive total pot"
        )
    bet, cap = value.get("bet", 8), value.get("bet_cap", 4)
    if (
        type(bet) is not int
        or not 2 <= bet <= 1_000_000
        or type(cap) is not int
        or not 1 <= cap <= 4
    ):
        raise ValueError("Bet size must be an integer ≥2; bet cap must be 1–4")
    result = dict(
        game=game,
        boards=boards,
        ranges=normalized,
        dead=dead,
        paid=paid,
        bet=bet,
        bet_cap=cap,
    )

    prefix = value.get("root_actions", [])
    if (
        not isinstance(prefix, list)
        or len(prefix) > 12
        or any(not isinstance(a, str) for a in prefix)
    ):
        raise ValueError(
            "Root actions must be a short list of legal same-street actions"
        )
    if prefix:
        result["root_actions"] = prefix[:]
    from .ranges import late_root_state

    late_root_state(result)
    return result
