import { useEffect, useState } from "react";
import { Advice, actionLabel } from "./types";
import { decisionReview } from "./practiceFeedback";
type Entry = {
  key: string;
  action: string;
  status: string;
  ev: number;
  loss: number;
};
type Score = {
  correct: number;
  mistakes: number;
  ungraded: number;
  gradedLoss: number;
  allLoss: number;
  entries: Entry[];
};
const empty = (): Score => ({
  correct: 0,
  mistakes: 0,
  ungraded: 0,
  gradedLoss: 0,
  allLoss: 0,
  entries: [],
});
function restore(key: string): Score {
  try {
    const s = JSON.parse(sessionStorage.getItem(key) || "null");
    if (
      s &&
      [s.correct, s.mistakes, s.ungraded, s.gradedLoss, s.allLoss].every(
        (n) => Number.isFinite(n) && n >= 0,
      ) &&
      Array.isArray(s.entries)
    )
      return s;
  } catch {
    /* Session storage is optional. */
  }
  return empty();
}
export function usePracticeScore(jobId: string) {
  const key = `razz.practice.score.v1:${jobId}`;
  const [score, setScore] = useState<Score>(() => restore(key));
  useEffect(() => {
    try {
      sessionStorage.setItem(key, JSON.stringify(score));
    } catch {}
  }, [key, score]);
  function record(feedback: Advice, actionKey: string) {
    const review = decisionReview(feedback);
    if (!review.chosen) return;
    const chosen = review.chosen;
    setScore((old) => {
      if (old.entries.some((e) => e.key === actionKey)) return old;
      const graded = review.canGrade;
      return {
        ...old,
        correct: old.correct + Number(review.status === "within_tolerance"),
        mistakes: old.mistakes + Number(review.status === "mistake"),
        ungraded: old.ungraded + Number(!graded),
        gradedLoss: old.gradedLoss + (graded ? chosen.estimated_loss : 0),
        allLoss: old.allLoss + chosen.estimated_loss,
        entries: [
          {
            key: actionKey,
            action: chosen.action,
            status: graded
              ? review.status === "mistake"
                ? "Mistake"
                : "Correct"
              : "Ungraded",
            ev: chosen.ev,
            loss: chosen.estimated_loss,
          },
          ...old.entries,
        ].slice(0, 20),
      };
    });
  }
  return { score, record, reset: () => setScore(empty()) };
}
export default function PracticeScore({
  score,
  reset,
}: {
  score: Score;
  reset: () => void;
}) {
  const graded = score.correct + score.mistakes;
  return (
    <section className="practice-score" aria-label="Training session score">
      <div className="row between">
        <h3>Session score</h3>
        <button onClick={reset}>Reset score</button>
      </div>
      <dl className="score-grid">
        <div>
          <dt>Correct</dt>
          <dd>{score.correct}</dd>
        </div>
        <div>
          <dt>Mistakes</dt>
          <dd>{score.mistakes}</dd>
        </div>
        <div>
          <dt>Ungraded</dt>
          <dd>{score.ungraded}</dd>
        </div>
        <div>
          <dt>Accuracy</dt>
          <dd>
            {graded ? `${((100 * score.correct) / graded).toFixed(1)}%` : "—"}
          </dd>
        </div>
        <div>
          <dt>Graded EV loss</dt>
          <dd>{score.gradedLoss.toFixed(3)} chips</dd>
        </div>
        <div>
          <dt>Average graded loss</dt>
          <dd>{graded ? (score.gradedLoss / graded).toFixed(3) : "—"}</dd>
        </div>
      </dl>
      <p className="subtle">
        Accuracy excludes ungraded decisions. EV loss sums one-action
        comparisons; it is not chips won or lost. Score carries across hands and
        tab switches in this browser tab.
      </p>
      {score.entries.length > 0 && (
        <details>
          <summary>Recent decisions and EVs</summary>
          <p className="subtle">
            All measured EV loss, including ungraded: {score.allLoss.toFixed(3)}{" "}
            chips.
          </p>
          <div className="table-scroll">
            <table>
              <thead>
                <tr>
                  <th>Decision</th>
                  <th>Action</th>
                  <th>EV (chips)</th>
                  <th>Loss (chips)</th>
                </tr>
              </thead>
              <tbody>
                {score.entries.map((e) => (
                  <tr key={e.key}>
                    <td>{e.status}</td>
                    <td>{actionLabel(e.action)}</td>
                    <td>{e.ev.toFixed(3)}</td>
                    <td>{e.loss.toFixed(3)}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        </details>
      )}
    </section>
  );
}
