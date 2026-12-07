import { useEffect, useRef, useState } from "react";
import RangeEditor from "./RangeEditor";
import { api, Holding, Spot } from "./types";

type Rule = "anything" | "three_card_low" | "four_card_low";
type Filter = { rule: Rule; ceiling: number; keep: number; otherwise: number };
type Start = {
  rule: "any" | "three_card_low" | "custom";
  ceiling: number;
  holdings: Holding[];
};
type Hand = {
  continue_late: boolean;
  stakes: {
    ante: number;
    bring_in: number;
    small_bet: number;
    big_bet: number;
    bet_cap: number;
  };
  boards: string[][];
  dead: string[];
  starting_ranges: Start[];
  actions: { action: string; filter: Filter }[];
};
type Event = { index: number; street: number; actor: number; action: string };
type State = {
  street: number;
  actor: number;
  paid: number[];
  actions: string[];
  ready: boolean;
  terminal: boolean;
  events: Event[];
};
type Propagation = {
  spot: Spot;
  ranges: {
    physical_combinations: number;
    joint_marginal_probability: number;
  }[][];
  label: string;
};
const all: Filter = { rule: "anything", ceiling: 8, keep: 1, otherwise: 0 };
const initial: Hand = {
  continue_late: true,
  stakes: { ante: 1, bring_in: 1, small_bet: 4, big_bet: 8, bet_cap: 4 },
  boards: [
    ["Ks", "7c", "8d", ""],
    ["2d", "6c", "9h", ""],
  ],
  dead: [],
  starting_ranges: [0, 1].map(() => ({
    rule: "any",
    ceiling: 8,
    holdings: [],
  })),
  actions: [],
};
const cardText = (s: string) =>
  s.trim().replace(/^10/i, "T").slice(0, 1).toUpperCase() +
  s.trim().replace(/^10/i, "T").slice(1).toLowerCase();
const ceilings = [6, 7, 8, 9, 10];
const lowName = (n: number) => (n === 10 ? "T" : String(n));

export default function HandEntry({ onUse }: { onUse: (spot: Spot) => void }) {
  const revision = useRef(0);
  const [hand, setHand] = useState<Hand>(initial);
  const [state, setState] = useState<State | null>(null);
  const [error, setError] = useState("");
  const [preview, setPreview] = useState<Propagation | null>(null);
  const [busy, setBusy] = useState(false);
  const [deadText, setDeadText] = useState("");
  function change(next: Hand, reset = false) {
    revision.current += 1;
    setHand(reset ? { ...next, actions: [] } : next);
    setPreview(null);
  }
  useEffect(() => {
    let current = true;
    setState(null);
    api<State>("/hand/state", hand)
      .then((s) => {
        if (current) {
          setState(s);
          setError("");
        }
      })
      .catch((e) => {
        if (current) setError(e.message);
      });
    return () => {
      current = false;
    };
  }, [hand]);
  const gridSpot: Spot = {
    game: "rank-hu-fifth-v1",
    boards: hand.boards.map((b) => b.slice(0, 3).map((c) => c[0])),
    dead: hand.dead.map((c) => c[0]),
    paid: state?.paid || [1, 1],
    ranges: [null, null],
    bet: hand.stakes.big_bet,
    bet_cap: hand.stakes.bet_cap,
  };
  async function propagate() {
    const requested = revision.current;
    setBusy(true);
    setError("");
    try {
      const next = await api<Propagation>("/hand/propagate", hand);
      if (requested === revision.current) setPreview(next);
    } catch (e) {
      setError((e as Error).message);
    } finally {
      setBusy(false);
    }
  }
  return (
    <div aria-label="Hand entry">
      <section className="panel">
        <h2>Enter a heads-up hand from third street</h2>
        <p className="callout">
          Early ranges and action filters are your assumptions. Fifth through
          seventh street are solved with full chance and measured best
          responses. No early-street or full-hand GTO claim.
        </p>
        <p className="subtle">
          Use suited cards, e.g. Ks or 2d. Door suits break bring-in ties.
          Changing stakes or cards clears the action line.
        </p>
        <div className="row wrap">
          {(
            ["ante", "bring_in", "small_bet", "big_bet", "bet_cap"] as const
          ).map((key) => (
            <label key={key}>
              {
                {
                  ante: "Ante",
                  bring_in: "Bring-in",
                  small_bet: "Small bet",
                  big_bet: "Big bet",
                  bet_cap: "Bet cap",
                }[key]
              }
              <input
                aria-label={`Hand ${key}`}
                type="number"
                min={key === "ante" ? 0 : 1}
                max={key === "bet_cap" ? 4 : 1000000}
                value={hand.stakes[key]}
                onChange={(e) =>
                  change(
                    {
                      ...hand,
                      stakes: { ...hand.stakes, [key]: Number(e.target.value) },
                    },
                    true,
                  )
                }
              />
            </label>
          ))}
        </div>
        {[0, 1].map((seat) => (
          <div className="row wrap" key={seat}>
            {hand.boards[seat].map((card, i) => (
              <label key={i}>
                Seat {seat + 1}{" "}
                {["door", "fourth", "fifth", "sixth (optional)"][i]}
                <input
                  aria-label={`Hand seat ${seat + 1} ${["door", "fourth", "fifth", "sixth"][i]}`}
                  value={card}
                  maxLength={3}
                  onChange={(e) =>
                    change(
                      {
                        ...hand,
                        boards: hand.boards.map((b, p) =>
                          p === seat
                            ? b.map((c, j) =>
                                j === i ? cardText(e.target.value) : c,
                              )
                            : b,
                        ),
                      },
                      true,
                    )
                  }
                />
              </label>
            ))}
          </div>
        ))}
        <label>
          Known dead cards (space-separated)
          <input
            aria-label="Hand dead cards"
            value={deadText}
            onChange={(e) => {
              setDeadText(e.target.value);
              change(
                {
                  ...hand,
                  dead: e.target.value
                    .split(/[\s,;]+/)
                    .filter(Boolean)
                    .map(cardText),
                },
                true,
              );
            }}
          />
        </label>
        <p className="subtle">
          This is a two-player pot: contributions include these two players
          only. Other players’ exposed cards can be marked dead; their
          contributions are not inferred.
        </p>
      </section>
      <section className="panel">
        <h2>Starting-range assumptions</h2>
        <p className="subtle">
          Three-card low means three distinct ranks at or below the ceiling,
          including the door. Card removal uses all known cards.
        </p>
        {[0, 1].map((seat) => {
          const start = hand.starting_ranges[seat];
          const update = (s: Start) =>
            change({
              ...hand,
              starting_ranges: hand.starting_ranges.map((v, i) =>
                i === seat ? s : v,
              ),
            });
          return (
            <div key={seat}>
              <div className="row wrap">
                <label>
                  Seat {seat + 1} starts with
                  <select
                    aria-label={`Hand seat ${seat + 1} starting rule`}
                    value={start.rule}
                    onChange={(e) =>
                      update({
                        ...start,
                        rule: e.target.value as Start["rule"],
                      })
                    }
                  >
                    <option value="any">Any holding</option>
                    <option value="three_card_low">Three-card low</option>
                    <option value="custom">Custom grid</option>
                  </select>
                </label>
                {start.rule === "three_card_low" && (
                  <label>
                    Ceiling
                    <select
                      aria-label={`Hand seat ${seat + 1} starting ceiling`}
                      value={start.ceiling}
                      onChange={(e) =>
                        update({ ...start, ceiling: Number(e.target.value) })
                      }
                    >
                      {ceilings.map((n) => (
                        <option key={n} value={n}>
                          {lowName(n)} or better
                        </option>
                      ))}
                    </select>
                  </label>
                )}
              </div>
              {start.rule === "custom" && (
                <RangeEditor
                  seat={seat}
                  range={start.holdings}
                  spot={gridSpot}
                  onChange={(r) =>
                    update({
                      ...start,
                      holdings:
                        r === null
                          ? "A23456789TJQK".split("").flatMap((a, i) =>
                              "A23456789TJQK"
                                .slice(i)
                                .split("")
                                .map((b) => ({ ranks: [a, b], weight: 1 })),
                            )
                          : r,
                    })
                  }
                />
              )}
            </div>
          );
        })}
      </section>
      <section className="panel">
        <h2>Action line through the review decision</h2>
        <p className="subtle">
          Only legal actions are offered. Filters apply to the acting player
          using cards visible at that action. A fourth-street four-card low
          requires four distinct ranks at or below the ceiling.
        </p>
        {hand.actions.map((selection, i) => {
          const event = state?.events[i];
          const f = selection.filter;
          const update = (filter: Filter) =>
            change({
              ...hand,
              actions: hand.actions.map((a, j) =>
                j === i ? { ...a, filter } : a,
              ),
            });
          return (
            <div className="hand-action" key={i}>
              <strong>
                {i + 1}.{" "}
                {event
                  ? `Street ${event.street} · Seat ${event.actor + 1} · `
                  : ""}
                {selection.action.replaceAll("_", " ")}
              </strong>
              <div className="row wrap">
                <label>
                  Holding filter
                  <select
                    aria-label={`Action ${i + 1} filter`}
                    value={f.rule}
                    onChange={(e) =>
                      update({ ...f, rule: e.target.value as Rule })
                    }
                  >
                    <option value="anything">Anything</option>
                    <option value="three_card_low">
                      Three distinct low ranks
                    </option>
                    <option
                      value="four_card_low"
                      disabled={event?.street === 3}
                    >
                      Four distinct low ranks
                    </option>
                  </select>
                </label>
                {f.rule !== "anything" && (
                  <label>
                    Ceiling
                    <select
                      aria-label={`Action ${i + 1} ceiling`}
                      value={f.ceiling}
                      onChange={(e) =>
                        update({ ...f, ceiling: Number(e.target.value) })
                      }
                    >
                      {ceilings.map((n) => (
                        <option key={n} value={n}>
                          {lowName(n)} or better
                        </option>
                      ))}
                    </select>
                  </label>
                )}
                <label>
                  Keep probability{f.rule === "anything" ? "" : " if matched"}
                  <input
                    aria-label={`Action ${i + 1} keep probability`}
                    type="number"
                    min={0}
                    max={1}
                    step={0.05}
                    value={f.keep}
                    onChange={(e) =>
                      update({ ...f, keep: Number(e.target.value) })
                    }
                  />
                </label>
                {f.rule !== "anything" && (
                  <label>
                    Otherwise keep
                    <input
                      aria-label={`Action ${i + 1} otherwise probability`}
                      type="number"
                      min={0}
                      max={1}
                      step={0.05}
                      value={f.otherwise}
                      onChange={(e) =>
                        update({ ...f, otherwise: Number(e.target.value) })
                      }
                    />
                  </label>
                )}
              </div>
            </div>
          );
        })}
        <div className="row wrap">
          {state && !state.terminal && (
            <span>
              Street {state.street} · Seat {state.actor + 1} to act:
            </span>
          )}
          {state?.actions.map((action) => (
            <button
              key={action}
              onClick={() =>
                change({
                  ...hand,
                  actions: [...hand.actions, { action, filter: { ...all } }],
                })
              }
            >
              {action.replaceAll("_", " ")}
            </button>
          ))}
          {hand.actions.length > 0 && (
            <button
              onClick={() =>
                change({ ...hand, actions: hand.actions.slice(0, -1) })
              }
            >
              Undo last action
            </button>
          )}
        </div>
        {state && (
          <p>
            Committed: Seat 1 = {state.paid[0]}, Seat 2 = {state.paid[1]}. Pot:{" "}
            {state.paid.reduce((a, b) => a + b, 0)} chips.
          </p>
        )}
        {state?.terminal && (
          <p className="callout">
            The hand ended in a fold. Undo the fold to build a fifth-street
            spot.
          </p>
        )}
        {state?.ready && (
          <p className="callout">
            Ready to review street {state.street}; contributions include any
            outstanding bets.
          </p>
        )}
        {error && (
          <p className="error" role="alert">
            {error}
          </p>
        )}
        <button
          className="primary"
          disabled={!state?.ready || busy}
          onClick={propagate}
        >
          Generate{" "}
          {state?.street === 6
            ? "sixth"
            : state?.street === 7
              ? "seventh"
              : "fifth"}
          -street ranges
        </button>
      </section>
      {preview && (
        <section className="panel">
          <h2>Assumption-based ranges</h2>
          <p>
            Review pot: {preview.spot.paid.reduce((a, b) => a + b, 0)} chips.{" "}
            {preview.spot.ranges
              .map((r, i) => `Seat ${i + 1}: ${r?.length} holdings`)
              .join(" · ")}
            .
          </p>
          <p className="subtle">
            Combination counts are applied once. Use this spot to inspect and
            edit the propagated ranges in the existing grid, then solve on the
            Mac or download a node job.
          </p>
          <button className="primary" onClick={() => onUse(preview.spot)}>
            Use{" "}
            {preview.spot.game === "rank-hu-sixth-v1"
              ? "sixth"
              : preview.spot.game === "rank-hu-seventh-v1"
                ? "seventh"
                : "fifth"}
            -street spot
          </button>
        </section>
      )}
    </div>
  );
}
