import { useState } from "react";
import { Job, Options } from "./types";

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
    const accepted = await onContinue({
      ...job.options,
      iterations: n,
      target_pot_fraction: percent / 100,
      seconds: time,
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
        Continue iterations
      </button>
      {open && (
        <form
          id={`continue-${job.id}`}
          className="continuation-panel"
          aria-label="Continue saved solve"
          onSubmit={submit}
          noValidate
        >
          <h4>Continue this solve</h4>
          <p>
            Resume from{" "}
            {job.result?.iterations ?? job.progress?.iterations ?? 0} saved
            iterations. Boards and ranges stay unchanged.
          </p>
          <fieldset disabled={disabled} className="row wrap">
            <label>
              Maximum additional iterations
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
          </fieldset>
          <p className="subtle">
            Smaller target percentages mean higher accuracy. Stops when the
            target, iteration limit or time limit is reached. Accuracy is
            checked at 25-iteration checkpoints.
          </p>
          {alreadyMet && (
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
              Continue solve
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
