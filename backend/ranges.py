"""Assumption-based HU ranges and legal third/fourth-street accounting.

Weights sent to the solver are PER physical combination. Multiplicities appear
in the displayed masses, never multiplied into those weights a second time.
"""

from collections import Counter
from dataclasses import dataclass
from itertools import combinations_with_replacement
import math
from typing import Literal

from pydantic import BaseModel, ConfigDict, Field, model_validator

from .models import RANKS, normalize_spot


class Model(BaseModel):
    model_config = ConfigDict(extra="forbid", allow_inf_nan=False)


class Stakes(Model):
    ante: int = Field(default=1, ge=0, le=1_000_000, strict=True)
    bring_in: int = Field(default=1, ge=1, le=1_000_000, strict=True)
    small_bet: int = Field(default=4, ge=2, le=1_000_000, strict=True)
    big_bet: int = Field(default=8, ge=2, le=1_000_000, strict=True)
    bet_cap: int = Field(default=4, ge=1, le=4, strict=True)

    @model_validator(mode="after")
    def amounts(self):
        if not self.bring_in < self.small_bet <= self.big_bet:
            raise ValueError("Require bring-in < small bet <= big bet")
        return self


class Holding(Model):
    ranks: list[str] = Field(min_length=2, max_length=2)
    weight: float = Field(default=1, ge=0, le=1e12)

    @model_validator(mode="after")
    def valid_pair(self):
        if any(r not in RANKS or len(r) != 1 for r in self.ranks):
            raise ValueError("Custom holdings need two ranks from A23456789TJQK")
        self.ranks = sorted(self.ranks, key=RANKS.index)
        return self


class StartingRange(Model):
    rule: Literal["any", "three_card_low", "custom"] = "any"
    ceiling: int = Field(default=8, ge=6, le=10, strict=True)
    holdings: list[Holding] = Field(default_factory=list, max_length=91)

    @model_validator(mode="after")
    def unique(self):
        keys = [tuple(h.ranks) for h in self.holdings]
        if len(keys) != len(set(keys)):
            raise ValueError("Duplicate custom holding")
        return self


class ActionFilter(Model):
    rule: Literal["anything", "three_card_low", "four_card_low"] = "anything"
    ceiling: int = Field(default=8, ge=6, le=10, strict=True)
    keep: float = Field(default=1, ge=0, le=1)
    otherwise: float = Field(default=0, ge=0, le=1)


class Action(Model):
    action: Literal["bring_in", "complete", "check", "bet", "raise", "call", "fold"]
    filter: ActionFilter = Field(default_factory=ActionFilter)


class HandInput(Model):
    stakes: Stakes = Field(default_factory=Stakes)
    boards: list[list[str]]
    dead: list[str] = Field(default_factory=list, max_length=38)
    starting_ranges: list[StartingRange] = Field(
        default_factory=lambda: [StartingRange(), StartingRange()]
    )
    actions: list[Action] = Field(default_factory=list, max_length=32)

    @model_validator(mode="after")
    def cards(self):
        if len(self.boards) != 2 or any(len(b) != 3 for b in self.boards):
            raise ValueError(
                "Provide door, fourth and fifth cards for each of two seats"
            )
        cards = [c for b in self.boards for c in b] + self.dead
        if any(len(c) != 2 or c[0] not in RANKS or c[1] not in "cdhs" for c in cards):
            raise ValueError("Use suited cards such as Ks, 2d or Tc")
        if len(cards) != len(set(cards)):
            raise ValueError("A known physical card appears more than once")
        if 52 - len(cards) < 8:
            raise ValueError("Leave four hidden cards and four future cards available")
        if len(self.starting_ranges) != 2:
            raise ValueError("Provide one starting range per seat")
        return self


def board_key(cards):
    counts = Counter(RANKS.index(c[0]) + 1 for c in cards)
    groups = sorted(((n, r) for r, n in counts.items()), reverse=True)
    ns = list(counts.values())
    category = (
        5
        if max(ns) == 4
        else 3 if max(ns) == 3 else 2 if ns.count(2) == 2 else 1 if max(ns) == 2 else 0
    )
    return category, tuple(r for n, r in groups)


@dataclass
class EarlyState:
    hand: HandInput

    def __post_init__(self):
        self.street = 3
        self.actor = max(
            range(2),
            key=lambda p: (
                RANKS.index(self.hand.boards[p][0][0]),
                "cdhs".index(self.hand.boards[p][0][1]),
            ),
        )
        self.target = self.bets = 0
        self.forced = True
        self.terminal = False
        self.paid = [self.hand.stakes.ante] * 2
        self.round = [0, 0]
        self.pending = [True, True]
        self.history = ""

    def legal(self):
        if self.terminal or self.street >= 5:
            return []
        if self.forced:
            return ["bring_in", "complete"]
        if self.target == 0:
            return ["check", "bet"]
        actions = (
            ["fold", "call"] if self.round[self.actor] < self.target else ["check"]
        )
        if self.bets < self.hand.stakes.bet_cap:
            actions.append("complete" if self.bets == 0 else "raise")
        return actions

    def apply(self, action):
        if action not in self.legal():
            raise ValueError(
                f"Illegal action {action} on street {self.street} for seat {self.actor+1}"
            )
        p = self.actor
        self.history += f"{self.street}:{p}:{action};"
        increase = action in {"bring_in", "complete", "bet", "raise"}
        if action == "fold":
            self.terminal = True
        elif action == "bring_in":
            self.target = self.hand.stakes.bring_in
        elif action in {"complete", "bet"}:
            self.target = self.hand.stakes.small_bet
            self.bets += 1
        elif action == "raise":
            self.target += self.hand.stakes.small_bet
            self.bets += 1
        if action not in {"fold", "check"}:
            self.paid[p] += self.target - self.round[p]
            self.round[p] = self.target
        self.forced = False
        if increase:
            self.pending = [True, True]
        self.pending[p] = False
        if self.terminal:
            return
        if not any(self.pending):
            self.street += 1
            self.target = self.bets = 0
            self.round = [0, 0]
            self.pending = [True, True]
            self.actor = min(
                range(2),
                key=lambda q: board_key(self.hand.boards[q][: self.street - 2]),
            )
        else:
            self.actor = 1 - p

    def view(self):
        return dict(
            street=self.street,
            actor=self.actor,
            target=self.target,
            bets=self.bets,
            forced=self.forced,
            terminal=self.terminal,
            paid=self.paid[:],
            round=self.round[:],
            pending=self.pending[:],
            history=self.history,
            actions=self.legal(),
            ready=self.street == 5 and not self.terminal,
        )


def replay(hand):
    state = EarlyState(hand)
    events = []
    for index, selection in enumerate(hand.actions):
        events.append(
            dict(
                index=index,
                street=state.street,
                actor=state.actor,
                action=selection.action,
                filter=selection.filter.model_dump(),
            )
        )
        state.apply(selection.action)
    return state, events


def hand_state(hand: HandInput):
    state, events = replay(hand)
    return dict(**state.view(), events=events)


def combinations(pair, inventory):
    return math.prod(
        math.comb(inventory[r], n) if inventory[r] >= n else 0
        for r, n in Counter(pair).items()
    )


def matches(pair, board, rule, ceiling):
    if rule == "anything":
        return True
    count = 3 if rule == "three_card_low" else 4
    return (
        len({r for r in pair + [c[0] for c in board] if RANKS.index(r) + 1 <= ceiling})
        >= count
    )


def propagate(hand: HandInput):
    state, events = replay(hand)
    if not state.view()["ready"]:
        raise ValueError(
            "Complete a non-folded third/fourth action line to the start of fifth street"
        )
    inventory = Counter({r: 4 for r in RANKS})
    inventory.subtract(c[0] for b in hand.boards for c in b)
    inventory.subtract(c[0] for c in hand.dead)
    pairs = [list(h) for h in combinations_with_replacement(RANKS, 2)]
    ranges, displays = [], []
    for seat, start in enumerate(hand.starting_ranges):
        custom = {tuple(h.ranks): h.weight for h in start.holdings}
        logs = []
        for pair in pairs:
            ways = combinations(pair, inventory)
            if not ways:
                continue
            weight = (
                custom.get(tuple(pair), 0)
                if start.rule == "custom"
                else float(
                    start.rule == "any"
                    or matches(
                        pair, hand.boards[seat][:1], "three_card_low", start.ceiling
                    )
                )
            )
            if not weight:
                continue
            log = math.log(weight)
            for event in events:
                if event["actor"] != seat:
                    continue
                f = event["filter"]
                keep = (
                    f["keep"]
                    if matches(
                        pair,
                        hand.boards[seat][: event["street"] - 2],
                        f["rule"],
                        f["ceiling"],
                    )
                    else f["otherwise"]
                )
                if keep == 0:
                    log = -math.inf
                    break
                log += math.log(keep)
            if math.isfinite(log):
                logs.append((pair, ways, log))
        if not logs:
            raise ValueError(f"Seat {seat+1}'s assumptions leave an empty range")
        maximum = max(log for _, _, log in logs)
        if any(log - maximum < math.log(1e-12) for _, _, log in logs):
            raise ValueError(
                f"Seat {seat+1}'s relative weights fall below the solver's 1e-12 precision contract; simplify the filters"
            )
        rows = [
            dict(ranks=pair, weight=math.exp(log - maximum)) for pair, _, log in logs
        ]
        display = [
            dict(
                ranks=row["ranks"],
                physical_combinations=ways,
                per_combination_weight=row["weight"],
                unnormalized_mass=ways * row["weight"],
            )
            for row, (_, ways, _) in zip(rows, logs)
        ]
        ranges.append(rows)
        displays.append(display)
    # Exact cross-seat compatibility, without independent marginal approximations.
    masses = [[0.0] * len(r) for r in ranges]
    for i, a in enumerate(ranges[0]):
        left = inventory.copy()
        left.subtract(a["ranks"])
        first = combinations(a["ranks"], inventory)
        for j, b in enumerate(ranges[1]):
            mass = first * combinations(b["ranks"], left) * a["weight"] * b["weight"]
            masses[0][i] += mass
            masses[1][j] += mass
    total = sum(masses[0])
    if total <= 0:
        raise ValueError("The two propagated ranges have no compatible physical deal")
    for seat in range(2):
        for row, mass in zip(displays[seat], masses[seat]):
            row["joint_marginal_probability"] = mass / total
    spot = normalize_spot(
        dict(
            game="rank-hu-fifth-v1",
            boards=[[c[0] for c in b] for b in hand.boards],
            dead=[c[0] for c in hand.dead],
            ranges=ranges,
            paid=state.paid,
            bet=hand.stakes.big_bet,
            bet_cap=hand.stakes.bet_cap,
        )
    )
    return dict(
        spot=spot,
        ranges=displays,
        state=state.view(),
        events=events,
        label="Assumption-based ranges",
        range_weighting="per-physical-combination",
        joint_weighted_combinations=total,
        note="Early actions are user assumptions. No third/fourth-street strategy is solved. Card multiplicities are applied once by the engine.",
    )
