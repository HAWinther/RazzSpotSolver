import { useEffect, useState } from "react";
import { api, effectiveSpot, rootStreet, Spot } from "./types";

type Root = {
  state: { actor: number; actions: string[]; round: number[] };
  spot: Spot;
};
export default function RootEntry({
  spot,
  locked,
  onChange,
}: {
  spot: Spot;
  locked: boolean;
  onChange: (s: Spot) => void;
}) {
  const [data, setData] = useState<Root | null>(null),
    [error, setError] = useState("");
  useEffect(() => {
    let live = true;
    setData(null);
    api<Root>("/spot/root-state", { spot: effectiveSpot(spot) })
      .then((d) => {
        if (live) {
          setData(d);
          setError("");
        }
      })
      .catch((e) => {
        if (live) setError(e.message);
      });
    return () => {
      live = false;
    };
  }, [spot]);
  async function apply(action?: string, reset = false) {
    try {
      const next = await api<Root>("/spot/root-state", {
        spot: effectiveSpot(spot),
        action,
        reset,
      });
      onChange(next.spot);
      setError("");
    } catch (e) {
      setError((e as Error).message);
    }
  }
  return (
    <section>
      <label>
        Review street
        <select
          aria-label="Review street"
          disabled={locked}
          value={rootStreet(spot)}
          onChange={(e) => {
            const street = Number(e.target.value);
            onChange({
              ...spot,
              game:
                street === 5
                  ? "rank-hu-fifth-v1"
                  : street === 6
                    ? "rank-hu-sixth-v1"
                    : "rank-hu-seventh-v1",
              boards: spot.boards.map((b, p) =>
                street === 5
                  ? b.slice(0, 3)
                  : [...b.slice(0, 3), b[3] || (p ? "Q" : "J")],
              ),
              ranges: [null, null],
              root_actions: [],
            });
          }}
        >
          <option value={5}>Fifth street</option>
          <option value={6}>Sixth street</option>
          <option value={7}>Seventh street</option>
        </select>
      </label>
      {!locked && (
        <p className="subtle">
          Changing street resets ranges and the root prefix. To start facing a
          bet/raise, enter street-start contributions, then add the preceding
          actions here; their chips are added automatically.
        </p>
      )}
      {data && (
        <p>
          Seat {data.state.actor + 1} to act · legal actions:{" "}
          {data.state.actions.join(", ")}.
        </p>
      )}
      {!locked && data && (
        <div className="row wrap">
          {data.state.actions
            .filter(
              (a) =>
                a === "bet" ||
                a === "raise" ||
                (a === "check" && !spot.root_actions?.length),
            )
            .map((a) => (
              <button key={a} onClick={() => apply(a)}>
                Root: {a}
              </button>
            ))}
          {!!spot.root_actions?.length && (
            <button onClick={() => apply(undefined, true)}>
              Reset root actions
            </button>
          )}
        </div>
      )}
      {error && <p className="error">{error}</p>}
    </section>
  );
}
