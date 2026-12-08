import { useEffect, useState } from "react";
import HoldingGrid from "./HoldingGrid";
import PolicyLoadProgress from "./PolicyLoadProgress";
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
    [seventh, setSeventh] = useState(""),
    [evNode, setEvNode] = useState("");
  const [holdingDetails, setHoldingDetails] = useState(false);
  const [data, setData] = useState<Browse | null>(null),
    [error, setError] = useState(""),
    [busy, setBusy] = useState(false);
  const nodeKey = JSON.stringify([job.id, history, sixth, seventh]);
  const includeEvs = evNode === nodeKey;
  useEffect(() => {
    let live = true;
    setBusy(true);
    setError("");
    api<Browse>(`/jobs/${job.id}/browse`, {
      history,
      sixth,
      seventh: seventh || null,
      include_evs: includeEvs,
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
  }, [job.id, history, sixth, seventh, includeEvs]);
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
      {busy && (
        <PolicyLoadProgress
          jobId={job.id}
          view="strategy"
          activity={
            includeEvs
              ? "Computing class EVs against the saved strategy…"
              : "Loading and checking the saved strategy…"
          }
        />
      )}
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
                  Street {data.street} · Seat {data.actor + 1} (
                  {job.spot.boards[data.actor]
                    .concat(
                      rootStreet(job.spot) === 5 && data.street >= 6 && sixth
                        ? [sixth[data.actor]]
                        : [],
                    )
                    .join("")}
                  ) to act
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
              {data.summary && (
                <section
                  aria-label="Hand class summary"
                  className="class-summary"
                >
                  <div className="row between">
                    <h3>By hand class</h3>
                    <button
                      disabled={!data.summary.reachable || includeEvs}
                      onClick={() => setEvNode(nodeKey)}
                    >
                      {data.summary.evs_computed
                        ? "Class EVs computed"
                        : "Compute class EVs"}
                    </button>
                  </div>
                  <p className="subtle">
                    Weighted by the ranges that reach this node, with card
                    removal.{" "}
                    {seventh &&
                      `Conditioned on the acting player's ${seventh} seventh card.`}{" "}
                    EVs are net chips including committed contributions,
                    following the saved continuation.
                  </p>
                  <p className="subtle">
                    “Bricked” here means fewer than five distinct ranks, no
                    four-card draw to an 8-low or better (while a card remains),
                    and the latest card did not pair an existing rank. Made lows
                    and qualifying draws are classified first.
                  </p>
                  {!data.summary.reachable ? (
                    <p className="callout">
                      This view has zero reach under the saved strategy.
                      Frequencies and EVs are undefined.
                    </p>
                  ) : (
                    <div className="table-scroll">
                      <table aria-label="Strategy by hand class">
                        <thead>
                          <tr>
                            <th scope="col">Hand class</th>
                            <th scope="col">Range share</th>
                            {data.actions.map((a) => (
                              <th scope="col" key={a}>
                                {actionLabel(a)} · frequency / EV
                              </th>
                            ))}
                            <th scope="col">Played EV (chips)</th>
                          </tr>
                        </thead>
                        <tbody>
                          {data.summary.classes.map((group) => (
                            <tr key={group.id}>
                              <th scope="row">{group.label}</th>
                              <td>{(100 * group.frequency).toFixed(1)}%</td>
                              {data.actions.map((a, i) => (
                                <td key={a}>
                                  {group.action_frequencies
                                    ? `${(100 * group.action_frequencies[i]).toFixed(1)}%`
                                    : "—"}{" "}
                                  /{" "}
                                  {group.action_evs
                                    ? group.action_evs[i].toFixed(3)
                                    : "—"}
                                </td>
                              ))}
                              <td>
                                {group.policy_ev === null
                                  ? "—"
                                  : group.policy_ev.toFixed(3)}
                              </td>
                            </tr>
                          ))}
                        </tbody>
                        <tfoot>
                          <tr>
                            <th scope="row">Node total</th>
                            <td>100.0%</td>
                            {data.actions.map((a, i) => (
                              <td key={a}>
                                {data.summary?.action_frequencies
                                  ? `${(100 * data.summary.action_frequencies[i]).toFixed(1)}%`
                                  : "—"}{" "}
                                /{" "}
                                {data.summary?.action_evs
                                  ? data.summary.action_evs[i].toFixed(3)
                                  : "—"}
                              </td>
                            ))}
                            <td>
                              {data.summary.policy_ev === null
                                ? "—"
                                : data.summary.policy_ev.toFixed(3)}
                            </td>
                          </tr>
                        </tfoot>
                      </table>
                    </div>
                  )}
                  <details>
                    <summary>Class and EV definitions</summary>
                    <p className="subtle">
                      Groups are exclusive: made unpaired lows first (6 includes
                      wheels); then four distinct ranks to 6/7/8 while a card
                      remains; then paired last card, otherwise bricked. Paired
                      last card and bricked are residual groups. At seventh,
                      there are no draw classes. Each action EV asks what
                      happens if every hand in that class chooses that action,
                      then follows the saved policy. Played EV follows each
                      hand's own action mix. Large fifth-street EV calculations
                      can take time.
                    </p>
                  </details>
                </section>
              )}
              <p className="subtle">
                Average action frequencies by private holding. Unreached rows
                and off-path choices are not independent equilibrium guarantees.
              </p>
              <HoldingGrid
                key={nodeKey}
                rows={data.rows}
                actions={data.actions}
              />
              <details
                open={holdingDetails}
                onToggle={(event) =>
                  setHoldingDetails(event.currentTarget.open)
                }
              >
                <summary>Detailed holding frequencies</summary>
                <div className="table-scroll">
                  <table aria-label="Private holding strategy">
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
              </details>
            </>
          )}
        </>
      )}
    </section>
  );
}
