"""Explicit analysis ranges; no inferred full-hand equilibrium claims."""

from .models import RANKS


def presets():
    base = dict(
        game="rank-hu-fifth-v1",
        boards=[list("K78"), list("269")],
        dead=[],
        paid=[9, 9],
        bet=8,
        bet_cap=4,
        ranges=[None, None],
    )
    quick = {
        **base,
        "bet_cap": 1,
        "ranges": [
            [{"ranks": list("A3"), "weight": 1}],
            [{"ranks": list("A4"), "weight": 1}],
        ],
    }
    lows = [
        {"ranks": [a, b], "weight": 1}
        for i, a in enumerate(RANKS[:5])
        for b in RANKS[i + 1 : 5]
    ]
    return [
        dict(id="quick", title="Quick full-deck example · narrow ranges", spot=quick),
        dict(id="full", title="K78 vs 269 · all holdings", spot=base),
        dict(
            id="wheel",
            title="K78 vs 269 · two wheel ranks",
            spot={**base, "ranges": [lows, lows]},
        ),
        dict(
            id="paired",
            title="KK8 vs 269 · all holdings",
            spot={**base, "boards": [list("KK8"), list("269")]},
        ),
    ]
