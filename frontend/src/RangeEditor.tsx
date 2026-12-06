import { useMemo, useState } from "react";
import { Holding, Range, RANKS, Spot, ways } from "./types";

export default function RangeEditor({
  seat,
  range,
  spot,
  onChange,
}: {
  seat: number;
  range: Range;
  spot: Spot;
  onChange: (r: Range) => void;
}) {
  const pairs = useMemo(
    () => RANKS.flatMap((a, i) => RANKS.slice(i).map((b) => a + b)),
    [],
  );
  const weights = Object.fromEntries(
    pairs.map((key) => [
      key,
      range === null
        ? 1
        : range.find((h) => h.ranks.join("") === key)?.weight || 0,
    ]),
  );
  const [brush, setBrush] = useState(1),
    [selected, setSelected] = useState("A2"),
    [text, setText] = useState(""),
    [error, setError] = useState("");
  const available = pairs.filter((p) => ways(p.split(""), spot) > 0);
  const selectedPairs = available.filter((p) => weights[p] > 0);
  const rows = (w: Record<string, number>): Holding[] =>
    pairs
      .filter((p) => w[p] > 0)
      .map((p) => ({ ranks: p.split(""), weight: w[p] }));
  function applyText() {
    try {
      const next: Record<string, number> = {};
      for (const line of text
        .split(/[\n,]+/)
        .map((s) => s.trim())
        .filter(Boolean)) {
        const match = line
          .toUpperCase()
          .match(/^([A23456789TJQK]{2})\s*[:= ]\s*(.+)$/);
        if (!match)
          throw new Error("Use one holding and weight per line: A2: 1");
        const pair = match[1]
          .split("")
          .sort((a, b) => RANKS.indexOf(a) - RANKS.indexOf(b))
          .join("");
        const weight = Number(match[2]);
        if (pair in next) throw new Error(`Duplicate holding ${pair}`);
        if (
          !Number.isFinite(weight) ||
          weight < 0 ||
          weight > 1e12 ||
          (weight > 0 && weight < 1e-12)
        )
          throw new Error("Weights must be zero, or between 1e-12 and 1e12");
        next[pair] = weight;
      }
      onChange(rows(next));
      setError("");
    } catch (e) {
      setError((e as Error).message);
    }
  }
  return (
    <section className="range-panel">
      <div className="row between">
        <h3>Seat {seat + 1} · hidden two-card range</h3>
        <span className="subtle">
          {selectedPairs.length} / {available.length} holdings
        </span>
      </div>
      <div className="row wrap">
        <button type="button" onClick={() => onChange(null)}>
          All available
        </button>
        <button
          type="button"
          onClick={() =>
            onChange(
              rows(
                Object.fromEntries(
                  pairs.map((p) => [
                    p,
                    Number(
                      p[0] !== p[1] &&
                        RANKS.indexOf(p[0]) < 5 &&
                        RANKS.indexOf(p[1]) < 5,
                    ),
                  ]),
                ),
              ),
            )
          }
        >
          Two wheel ranks
        </button>
        <button
          type="button"
          onClick={() =>
            onChange(
              rows(
                Object.fromEntries(
                  pairs.map((p) => [
                    p,
                    Number(
                      p[0] !== p[1] &&
                        RANKS.indexOf(p[0]) < 8 &&
                        RANKS.indexOf(p[1]) < 8,
                    ),
                  ]),
                ),
              ),
            )
          }
        >
          Two low ranks
        </button>
        <button type="button" onClick={() => onChange([])}>
          Clear
        </button>
      </div>
      <div className="row range-brush">
        <label>
          Paint weight{" "}
          <input
            aria-label={`Seat ${seat + 1} paint weight`}
            type="number"
            min="0"
            step="0.1"
            value={brush}
            onChange={(e) => setBrush(Number(e.target.value))}
          />
        </label>
        <span className="subtle">
          Click a cell to paint; click again to exclude.
        </span>
      </div>
      <div className="range-grid" aria-label={`Seat ${seat + 1} range grid`}>
        {RANKS.map((a, i) =>
          RANKS.map((b, j) =>
            j < i ? (
              <span key={a + b} className="empty-cell" />
            ) : (
              <button
                type="button"
                key={a + b}
                disabled={ways([a, b], spot) <= 0}
                aria-pressed={weights[a + b] > 0}
                className={weights[a + b] > 0 ? "included" : ""}
                title={`${a + b}: weight ${weights[a + b]}, ${Math.max(0, ways([a, b], spot))} physical combinations`}
                onClick={() => {
                  setSelected(a + b);
                  onChange(
                    rows({
                      ...weights,
                      [a + b]: weights[a + b] === brush ? 0 : brush,
                    }),
                  );
                }}
              >
                {a + b}
              </button>
            ),
          ),
        )}
      </div>
      <div className="row">
        <label>
          {selected} weight{" "}
          <input
            aria-label={`Seat ${seat + 1} selected weight`}
            type="number"
            min="0"
            step="0.05"
            value={weights[selected]}
            onChange={(e) =>
              onChange(rows({ ...weights, [selected]: Number(e.target.value) }))
            }
          />
        </label>
        <span className="subtle">
          Select a cell, then set an exact relative weight.
        </span>
      </div>
      <details>
        <summary>Weighted text editor</summary>
        <p className="subtle">
          Weights multiply each physical combination. Public/dead cards remove
          impossible holdings automatically.
        </p>
        <button
          type="button"
          onClick={() =>
            setText(selectedPairs.map((p) => `${p}: ${weights[p]}`).join("\n"))
          }
        >
          Load current range into text
        </button>
        <textarea
          aria-label={`Seat ${seat + 1} range text`}
          value={text}
          placeholder={"A2: 1\nA3: 0.5\n22: 0.1"}
          onChange={(e) => setText(e.target.value)}
          rows={6}
        />
        <button type="button" onClick={applyText}>
          Apply text range
        </button>
        {error && <p className="error">{error}</p>}
      </details>
    </section>
  );
}
