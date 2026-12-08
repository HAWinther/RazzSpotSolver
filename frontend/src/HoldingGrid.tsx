import { useState } from "react";
import { actionLabel, RANKS, StrategyRow } from "./types";
const colors: Record<string, string> = {
  fold: "#a64f59",
  call: "#467db8",
  check: "#467db8",
  bet: "#328d68",
  raise: "#328d68",
};
export default function HoldingGrid({
  rows,
  actions,
}: {
  rows: StrategyRow[];
  actions: string[];
}) {
  const [selected, setSelected] = useState("");
  const groups = new Map<string, StrategyRow[]>();
  for (const row of rows) {
    const key = [...row.holding]
      .sort((a, b) => RANKS.indexOf(a) - RANKS.indexOf(b))
      .join("");
    groups.set(key, [...(groups.get(key) || []), row]);
  }
  function cell(key: string) {
    const entries = groups.get(key) || [];
    const mass = entries.reduce((s, r) => s + (r.range_probability ?? 0), 0);
    const probabilities = actions.map((_, a) =>
      mass > 0
        ? entries.reduce(
            (s, r) => s + (r.range_probability ?? 0) * r.probabilities[a],
            0,
          ) / mass
        : 0,
    );
    const covered = entries.every(
      (r) => !(r.range_probability! > 0) || r.covered,
    );
    const description = !entries.length
      ? "Outside range"
      : mass <= 0
        ? "Zero reach: frequencies undefined"
        : probabilities
            .map(
              (p, i) => `${actionLabel(actions[i])} ${(100 * p).toFixed(1)}%`,
            )
            .join(" · ") + (covered ? "" : " · Some hands unvisited");
    let offset = 0;
    const stops = probabilities.map((p, i) => {
      const start = offset;
      offset += p * 100;
      return `${colors[actions[i]] || "#7964a5"} ${start}% ${offset}%`;
    });
    return {
      entries,
      description,
      mass,
      background:
        mass > 0 ? `linear-gradient(to right, ${stops.join(",")})` : "#26343e",
    };
  }
  return (
    <section
      className="holding-map"
      aria-label="Private holding frequency grid"
    >
      <div className="holding-legend">
        {actions.map((a) => (
          <span key={a}>
            <i style={{ background: colors[a] || "#7964a5" }} />
            {actionLabel(a)}
          </span>
        ))}
        <span>
          <i style={{ background: "#26343e" }} />
          Outside range / zero reach
        </span>
      </div>
      <div className="table-scroll">
        <div className="holding-triangle">
          {RANKS.map((r, i) => (
            <span
              className="holding-axis"
              style={{ gridColumn: i + 2, gridRow: 1 }}
              key={`col${r}`}
            >
              {r}
            </span>
          ))}
          {RANKS.map((r, i) => (
            <span
              className="holding-axis"
              style={{ gridColumn: 1, gridRow: i + 2 }}
              key={`row${r}`}
            >
              {r}
            </span>
          ))}
          {RANKS.flatMap((r, i) =>
            RANKS.slice(i).map((s, j) => {
              const key = r + s;
              const c = cell(key);
              return (
                <button
                  key={key}
                  data-holding={key}
                  aria-pressed={selected === key}
                  aria-label={`${key}: ${c.description}`}
                  title={`${key}: ${c.description}`}
                  disabled={!c.entries.length}
                  onClick={() => setSelected(key)}
                  style={{
                    gridColumn: i + j + 2,
                    gridRow: i + 2,
                    background: c.background,
                  }}
                >
                  {key}
                </button>
              );
            }),
          )}
        </div>
      </div>
      <p className="subtle">
        Each cell’s coloured widths show its action mix, weighted by reach at
        this node. On seventh street, all private seventh ranks are combined
        unless filtered above. Grey cells have no defined reached mix. Select a
        holding for exact percentages.
      </p>
      {selected && (
        <p role="status">
          <strong>{selected}</strong> · {cell(selected).description}
        </p>
      )}
    </section>
  );
}
