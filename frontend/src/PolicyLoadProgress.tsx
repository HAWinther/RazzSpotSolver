import { useEffect, useState } from "react";
import { api } from "./types";
import "./PolicyLoadProgress.css";

type Progress = { stage: string; completed: number; total: number };
const labels: Record<string, string> = {
  waiting: "Waiting for the previous strategy load…",
  checking_file: "Checking saved file…",
  building_card_data: "Building card and range data…",
  reading_strategy: "Loading strategy data…",
  validating_strategy: "Validating saved strategy…",
  preparing_table: "Preparing the practice table…",
  checking_quality: "Verifying solution quality…",
  failed: "Strategy could not be loaded.",
};
export default function PolicyLoadProgress({
  jobId,
  activity,
  view = "practice",
}: {
  jobId: string;
  activity: string;
  view?: "practice" | "strategy";
}) {
  const [progress, setProgress] = useState<Progress | null>(null);
  const [elapsed, setElapsed] = useState(0);
  useEffect(() => {
    let active = true,
      pending = false;
    const began = performance.now();
    async function poll() {
      if (pending) return;
      pending = true;
      try {
        const value = await api<Progress>(`/jobs/${jobId}/load-progress`);
        if (active) setProgress(value);
      } catch {
        /* The operation itself reports errors; progress is optional. */
      } finally {
        pending = false;
      }
    }
    void poll();
    const timer = window.setInterval(() => {
      setElapsed(Math.floor((performance.now() - began) / 1000));
      void poll();
    }, 500);
    return () => {
      active = false;
      window.clearInterval(timer);
    };
  }, [jobId]);
  const determinate =
    !!progress && progress.total > 0 && progress.stage !== "ready";
  const percent = determinate
    ? Math.min(100, Math.floor((100 * progress!.completed) / progress!.total))
    : undefined;
  const label =
    progress?.stage === "preparing_table" && view === "strategy"
      ? "Preparing strategy view…"
      : labels[progress?.stage ?? ""] || activity;
  const loading =
    progress && !["idle", "ready", "failed"].includes(progress.stage);
  if (view === "practice" && activity !== "Preparing your hand…" && !loading)
    return null;
  return (
    <div className="policy-load" aria-label="Strategy loading">
      <div className="row between">
        <strong role="status">{label}</strong>
        <span>{elapsed}s elapsed</span>
      </div>
      <progress
        aria-label="Strategy loading progress"
        max="100"
        value={percent}
      />
      {determinate && (
        <small>
          {percent}% · {(progress!.completed / 1024 ** 2).toFixed(1)} /{" "}
          {(progress!.total / 1024 ** 2).toFixed(1)} MiB
          {progress!.stage === "reading_strategy" ? " decoded" : " checked"}
        </small>
      )}
      {progress?.stage === "checking_quality" && (
        <small>
          The saved strategy is loaded; checking its exact quality before{" "}
          {view === "practice" ? "dealing." : "displaying it."}
        </small>
      )}
    </div>
  );
}
