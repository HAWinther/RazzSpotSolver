import { Advice } from "./types";

export function decisionReview(feedback: Advice) {
  const validTolerance =
    typeof feedback.comparison_tolerance === "number" &&
    Number.isFinite(feedback.comparison_tolerance) &&
    feedback.comparison_tolerance >= 0;
  const tolerance = validTolerance ? feedback.comparison_tolerance! : 0;
  const canGrade = feedback.graded && validTolerance;
  const preferred = feedback.actions.filter(
    (a) => a.estimated_loss <= (canGrade ? tolerance : 0) + 1e-9,
  );
  const chosen = feedback.actions.find(
    (a) => a.action === feedback.chosen_action,
  );
  const status = !chosen
    ? "options"
    : !canGrade
      ? "ungraded"
      : chosen.estimated_loss > tolerance + 1e-9
        ? "mistake"
        : "within_tolerance";
  const frequency = (action: string) =>
    feedback.policy.probabilities[feedback.policy.actions.indexOf(action)] ?? 0;
  const reasons: string[] = [];
  if (!validTolerance)
    reasons.push("This saved strategy has no grading tolerance.");
  if (feedback.policy.covered === false)
    reasons.push("This decision has no saved strategy coverage.");
  const overall =
    feedback.quality?.meets_grading_tolerance ??
    feedback.quality?.meets_tolerance;
  if (overall === false)
    reasons.push("The overall strategy gap exceeds the grading tolerance.");
  if (validTolerance && feedback.local_regret > tolerance)
    reasons.push(
      `Local regret ${feedback.local_regret.toFixed(3)} chips exceeds the ${tolerance.toFixed(3)}-chip grading limit.`,
    );
  if (!canGrade && !reasons.length)
    reasons.push(
      "This decision is not certified at the saved grading tolerance.",
    );
  return { status, chosen, preferred, tolerance, canGrade, frequency, reasons };
}
