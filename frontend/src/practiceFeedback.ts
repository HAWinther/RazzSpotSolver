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
  return { status, chosen, preferred, tolerance, canGrade, frequency };
}
