import { useEffect, useState } from "react";
import { api, Job, Options } from "./types";

export default function ContinueSolve({
  job,
  disabled,
  onContinue,
}: {
  job: Job;
  disabled: boolean;
  onContinue: (options: Options) => Promise<boolean>;
}) {
  const previousTarget = job.options.target_pot_fraction * 100;
  const gap = job.result?.quality?.exploitability_percent_starting_pot;
  const suggestedTarget =
    gap !== undefined && gap > 0 && gap <= previousTarget
      ? Number(Math.min(previousTarget / 2, gap / 2).toPrecision(6))
      : previousTarget;
  const [open, setOpen] = useState(false);
  const [iterations, setIterations] = useState(String(job.options.iterations));
  const [target, setTarget] = useState(String(suggestedTarget));
  const [seconds, setSeconds] = useState(String(job.options.seconds));
  const [error, setError] = useState("");
  const [grading, setGrading] = useState(
    String(
      (job.options.grading_pot_fraction ?? job.options.target_pot_fraction) *
        100,
    ),
  );
  const [localTarget, setLocalTarget] = useState(
    String(
      (job.options.local_target_pot_fraction ??
        job.options.grading_pot_fraction ??
        job.options.target_pot_fraction) * 100,
    ),
  );
  const [stopWhen, setStopWhen] = useState<"global" | "local" | "both">(
    "global",
  );
  const [cases, setCases] = useState<number | null>(null);
  useEffect(() => {
    if (!open) return;
    let current = true;
    api<{ selected: number }>(`/jobs/${job.id}/training-cases`)
      .then((value) => {
        if (current) setCases(value.selected);
      })
      .catch(() => {
        if (current) setCases(0);
      });
    return () => {
      current = false;
    };
  }, [open, job.id]);
  const alreadyMet = gap !== undefined && Number(target) >= gap;
  async function submit(event: React.FormEvent) {
    event.preventDefault();
    setError("");
    const n = Number(iterations),
      percent = Number(target),
      time = Number(seconds);
    if (!Number.isInteger(n) || n < 1 || n > 1_000_000) {
      setError("Enter 1–1,000,000 additional iterations.");
      return;
    }
    if (!Number.isFinite(percent) || percent <= 0 || percent > 1) {
      setError(
        "Enter an accuracy target greater than 0 and at most 1% of pot.",
      );
      return;
    }
    if (!Number.isInteger(time) || time < 1 || time > 28800) {
      setError("Enter a time budget of 1–28,800 seconds.");
      return;
    }
    const grade = Number(grading),
      local = Number(localTarget);
    if (![grade, local].every((x) => Number.isFinite(x) && x > 0 && x <= 1)) {
      setError(
        "Grading and local targets must be greater than 0 and at most 1% of pot.",
      );
      return;
    }
    if (stopWhen !== "global" && !cases) {
      setError("Practise this spot first to record local training decisions.");
      return;
    }
    const accepted = await onContinue({
      ...job.options,
      iterations: n,
      target_pot_fraction: percent / 100,
      seconds: time,
      grading_pot_fraction: grade / 100,
      local_target_pot_fraction: local / 100,
      stop_when: stopWhen,
      keep_checkpoint: true,
    });
    if (accepted) setOpen(false);
  }
  return (
    <div className="continue-solve">
      <button
        disabled={disabled}
        aria-expanded={open}
        aria-controls={`continue-${job.id}`}
        onClick={() => setOpen(!open)}
      >
        {job.can_resume ? "Continue iterations" : "Train this spot"}
      </button>
      {open && (
        <form
          id={`continue-${job.id}`}
          className="continuation-panel"
          aria-label="Continue saved solve"
          onSubmit={submit}
          noValidate
        >
          <h4>
            {job.can_resume ? "Continue this solve" : "Train this saved spot"}
          </h4>
          <p>
            {job.can_resume
              ? `Resume from ${job.result?.iterations ?? job.progress?.iterations ?? 0} saved iterations.`
              : "No checkpoint was kept: start a fresh solve of the same spot."}{" "}
            Boards and ranges stay unchanged.
          </p>
          <fieldset disabled={disabled} className="row wrap">
            <label>
              Train until
              <select
                aria-label="Train until"
                value={stopWhen}
                onChange={(e) => setStopWhen(e.target.value as typeof stopWhen)}
              >
                <option value="global">Overall accuracy target</option>
                <option value="local" disabled={!cases}>
                  Saved-decision local target
                </option>
                <option value="both" disabled={!cases}>
                  Both targets
                </option>
              </select>
            </label>
            <label>
              {job.can_resume
                ? "Maximum additional iterations"
                : "Maximum iterations"}
              <input
                type="number"
                min="1"
                max="1000000"
                step="1"
                required
                value={iterations}
                onChange={(e) => {
                  setIterations(e.target.value);
                  setError("");
                }}
              />
            </label>
            <label>
              Accuracy target (% of pot)
              <input
                type="number"
                min="0"
                max="1"
                step="any"
                required
                value={target}
                onChange={(e) => {
                  setTarget(e.target.value);
                  setError("");
                }}
              />
            </label>
            <label>
              Time budget (seconds)
              <input
                type="number"
                min="1"
                max="28800"
                step="1"
                required
                value={seconds}
                onChange={(e) => {
                  setSeconds(e.target.value);
                  setError("");
                }}
              />
            </label>
            <label>
              Decision grading tolerance (% of pot)
              <input
                type="number"
                min="0"
                max="1"
                step="any"
                value={grading}
                onChange={(e) => {
                  setGrading(e.target.value);
                  setError("");
                }}
              />
            </label>
            {stopWhen !== "global" && (
              <label>
                Saved-decision local target (% of pot)
                <input
                  type="number"
                  min="0"
                  max="1"
                  step="any"
                  value={localTarget}
                  onChange={(e) => {
                    setLocalTarget(e.target.value);
                    setError("");
                  }}
                />
              </label>
            )}
          </fieldset>
          <p className="subtle">
            {cases === null
              ? "Counting saved decisions…"
              : cases
                ? `${cases} saved decisions available for exact local checks.`
                : "Play a hand to record decisions for local training."}{" "}
            Local checks cover at most eight saved decisions, not every possible
            decision. Each check can take additional time. The grading tolerance
            is independent of both training targets.
          </p>
          <p className="subtle">
            Smaller target percentages mean higher accuracy. Stops when the
            selected target(s), iteration limit or time limit is reached.
            Accuracy is checked at 25-iteration checkpoints.
          </p>
          {stopWhen !== "local" && alreadyMet && (
            <p className="callout" role="note">
              This accuracy target is already met. The solve can stop at the
              next accuracy check. Choose a smaller percentage to improve
              accuracy.
            </p>
          )}
          {error && (
            <p className="error" role="alert">
              {error}
            </p>
          )}
          <div className="row wrap">
            <button className="primary" type="submit" disabled={disabled}>
              {job.can_resume ? "Continue solve" : "Start training"}
            </button>
            <button
              type="button"
              disabled={disabled}
              onClick={() => setOpen(false)}
            >
              Cancel
            </button>
          </div>
        </form>
      )}
    </div>
  );
}
