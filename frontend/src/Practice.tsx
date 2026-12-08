import { useState } from "react";
import {
  actionLabel,
  api,
  Advice,
  Job,
  rootStreet,
  Session,
  View,
} from "./types";
import PlayingCard from "./PlayingCard";
import { decisionReview } from "./practiceFeedback";
import "./Practice.css";
import PolicyLoadProgress from "./PolicyLoadProgress";

const streets: Record<number, string> = {
  5: "Fifth street",
  6: "Sixth street",
  7: "Seventh street",
};
const chips = (n: number) =>
  n.toLocaleString(undefined, { maximumFractionDigits: 2 });

function ChipStack() {
  return (
    <div className="pot-chips" aria-hidden="true">
      {[0, 1, 2].map((stack) => (
        <span className={`chip-stack stack-${stack}`} key={stack}>
          {[0, 1, 2].map((chip) => (
            <i key={chip} style={{ bottom: chip * 5 }} />
          ))}
        </span>
      ))}
    </div>
  );
}

function PlayerSeat({
  seat,
  hero,
  position,
  view,
  startingStreet,
}: {
  seat: number;
  hero: number;
  position: "hero" | "opponent";
  view: View | null;
  startingStreet: number;
}) {
  const player = view?.seats[seat];
  const active = Boolean(view && !view.terminal && view.actor === seat);
  const isHero = position === "hero";
  const cards =
    player?.cards || Array.from({ length: startingStreet }, () => null);
  return (
    <div
      className={`player-seat player-${position}${active ? " is-active" : ""}${player?.folded ? " is-folded" : ""}`}
      data-player={isHero ? "hero" : "opponent"}
    >
      <div className="player-nameplate">
        <div
          className={`player-avatar ${isHero ? "avatar-you" : "avatar-opponent"}`}
          aria-hidden="true"
        >
          <svg viewBox="0 0 32 32">
            <circle cx="16" cy="11" r="5" />
            <path d="M7 28V25C7 18 25 18 25 25V28" />
          </svg>
        </div>
        <div>
          <h3>
            Seat {seat + 1}
            {seat === hero ? " · You" : " · Opponent"}
          </h3>
          <span className="player-status">
            {player?.folded
              ? "Folded"
              : view?.terminal
                ? "Hand complete"
                : active
                  ? isHero
                    ? "Your turn"
                    : "To act"
                  : isHero
                    ? "Your seat"
                    : "Saved strategy"}
          </span>
        </div>
        {active && (
          <span className="turn-indicator" aria-label="Acting player" />
        )}
      </div>
      <div
        className="stud-cards"
        aria-label={isHero ? "Your cards" : "Opponent cards"}
      >
        {cards.map((card, i) => (
          <div
            className={`card-slot ${i === 2 || i === 6 ? "card-group-start" : ""} ${i < 2 || i === 6 ? "private-card" : "up-card"} ${i < 2 ? "hole-card" : ""}`}
            key={i}
          >
            <PlayingCard value={card} />
          </div>
        ))}
      </div>
      <div className="player-wager">
        {view && !view.terminal && player && player.round > 0 && (
          <div
            className="wager-stack"
            key={player.round}
            aria-label={isHero ? "Your wager" : "Opponent wager"}
          >
            <ChipStack />
            <span className="wager-amount">{chips(player.round)}</span>
          </div>
        )}
      </div>
    </div>
  );
}

function History({ view }: { view: View }) {
  const entries = view.history
    .split(";")
    .filter(Boolean)
    .map((event) => {
      const [street, actor, action] = event.split(":");
      return { street: Number(street), actor: Number(actor), action };
    });
  return (
    <details className="practice-history">
      <summary>
        Hand history <span>{entries.length} actions</span>
      </summary>
      <div className="history-actions">
        {entries.length ? (
          entries.map((e, i) => (
            <span key={i}>
              <b>{streets[e.street]}</b> ·{" "}
              {e.actor === view.hero ? "You" : "Opponent"}{" "}
              {actionLabel(e.action)}
            </span>
          ))
        ) : (
          <span>Start of this review spot</span>
        )}
      </div>
    </details>
  );
}

export default function Practice({ job }: { job: Job }) {
  const [session, setSession] = useState<Session | null>(null),
    [hero, setHero] = useState(0),
    [hint, setHint] = useState<Advice | null>(null),
    [busy, setBusy] = useState(false),
    [activity, setActivity] = useState("Loading saved strategy…"),
    [error, setError] = useState(""),
    [pendingWager, setPendingWager] = useState<{
      seat: number;
      round: number;
      pot: number;
    } | null>(null);
  async function act(action?: string) {
    setActivity(action ? "Applying your action…" : "Preparing your hand…");
    setBusy(true);
    setError("");
    try {
      setHint(null);
      let animation = Promise.resolve();
      if (action && session && ["bet", "raise", "call"].includes(action)) {
        const current = session.view;
        const own = current.seats[current.hero].round;
        const target =
          action === "bet"
            ? job.spot.bet
            : Math.max(...current.seats.map((s) => s.round)) +
              (action === "raise" ? job.spot.bet : 0);
        if (target > own) {
          setPendingWager({
            seat: current.hero,
            round: target,
            pot: current.pot + target - own,
          });
          if (!window.matchMedia("(prefers-reduced-motion: reduce)").matches)
            animation = new Promise<void>((resolve) =>
              window.setTimeout(resolve, 450),
            );
        }
      }
      const next =
        action && session
          ? await api<Session>(`/sessions/${session.id}/action`, {
              action,
              revision: session.revision,
            })
          : await api<Session>("/sessions", { job_id: job.id, hero });
      await animation;
      setSession(next);
    } catch (e) {
      setError((e as Error).message);
    } finally {
      setPendingWager(null);
      setBusy(false);
    }
  }
  async function advice() {
    if (!session) return;
    setActivity("Calculating advice…");
    setBusy(true);
    setError("");
    try {
      setHint(await api<Advice>(`/sessions/${session.id}/advice`, {}));
    } catch (e) {
      setError((e as Error).message);
    } finally {
      setBusy(false);
    }
  }
  const baseView = session?.view || null;
  const view =
    baseView && pendingWager
      ? {
          ...baseView,
          pot: pendingWager.pot,
          seats: baseView.seats.map((s) =>
            s.seat === pendingWager.seat
              ? { ...s, round: pendingWager.round }
              : s,
          ),
        }
      : baseView;
  const seatedHero = view?.hero ?? hero;
  const feedback = hint || session?.last_feedback;
  const review = feedback ? decisionReview(feedback) : null;
  const frontWagers =
    view && !view.terminal
      ? view.seats.reduce((sum, s) => sum + s.round, 0)
      : 0;
  const collectedPot = view ? view.pot - frontWagers : 0;
  return (
    <section className="practice-room" aria-label="Practice room">
      <div className="practice-toolbar">
        <div>
          <span className="eyebrow">THE PRACTICE ROOM</span>
          <h2>Take your seat.</h2>
          <p>{job.title}</p>
        </div>
        <div className="practice-deal-controls">
          <label>
            Your seat
            <select
              aria-label="Your seat"
              value={hero}
              disabled={busy}
              onChange={(e) => setHero(Number(e.target.value))}
            >
              <option value={0}>Seat 1</option>
              <option value={1}>Seat 2</option>
            </select>
          </label>
          <button
            className="primary deal-button"
            disabled={busy}
            onClick={() => act()}
          >
            New hand <span aria-hidden="true">↗</span>
          </button>
        </div>
      </div>
      {busy && <PolicyLoadProgress jobId={job.id} activity={activity} />}
      {error && (
        <p role="alert" className="error">
          {error}
        </p>
      )}
      <div
        className="poker-stage"
        aria-label="Heads-up poker table"
        aria-busy={busy}
      >
        <div className="poker-felt" aria-hidden="true">
          <div className="felt-wordmark">
            RAZZ<span>HEADS-UP</span>
          </div>
        </div>
        <PlayerSeat
          seat={1 - seatedHero}
          hero={seatedHero}
          position="opponent"
          view={view}
          startingStreet={rootStreet(job.spot)}
        />
        <div className="table-centre">
          <span className="street-badge">
            {view?.terminal
              ? "Hand finished"
              : streets[view?.street ?? rootStreet(job.spot)]}
          </span>
          <ChipStack />
          <div className="pot-display">
            <span>Pot</span>
            <strong>{view ? chips(collectedPot) : "—"}</strong>
            <small>chips</small>
          </div>
          <span className="pot-total">
            {frontWagers > 0 && view
              ? `${chips(view.pot)} total including wagers`
              : ""}
          </span>
          <p className="table-message" role="status">
            {busy
              ? "Reading the saved strategy…"
              : !view
                ? "Deal a hand to get started"
                : view.terminal
                  ? "Ready for the next hand?"
                  : view.actor === view.hero
                    ? "Your move"
                    : "Opponent to act"}
          </p>
        </div>
        <PlayerSeat
          seat={seatedHero}
          hero={seatedHero}
          position="hero"
          view={view}
          startingStreet={rootStreet(job.spot)}
        />
      </div>
      <div className="practice-action-bar">
        {!busy && feedback && review?.chosen && (
          <div
            className={`decision-banner verdict-${review.status}`}
            role="status"
            aria-label="Last decision feedback"
          >
            <div>
              <strong>
                {review.status === "mistake"
                  ? `Mistake · ${actionLabel(review.chosen.action)}`
                  : review.status === "within_tolerance"
                    ? "Within solution tolerance"
                    : "Ungraded comparison"}
              </strong>
              <span>
                {review.canGrade
                  ? `Measured loss: ${review.chosen.estimated_loss.toFixed(3)} chips`
                  : "This solve is not accurate enough to label this decision right or wrong."}
              </span>
            </div>
            <div className="preferred-options">
              <small>
                {review.status === "mistake"
                  ? "Better options"
                  : "Best measured options"}
              </small>
              {review.preferred.map((a) => (
                <span key={a.action}>
                  {actionLabel(a.action)}{" "}
                  <b>{(100 * review.frequency(a.action)).toFixed(1)}%</b>
                </span>
              ))}
            </div>
          </div>
        )}
        <div className="table-caption">
          <span className="live-dot" />
          {view?.terminal ? "Hand complete" : "Heads-up Razz"}
          <small>Your private cards stay yours.</small>
        </div>
        <div className="practice-actions">
          {view &&
            !view.terminal &&
            view.actions.map((action) => (
              <button
                className={`poker-action action-${action}`}
                disabled={busy}
                key={action}
                onClick={() => act(action)}
              >
                {actionLabel(action)}
              </button>
            ))}
          {view && !view.terminal && (
            <button className="advice-button" disabled={busy} onClick={advice}>
              <span aria-hidden="true">◇</span> Show advice
            </button>
          )}
          {!view && (
            <span className="practice-prompt">
              Choose a seat, then deal a hand.
            </span>
          )}
        </div>
      </div>
      {feedback && (
        <div className="practice-feedback panel">
          <div className="row between">
            <div>
              <span className="eyebrow">DECISION REVIEW</span>
              <h3>
                {feedback.graded
                  ? "Measured decision feedback"
                  : "Analysis only · ungraded"}
              </h3>
            </div>
            {feedback.chosen_action && (
              <span className="feedback-action">
                You chose {actionLabel(feedback.chosen_action)}
              </span>
            )}
          </div>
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
                {feedback.actions.map((a) => (
                  <tr
                    key={a.action}
                    className={`${feedback.chosen_action === a.action ? "chosen-option" : ""} ${review?.preferred.some((option) => option.action === a.action) ? "preferred-option" : ""}`}
                  >
                    <th scope="row">
                      {actionLabel(a.action)}
                      {review?.preferred.some(
                        (option) => option.action === a.action,
                      ) && (
                        <small className="option-label">
                          {review.canGrade
                            ? "Within tolerance"
                            : "Highest measured EV"}
                        </small>
                      )}
                    </th>
                    <td>
                      {((review?.frequency(a.action) ?? 0) * 100).toFixed(1)}%
                    </td>
                    <td>{a.ev.toFixed(3)}</td>
                    <td>{a.estimated_loss.toFixed(3)}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
          {review?.canGrade && (
            <p className="subtle">
              Decision tolerance: {review.tolerance.toFixed(3)} chips. Mixed
              options within this bound are not marked as mistakes. Comparisons
              use this saved conditional solution.
            </p>
          )}
          <p className="subtle">{feedback.note}</p>
        </div>
      )}
      {view && <History view={view} />}
    </section>
  );
}
