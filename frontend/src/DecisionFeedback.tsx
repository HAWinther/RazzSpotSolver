import { Advice, actionLabel } from "./types";
import { decisionReview } from "./practiceFeedback";
export default function DecisionFeedback({ feedback }: { feedback: Advice }) {
  const review = decisionReview(feedback);
  const verdict =
    review.status === "mistake"
      ? "mistake"
      : review.status === "within_tolerance"
        ? "correct"
        : "neutral";
  return (
    <section
      className={`practice-feedback panel decision-feedback verdict-${verdict}`}
      aria-label="Decision feedback"
    >
      <div
        className="decision-result"
        role="status"
        aria-label="Last decision feedback"
      >
        <strong>
          {verdict === "correct"
            ? "Correct"
            : verdict === "mistake"
              ? "Mistake"
              : feedback.chosen_action
                ? "Decision comparison"
                : "Action advice"}
        </strong>
        {review.chosen && (
          <span>
            You chose {actionLabel(review.chosen.action)} · measured loss{" "}
            {review.chosen.estimated_loss.toFixed(3)} chips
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
                className={`${feedback.chosen_action === a.action ? "chosen-option" : ""} ${review.preferred.some((p) => p.action === a.action) ? "preferred-option" : ""}`}
              >
                <th scope="row">
                  {actionLabel(a.action)}
                  {review.preferred.some((p) => p.action === a.action) && (
                    <small className="option-label">
                      {review.canGrade
                        ? "Within tolerance"
                        : "Highest measured EV"}
                    </small>
                  )}
                </th>
                <td>{(review.frequency(a.action) * 100).toFixed(1)}%</td>
                <td>{a.ev.toFixed(3)}</td>
                <td>{a.estimated_loss.toFixed(3)}</td>
              </tr>
            ))}
          </tbody>
        </table>
      </div>
      {!review.canGrade && (
        <p className="ungraded-note">
          <b>Ungraded comparison.</b> {review.reasons.join(" ")} EVs compare
          against the saved opponent.
        </p>
      )}
      {review.canGrade && (
        <p className="subtle">
          Correct means within the {review.tolerance.toFixed(3)}-chip grading
          tolerance of the best measured option. Frequencies are from the saved
          strategy.
        </p>
      )}
      <details className="feedback-method">
        <summary>How this comparison is measured</summary>
        <p className="subtle">{feedback.note}</p>
      </details>
    </section>
  );
}
