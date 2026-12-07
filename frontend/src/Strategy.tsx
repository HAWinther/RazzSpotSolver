import { useEffect, useState } from "react";
import {
  actionLabel,
  api,
  Browse,
  Job,
  RANKS,
  qualityText,
  rootStreet,
} from "./types";

export default function Strategy({ job }: { job: Job }) {
  const [history, setHistory] = useState(""),
    [sixth, setSixth] = useState<string[] | null>(null),
    [draw, setDraw] = useState(["A", "2"]),
    [seventh, setSeventh] = useState("");
  const [data, setData] = useState<Browse | null>(null),
    [error, setError] = useState(""),
    [busy, setBusy] = useState(false);
  useEffect(() => {
    let live = true;
    setBusy(true);
    setError("");
    api<Browse>(`/jobs/${job.id}/browse`, {
      history,
      sixth,
      seventh: seventh || null,
    })
      .then((d) => {
        if (live) setData(d);
      })
      .catch((e) => {
        if (live) setError(e.message);
      })
      .finally(() => {
        if (live) setBusy(false);
      });
    return () => {
      live = false;
    };
  }, [job.id, history, sixth, seventh]);
  return (
    <section className="panel">
      <div className="row between">
        <div>
          <h2>{job.title}</h2>
          <p className="subtle">
            Saved played policy · {qualityText(job.result?.quality)}
          </p>
          {job.range_note && <p className="subtle">{job.range_note}</p>}
        </div>
        <button
          onClick={() => {
            setHistory("");
            setSixth(null);
            setSeventh("");
          }}
        >
          Back to start
        </button>
      </div>
      {busy && <p role="status">Loading and checking the saved strategy…</p>}
      {error && (
        <p className="error" role="alert">
          {error}
        </p>
      )}
      {data && !busy && !error && (
        <>
          <div className="history">
            {history || `Start of review on street ${rootStreet(job.spot)}`}
            {sixth && ` · Sixth draw: ${sixth.join(" / ")}`}
          </div>
          {data.needs_sixth ? (
            <div className="callout">
              <h3>Select the public sixth-street draw</h3>
              <p>
                Both upcards become visible before the next betting decision.
              </p>
              <div className="row">
                {[0, 1].map((p) => (
                  <label key={p}>
                    Seat {p + 1}
                    <select
                      aria-label={`Seat ${p + 1} sixth rank`}
                      value={draw[p]}
                      onChange={(e) =>
                        setDraw(
                          draw.map((v, i) => (i === p ? e.target.value : v)),
                        )
                      }
                    >
                      {RANKS.map((r) => (
                        <option key={r}>{r}</option>
                      ))}
                    </select>
                  </label>
                ))}
                <button className="primary" onClick={() => setSixth(draw)}>
                  Apply sixth draw
                </button>
              </div>
            </div>
          ) : data.terminal ? (
            <h3>This betting line ends the hand.</h3>
          ) : (
            <>
              <div className="row between">
                <h3>
                  Street {data.street} · Seat {data.actor + 1} to act
                </h3>
                {data.street === 7 && (
                  <label>
                    Acting player’s private seventh card{" "}
                    <select
                      value={seventh}
                      onChange={(e) => setSeventh(e.target.value)}
                    >
                      <option value="">All ranks</option>
                      {RANKS.map((r) => (
                        <option key={r}>{r}</option>
                      ))}
                    </select>
                  </label>
                )}
              </div>
              <div className="row wrap">
                {data.actions.map((a) => (
                  <button
                    key={a}
                    onClick={() => {
                      setHistory(
                        history + `${data.street}:${data.actor}:${a};`,
                      );
                      setSeventh("");
                    }}
                  >
                    {actionLabel(a)} →
                  </button>
                ))}
              </div>
              <p className="subtle">
                Average action frequencies by private holding. Unreached rows
                and off-path choices are not independent equilibrium guarantees.
              </p>
              <div className="table-scroll">
                <table>
                  <thead>
                    <tr>
                      <th scope="col">Hidden holding</th>
                      {data.street === 7 && (
                        <th scope="col">Private seventh</th>
                      )}
                      {data.actions.map((a) => (
                        <th scope="col" key={a}>
                          {actionLabel(a)}
                        </th>
                      ))}
                      <th scope="col">Coverage</th>
                    </tr>
                  </thead>
                  <tbody>
                    {data.rows.map((r, i) => (
                      <tr key={i}>
                        <th scope="row">{r.holding.join("")}</th>
                        {data.street === 7 && <td>{r.seventh}</td>}
                        {r.probabilities.map((p, k) => (
                          <td key={k}>
                            <div className="bar">
                              <span style={{ width: `${p * 100}%` }} />
                            </div>
                            {(p * 100).toFixed(1)}%
                          </td>
                        ))}
                        <td>{r.covered ? "Visited" : "Unreached"}</td>
                      </tr>
                    ))}
                  </tbody>
                </table>
              </div>
            </>
          )}
        </>
      )}
    </section>
  );
}
