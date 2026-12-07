"""Independent physical-deal oracle, restored from legacy test_fifth.py.

Enumerates actual suits and every ordered four-card runout. Betting transitions,
showdown subsets and information-set best responses use no engine code.
"""

from collections import Counter, defaultdict
from itertools import combinations, permutations, product

RANKS = "A23456789TJQK"
DECK = [r + s for r in RANKS for s in "cdhs"]


def low_key(cards):
    counts = Counter(RANKS.index(c[0]) + 1 for c in cards)
    groups = sorted(((n, r) for r, n in counts.items()), reverse=True)
    ns = sorted(counts.values(), reverse=True)
    category = {
        (1, 1, 1, 1, 1): 0,
        (2, 1, 1, 1): 1,
        (2, 2, 1): 2,
        (3, 1, 1): 3,
        (3, 2): 4,
        (4, 1): 5,
    }.get(tuple(ns))
    if len(cards) < 5:
        category = (
            5
            if ns[0] == 4
            else 3 if ns[0] == 3 else 2 if ns.count(2) == 2 else 1 if ns[0] == 2 else 0
        )
    return (category, tuple(r for n, r in groups))


def rank_pair(cards):
    return tuple(sorted((c[0] for c in cards), key=RANKS.index))


class PhysicalOracle:
    def __init__(self, spot, strategy):
        self.spot = spot
        self.street = {
            "rank-hu-fifth-v1": 5,
            "rank-hu-sixth-v1": 6,
            "rank-hu-seventh-v1": 7,
        }[spot["game"]]
        available = {r: [r + s for s in "cdhs"] for r in RANKS}
        self.boards = [[available[r].pop(0) for r in b] for b in spot["boards"]]
        for r in spot["dead"]:
            available[r].pop(0)
        stock = [c for cards in available.values() for c in cards]
        ranges = []
        for entries in spot["ranges"]:
            rows = []
            for entry in entries:
                a, b = entry["ranks"]
                pairs = (
                    combinations(available[a], 2)
                    if a == b
                    else product(available[a], available[b])
                )
                for h in pairs:
                    if self.street == 7:
                        for z in available[entry["seventh"]]:
                            if z not in h:
                                rows.append((tuple(h) + (z,), entry.get("weight", 1)))
                    else:
                        rows.append((tuple(h), entry.get("weight", 1)))
            ranges.append(rows)
        self.worlds = []
        for (a, wa), (b, wb) in product(*ranges):
            if len(set(a + b)) != len(a + b):
                continue
            deck = [c for c in stock if c not in a + b]
            for draw in permutations(
                deck, 4 if self.street == 5 else 2 if self.street == 6 else 0
            ):
                if self.street == 5:
                    x, y, u, v = draw
                    hands = [
                        a + tuple(self.boards[0]) + (x, u),
                        b + tuple(self.boards[1]) + (y, v),
                    ]
                elif self.street == 6:
                    u, v = draw
                    hands = [
                        a + tuple(self.boards[0]) + (u,),
                        b + tuple(self.boards[1]) + (v,),
                    ]
                else:
                    hands = [
                        a[:2] + tuple(self.boards[0]) + (a[2],),
                        b[:2] + tuple(self.boards[1]) + (b[2],),
                    ]
                scores = [min(low_key(c) for c in combinations(h, 5)) for h in hands]
                win = (
                    1 if scores[0] < scores[1] else 0 if scores[0] > scores[1] else 0.5
                )
                self.worlds.append((hands, wa * wb, win))
        assert self.worlds
        z = sum(w for _, w, _ in self.worlds)
        self.weights = [w / z for _, w, _ in self.worlds]
        self.lookup = {}
        for row in strategy:
            p = row["actor"]
            n = len(row["actions"])
            for h, private in enumerate(row["private"]):
                holes = tuple(spot["ranges"][p][private["hole_index"]]["ranks"])
                key = (
                    row["history"],
                    tuple(row.get("sixth_ranks", [])),
                    holes,
                    private["seventh"],
                )
                self.lookup[key] = (
                    row["actions"],
                    row["probabilities"][h * n : (h + 1) * n],
                )

    def opener(self, hands, street):
        return min(range(2), key=lambda p: low_key(hands[p][2 : min(street, 6)]))

    def evaluate(self, hero=0, response=False, clairvoyant=False):
        def walk(
            ids, street, actor, target, bets, round_paid, paid, pending, history, reach
        ):
            actions = (
                ["check", "bet"]
                if target == 0
                else ["fold", "call"]
                + (["raise"] if bets < self.spot["bet_cap"] else [])
            )
            policies = {}
            for i in ids:
                hands = self.worlds[i][0]
                key = (
                    history,
                    tuple(h[5][0] for h in hands) if street >= 6 else (),
                    rank_pair(hands[actor][:2]),
                    hands[actor][6][0] if street == 7 else None,
                )
                expected, pi = self.lookup[key]
                assert expected == actions
                policies[i] = pi
            values = []
            for a, action in enumerate(actions):
                nr = {
                    i: reach[i] * (policies[i][a] if actor != hero else 1) for i in ids
                }
                rp = list(round_paid)
                nd = list(paid)
                wait = list(pending)
                nt = target
                nb = bets
                hist = history + f"{street}:{actor}:{action};"
                if action == "fold":
                    value = {
                        i: self.weights[i]
                        * nr[i]
                        * (-paid[hero] if actor == hero else paid[1 - hero])
                        for i in ids
                    }
                else:
                    if action in ("bet", "raise"):
                        nt += self.spot["bet"]
                        nb += 1
                        wait = [True, True]
                    if action != "check":
                        nd[actor] += nt - rp[actor]
                        rp[actor] = nt
                    wait[actor] = False
                    if any(wait):
                        value = walk(
                            ids, street, 1 - actor, nt, nb, rp, nd, wait, hist, nr
                        )
                    elif street == 7:
                        value = {
                            i: self.weights[i]
                            * nr[i]
                            * (
                                -nd[hero]
                                + sum(nd)
                                * (
                                    self.worlds[i][2]
                                    if hero == 0
                                    else 1 - self.worlds[i][2]
                                )
                            )
                            for i in ids
                        }
                    else:
                        groups = defaultdict(list)
                        for i in ids:
                            hands = self.worlds[i][0]
                            # Sixth cards are public. Seventh cards stay private.
                            public = tuple(h[5] for h in hands) if street == 5 else ()
                            groups[public].append(i)
                        value = {}
                        for group in groups.values():
                            first = self.opener(self.worlds[group[0]][0], street + 1)
                            value.update(
                                walk(
                                    group,
                                    street + 1,
                                    first,
                                    0,
                                    0,
                                    [0, 0],
                                    nd,
                                    [True, True],
                                    hist,
                                    nr,
                                )
                            )
                values.append(value)
            if actor == hero and response:
                groups = defaultdict(list)
                for i in ids:
                    own = self.worlds[i][0][hero]
                    observation = tuple(sorted(own[:2])) + (
                        (own[6],) if street == 7 or clairvoyant else ()
                    )
                    groups[observation].append(i)
                result = {}
                for group in groups.values():
                    best = max(
                        range(len(actions)),
                        key=lambda a: sum(values[a][i] for i in group),
                    )
                    result.update({i: values[best][i] for i in group})
                return result
            return {
                i: sum(
                    values[a][i] * (policies[i][a] if actor == hero else 1)
                    for a in range(len(actions))
                )
                for i in ids
            }

        ids = list(range(len(self.worlds)))
        actor = self.opener(self.worlds[0][0], self.street)
        target = bets = 0
        round_paid = [0, 0]
        pending = [True, True]
        for action in self.spot.get("root_actions", []):
            if action in ("bet", "raise"):
                target += self.spot["bet"]
                bets += 1
                pending = [True, True]
            if action != "check":
                round_paid[actor] = target
            pending[actor] = False
            actor = 1 - actor
        result = walk(
            ids,
            self.street,
            actor,
            target,
            bets,
            round_paid,
            self.spot["paid"],
            pending,
            "",
            dict.fromkeys(ids, 1.0),
        )
        return sum(result.values())

    def quality(self):
        return self.evaluate(), [self.evaluate(p, response=True) for p in range(2)]
