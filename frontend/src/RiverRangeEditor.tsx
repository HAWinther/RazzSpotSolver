import { useState } from "react";
import RangeEditor from "./RangeEditor";
import { Holding, Range, RANKS, Spot, ways } from "./types";

export default function RiverRangeEditor({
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
  const [seventh, setSeventh] = useState("A");
  const full = (): Holding[] =>
    RANKS.flatMap((a, i) =>
      RANKS.slice(i).flatMap((b) =>
        RANKS.filter((z) => ways([a, b], spot, z) > 0).map((z) => ({
          ranks: [a, b],
          seventh: z,
          weight: 1,
        })),
      ),
    );
  const available =
    4 -
      [...spot.boards.flat(), ...spot.dead].filter((r) => r === seventh)
        .length >
    0;
  const virtual = {
    ...spot,
    game: "rank-hu-sixth-v1",
    dead: [...spot.dead, seventh],
  };
  const selected =
    range === null
      ? null
      : range
          .filter((h) => h.seventh === seventh)
          .map(({ ranks, weight }) => ({ ranks, weight }));
  return (
    <section className="river-range">
      <h3>Seat {seat + 1} · seventh-street private range</h3>
      <p className="subtle">
        Each row specifies two hole ranks plus a private seventh rank. The
        opponent does not see this card. Grid counts are conditional on one
        physical card of the selected seventh rank.
      </p>
      <div className="row wrap">
        <label>
          Private seventh rank
          <select
            aria-label={`Seat ${seat + 1} private seventh range`}
            value={seventh}
            onChange={(e) => setSeventh(e.target.value)}
          >
            {RANKS.map((z) => (
              <option key={z}>{z}</option>
            ))}
          </select>
        </label>
        <button type="button" onClick={() => onChange(null)}>
          All seventh-street holdings
        </button>
        <button type="button" onClick={() => onChange([])}>
          Clear entire seventh-street range
        </button>
      </div>
      {available ? (
        <RangeEditor
          seat={seat}
          range={selected}
          spot={virtual}
          onChange={(next) => {
            const rest = (range === null ? full() : range).filter(
              (h) => h.seventh !== seventh,
            );
            const current =
              next === null
                ? full().filter((h) => h.seventh === seventh)
                : next.map((h) => ({ ...h, seventh }));
            onChange([...rest, ...current]);
          }}
        />
      ) : (
        <p className="subtle">
          That seventh rank is unavailable; select another rank.
        </p>
      )}
    </section>
  );
}
