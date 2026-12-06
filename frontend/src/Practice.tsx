import { useState } from "react";
import { actionLabel, api, Advice, Job, Session } from "./types";
export default function Practice({ job }: { job: Job }) {
  const [session, setSession] = useState<Session | null>(null),
    [hero, setHero] = useState(0),
    [hint, setHint] = useState<Advice | null>(null),
    [busy, setBusy] = useState(false),
    [error, setError] = useState("");
  async function act(action?: string) {
    setBusy(true);
    setError("");
    try {
      setHint(null);
      setSession(
        action && session
          ? await api<Session>(`/sessions/${session.id}/action`, {
              action,
              revision: session.revision,
            })
          : await api<Session>("/sessions", { job_id: job.id, hero }),
      );
    } catch (e) {
      setError((e as Error).message);
    } finally {
      setBusy(false);
    }
  }
  async function advice() {
    if (!session) return;
    setBusy(true);
    try {
      setHint(await api<Advice>(`/sessions/${session.id}/advice`, {}));
    } catch (e) {
      setError((e as Error).message);
    } finally {
      setBusy(false);
    }
  }
  const feedback = hint || session?.last_feedback;
  return (
    <section className="panel">
      <h2>Practise · {job.title}</h2>
      <p className="subtle">
        The opponent follows the saved strategy. Hidden cards and future draws
        stay concealed.
      </p>
      <div className="row">
        <label>
          Your seat
          <select
            value={hero}
            onChange={(e) => setHero(Number(e.target.value))}
          >
            <option value={0}>Seat 1</option>
            <option value={1}>Seat 2</option>
          </select>
        </label>
        <button className="primary" disabled={busy} onClick={() => act()}>
          New hand
        </button>
      </div>
      {error && (
        <p role="alert" className="error">
          {error}
        </p>
      )}
      {busy && <p role="status">Evaluating the saved policy…</p>}
      {session && (
        <>
          <h3>
            {session.view.terminal
              ? "Hand finished"
              : `Street ${session.view.street}`}{" "}
            · Pot {session.view.pot}
          </h3>
          {session.view.seats.map((s, i) => (
            <div className="seat" key={i}>
              <strong>
                Seat {i + 1}
                {i === session.view.hero ? " · You" : ""}
                {s.folded ? " · Folded" : ""}
              </strong>
              <div className="cards">
                {s.cards.map((c, k) => (
                  <span className={c ? "card" : "card hidden"} key={k}>
                    {c || "?"}
                  </span>
                ))}
              </div>
            </div>
          ))}
          <div className="row wrap">
            {!session.view.terminal &&
              session.view.actions.map((a) => (
                <button
                  className="primary"
                  disabled={busy}
                  key={a}
                  onClick={() => act(a)}
                >
                  {actionLabel(a)}
                </button>
              ))}
            {!session.view.terminal && (
              <button disabled={busy} onClick={advice}>
                Show advice
              </button>
            )}
          </div>
          <p className="history">{session.view.history || "Start of hand"}</p>
        </>
      )}
      {feedback && (
        <div className="callout">
          <h3>
            {feedback.graded
              ? "Measured decision feedback"
              : "Analysis only · ungraded"}
          </h3>
          {feedback.chosen_action && (
            <p>Your action: {actionLabel(feedback.chosen_action)}</p>
          )}
          <div className="table-scroll">
            <table>
              <thead>
                <tr>
                  <th scope="col">Action</th>
                  <th scope="col">Frequency</th>
                  <th scope="col">EV (chips)</th>
                  <th scope="col">One-action loss</th>
                </tr>
              </thead>
              <tbody>
                {feedback.actions.map((a, i) => (
                  <tr key={a.action}>
                    <th scope="row">{actionLabel(a.action)}</th>
                    <td>
                      {(feedback.policy.probabilities[i] * 100).toFixed(1)}%
                    </td>
                    <td>{a.ev.toFixed(3)}</td>
                    <td>{a.estimated_loss.toFixed(3)}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
          <p className="subtle">{feedback.note}</p>
        </div>
      )}
    </section>
  );
}
