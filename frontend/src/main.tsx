import React, { useEffect, useRef, useState } from "react";
import { createRoot } from "react-dom/client";
import RangeEditor from "./RangeEditor";
import Strategy from "./Strategy";
import Practice from "./Practice";
import ContinueSolve from "./ContinueSolve";
import HandEntry from "./HandEntry";
import RiverRangeEditor from "./RiverRangeEditor";
import RootEntry from "./RootEntry";
import {
  api,
  effectiveSpot,
  Job,
  Options,
  qualityText,
  ranksFromText,
  Spot,
  rootStreet,
} from "./types";
import "./style.css";
type Preset = { id: string; title: string; spot: Spot };
const manualRangeNote = "User-specified conditional analysis ranges.";
const handRangeNote =
  "Assumption-based ranges propagated from the entered hand and action filters; possibly edited.";
const defaults: Options = {
  iterations: 500,
  seconds: 1800,
  memory_mb: 10240,
  threads: 8,
  target_pot_fraction: 0.01,
  grading_pot_fraction: 0.01,
  local_target_pot_fraction: 0.01,
  stop_when: "global",
  keep_checkpoint: false,
};
function saving(job: Job) {
  return (
    job.status === "finalizing" ||
    (job.status === "running" &&
      (job.stop_requested ||
        [
          "evaluating",
          "saving_resume_checkpoint",
          "saving_and_checking_policy",
        ].includes(job.progress?.state || "")))
  );
}
function App() {
  const [tab, setTab] = useState("Build spot"),
    [presets, setPresets] = useState<Preset[]>([]),
    [spot, setSpot] = useState<Spot | null>(null),
    [title, setTitle] = useState("My fifth-street spot"),
    [options, setOptions] = useState(defaults),
    [jobs, setJobs] = useState<Job[]>([]),
    [selected, setSelected] = useState(""),
    [error, setError] = useState(""),
    [busy, setBusy] = useState(false),
    [plan, setPlan] = useState<Record<string, unknown> | null>(null),
    [download, setDownload] = useState(""),
    [handDerived, setHandDerived] = useState(false),
    [rangeNote, setRangeNote] = useState(manualRangeNote);
  const [stopping, setStopping] = useState<string[]>([]);
  const [refreshing, setRefreshing] = useState(false);
  const [refreshMessage, setRefreshMessage] = useState("");
  const focusJob = useRef<string | null>(null);
  const [startedJob, setStartedJob] = useState("");
  useEffect(() => {
    if (tab !== "Library" || !focusJob.current) return;
    const entry = document.getElementById(`job-${focusJob.current}`);
    if (!entry) return;
    entry.scrollIntoView({ block: "start" });
    entry.focus({ preventScroll: true });
    focusJob.current = null;
  }, [tab, jobs]);
  useEffect(() => {
    if (error) {
      const alert = document.getElementById("operation-error");
      alert?.scrollIntoView({ block: "center" });
      alert?.focus({ preventScroll: true });
    }
  }, [error]);
  async function refresh() {
    const list = await api<Job[]>("/jobs");
    setJobs(list);
    setSelected((s) => s || list.find((j) => j.has_policy)?.id || "");
  }
  useEffect(() => {
    api<Preset[]>("/presets")
      .then((p) => {
        setPresets(p);
        setSpot(p[0].spot);
        setTitle(p[0].title);
      })
      .catch((e) => setError(e.message));
    refresh().catch((e) => setError(e.message));
    const id = setInterval(() => refresh().catch(() => {}), 2000);
    return () => clearInterval(id);
  }, []);
  async function refreshLibrary() {
    setRefreshing(true);
    setError("");
    try {
      await refresh();
      setRefreshMessage(`Updated at ${new Date().toLocaleTimeString()}.`);
    } catch (e) {
      setError((e as Error).message);
    } finally {
      setRefreshing(false);
    }
  }
  function showStartedJob(j: Job) {
    focusJob.current = j.id;
    setStartedJob(j.id);
    setJobs((previous) => [j, ...previous.filter((old) => old.id !== j.id)]);
    setSelected(j.id);
    setTab("Library");
  }
  async function continueIterations(source: Job, continuation: Options) {
    setBusy(true);
    setError("");
    try {
      const continued = await api<Job>("/jobs", {
        title: `${source.title.slice(0, 110)} ${source.can_resume ? "continued" : "trained"}`,
        range_note: source.range_note || manualRangeNote,
        spot: source.spot,
        options: continuation,
        resume_job: source.can_resume ? source.id : null,
        training_source_job: source.id,
      });
      showStartedJob(continued);
      await refresh();
      return true;
    } catch (e) {
      setError((e as Error).message);
      return false;
    } finally {
      setBusy(false);
    }
  }
  async function work(kind: string) {
    if (!spot) return;
    setBusy(true);
    setError("");
    try {
      const body = {
        title,
        range_note: rangeNote,
        spot: effectiveSpot(spot),
        options,
        resume_job: null,
      };
      if (kind === "plan") setPlan(await api("/plan", body));
      else if (kind === "node") {
        const d = await api<{ download: string }>("/node-jobs", body);
        setDownload(d.download);
        await refresh();
      } else {
        const j = await api<Job>("/jobs", body);
        showStartedJob(j);
        await refresh();
      }
    } catch (e) {
      setError((e as Error).message);
    } finally {
      setBusy(false);
    }
  }
  async function upload(file?: File) {
    if (!file) return;
    setBusy(true);
    setError("");
    try {
      const response = await fetch("/api/import", {
        method: "POST",
        body: file,
      });
      const data = await response.json();
      if (!response.ok) throw Error(data.detail);
      setSelected(data.id);
      setTab("Library");
      await refresh();
    } catch (e) {
      setError((e as Error).message);
    } finally {
      setBusy(false);
    }
  }
  const job = jobs.find((j) => j.id === selected),
    usable = job?.has_policy;
  return (
    <>
      <header
        className={tab === "Practise" ? "practice-active-header" : undefined}
      >
        <div>
          <span className="eyebrow">RAZZ / HEADS-UP</span>
          <h1>Spot solver</h1>
          <p>Enter a hand or a late-street spot. Solve and practise.</p>
        </div>
        <span className="badge">Local & node</span>
      </header>
      <nav className={tab === "Practise" ? "practice-navigation" : undefined}>
        {["Build spot", "Enter hand", "Library", "Strategy", "Practise"].map(
          (t) => (
            <button
              className={tab === t ? "active" : ""}
              key={t}
              onClick={() => setTab(t)}
            >
              {t}
            </button>
          ),
        )}
      </nav>
      <main>
        {error && (
          <div
            className="error"
            role="alert"
            id="operation-error"
            tabIndex={-1}
          >
            {error}
            <button onClick={() => setError("")}>Dismiss</button>
          </div>
        )}
        <div hidden={tab !== "Enter hand"}>
          <HandEntry
            onUse={(next) => {
              setSpot(next);
              setHandDerived(true);
              setRangeNote(handRangeNote);
              setPlan(null);
              setTitle("Hand review from third street");
              setTab("Build spot");
            }}
          />
        </div>
        {tab === "Build spot" && spot && (
          <>
            <section className="panel">
              <h2>Set up the game</h2>
              {handDerived && (
                <p className="callout">
                  Assumption-based ranges · editable below. Cards, stakes and
                  contributions come from the action line.{" "}
                  <button onClick={() => setTab("Enter hand")}>
                    Edit early hand
                  </button>
                </p>
              )}
              <p className="subtle">
                Heads-up late-street review; two hidden hole ranks per seat;
                seventh-street ranges also include the private seventh card.
                Ranges are weights per physical combination of each rank pair.
                Suits do not affect this conditional game.
              </p>
              <div className="row wrap">
                <label>
                  Preset
                  <select
                    aria-label="Preset"
                    defaultValue="quick"
                    onChange={(e) => {
                      const p = presets.find((p) => p.id === e.target.value)!;
                      setSpot(structuredClone(p.spot));
                      setTitle(p.title);
                      setPlan(null);
                      setHandDerived(false);
                      setRangeNote(manualRangeNote);
                    }}
                  >
                    {presets.map((p) => (
                      <option value={p.id} key={p.id}>
                        {p.title}
                      </option>
                    ))}
                  </select>
                </label>
                <label>
                  Spot name
                  <input
                    value={title}
                    maxLength={120}
                    onChange={(e) => setTitle(e.target.value)}
                  />
                </label>
              </div>
              <RootEntry
                spot={spot}
                locked={handDerived}
                onChange={(next) => {
                  setSpot(next);
                  setPlan(null);
                }}
              />
              <div className="row wrap">
                {spot.boards.map((b, i) => (
                  <label key={i}>
                    Seat {i + 1} exposed ranks
                    <input
                      aria-label={`Seat ${i + 1} board`}
                      disabled={handDerived}
                      value={b.join("")}
                      onChange={(e) =>
                        setSpot({
                          ...spot,
                          boards: spot.boards.map((v, k) =>
                            k === i ? ranksFromText(e.target.value) : v,
                          ),
                        })
                      }
                    />
                  </label>
                ))}
                <label>
                  Known dead ranks
                  <input
                    value={spot.dead.join("")}
                    disabled={handDerived}
                    onChange={(e) =>
                      setSpot({ ...spot, dead: ranksFromText(e.target.value) })
                    }
                  />
                </label>
              </div>
              <div className="row wrap">
                {spot.paid.map((v, i) => (
                  <label key={i}>
                    Seat {i + 1} committed chips
                    <input
                      type="number"
                      min="0"
                      disabled={handDerived}
                      value={v}
                      onChange={(e) =>
                        setSpot({
                          ...spot,
                          paid: spot.paid.map((p, k) =>
                            i === k ? Number(e.target.value) : p,
                          ),
                        })
                      }
                    />
                  </label>
                ))}
                <label>
                  Big bet
                  <input
                    type="number"
                    min="2"
                    value={spot.bet}
                    disabled={handDerived}
                    onChange={(e) =>
                      setSpot({ ...spot, bet: Number(e.target.value) })
                    }
                  />
                </label>
                <label>
                  Bets per street
                  <select
                    value={spot.bet_cap}
                    disabled={handDerived}
                    onChange={(e) =>
                      setSpot({ ...spot, bet_cap: Number(e.target.value) })
                    }
                  >
                    {[1, 2, 3, 4].map((n) => (
                      <option key={n}>{n}</option>
                    ))}
                  </select>
                </label>
              </div>
              <p>
                Starting pot: {spot.paid.reduce((a, b) => a + b, 0)} chips.
                {spot.root_actions?.length
                  ? `Root action prefix: ${spot.root_actions.join(" → ")}. Committed chips include these bets.`
                  : "Current street starts with no outstanding bet."}
              </p>
            </section>
            <div className="range-columns">
              {[0, 1].map((seat) => {
                const Editor =
                  rootStreet(spot) === 7 ? RiverRangeEditor : RangeEditor;
                return (
                  <Editor
                    key={seat}
                    seat={seat}
                    range={spot.ranges[seat]}
                    spot={spot}
                    onChange={(range) =>
                      setSpot({
                        ...spot,
                        ranges: spot.ranges.map((r, i) =>
                          i === seat ? range : r,
                        ),
                      })
                    }
                  />
                );
              })}
            </div>
            <section className="panel">
              <h2>Solve budget</h2>
              <div className="row wrap">
                {(
                  ["threads", "iterations", "seconds", "memory_mb"] as const
                ).map((k) => (
                  <label key={k}>
                    {
                      {
                        threads: "Threads",
                        iterations: "Maximum iterations",
                        seconds: "Time budget (seconds)",
                        memory_mb: "Memory budget (MiB)",
                      }[k]
                    }
                    <input
                      type="number"
                      min="1"
                      value={options[k]}
                      onChange={(e) =>
                        setOptions({ ...options, [k]: Number(e.target.value) })
                      }
                    />
                  </label>
                ))}
                <label>
                  Target (% starting pot)
                  <input
                    type="number"
                    min=".001"
                    max="1"
                    step=".1"
                    value={options.target_pot_fraction * 100}
                    onChange={(e) =>
                      setOptions({
                        ...options,
                        target_pot_fraction: Number(e.target.value) / 100,
                      })
                    }
                  />
                </label>
                <label>
                  Decision grading tolerance (% of pot)
                  <input
                    type="number"
                    min="0.000001"
                    max="1"
                    step="any"
                    value={(options.grading_pot_fraction ?? 0.01) * 100}
                    onChange={(e) =>
                      setOptions({
                        ...options,
                        grading_pot_fraction: Number(e.target.value) / 100,
                      })
                    }
                  />
                </label>
              </div>
              <p className="subtle">
                The grading tolerance stays fixed when you tighten the solve
                target. Local decision training is available in Library after
                practising.
              </p>
              <label className="check">
                <input
                  type="checkbox"
                  checked={options.keep_checkpoint}
                  onChange={(e) =>
                    setOptions({
                      ...options,
                      keep_checkpoint: e.target.checked,
                    })
                  }
                />
                Keep a resumable checkpoint (can use several GB)
              </label>
              <p className="subtle">
                Policy-only storage and float32 training are the defaults. Value
                and exact quality calculations stay float64. Full-range
                fifth-street solves still need several GiB RAM; use Estimate
                resources for your spot. A stopped solve saves its last
                completed iteration; incomplete strategies remain ungraded.
              </p>
              <div className="row wrap">
                <button disabled={busy} onClick={() => work("plan")}>
                  Estimate resources
                </button>
                <button
                  className="primary"
                  disabled={busy}
                  onClick={() => work("mac")}
                >
                  Solve on this Mac
                </button>
                <button disabled={busy} onClick={() => work("node")}>
                  Download node job
                </button>
              </div>
              {busy && <p role="status">Preparing…</p>}
              {plan && (
                <p className="callout">
                  {Number(plan.information_sets).toLocaleString()} information
                  sets · numeric tables{" "}
                  {(Number(plan.numeric_table_bytes) / 1024 ** 3).toFixed(2)}{" "}
                  GiB · recommended {String(plan.recommended_memory_mb)} MiB.{" "}
                  {plan.fits_selected_memory
                    ? "Fits selected budget."
                    : "Increase the selected memory budget."}
                </p>
              )}
              {download && (
                <div className="callout">
                  <a href={download}>Download source + spot bundle</a>
                  <p>
                    On the node, extract into an empty folder and run{" "}
                    <code>bash run-node.sh 32</code>. Copy{" "}
                    <code>results/spot-result.tar.gz</code> back and import it
                    in the Library. Requires CMake, C++17, zlib and Python
                    3.11+.
                  </p>
                </div>
              )}
            </section>
          </>
        )}
        {tab === "Library" && (
          <section className="panel">
            <div className="row between">
              <h2>Saved spots</h2>
              <button disabled={refreshing} onClick={refreshLibrary}>
                {refreshing ? "Refreshing…" : "Refresh"}
              </button>
              <label className="upload">
                Import node result
                <input
                  type="file"
                  accept=".gz,.tgz"
                  disabled={busy}
                  onChange={(e) => upload(e.target.files?.[0])}
                />
              </label>
            </div>
            <p className="subtle">
              Progress updates automatically every two seconds. Refresh checks
              now without leaving Library.
            </p>
            {refreshMessage && <p role="status">{refreshMessage}</p>}
            {jobs.length === 0 && (
              <p>No saved solves yet. Start with the quick example.</p>
            )}
            {jobs.map((j) => (
              <article
                className={`job${startedJob === j.id ? " newly-started-job" : ""}`}
                id={`job-${j.id}`}
                tabIndex={-1}
                key={j.id}
              >
                {startedJob === j.id && (
                  <p className="solve-notice" role="status">
                    {saving(j) ||
                    (j.status === "running" && stopping.includes(j.id))
                      ? "Training is stopping or has finished. Saving and checking the strategy; this can take several minutes for large spots."
                      : j.status === "running"
                        ? "Solving on this Mac… Progress updates here automatically."
                        : j.status === "ready"
                          ? "Solve finished. Your strategy is ready to browse or practise."
                          : j.status === "partial"
                            ? "Solve saved at its limit. You can browse or practise the ungraded strategy."
                            : j.status === "failed"
                              ? "The solve could not finish. See the error below."
                              : "Solve stopped. See the result below."}
                  </p>
                )}
                <div className="row between">
                  <h3>{j.title}</h3>
                  <span className="badge">
                    {saving(j) ||
                    (j.status === "running" && stopping.includes(j.id))
                      ? "Saving strategy"
                      : j.status}{" "}
                    · {j.location}
                  </span>
                </div>
                <p>
                  {j.spot.boards.map((b) => b.join("")).join(" / ")} ·{" "}
                  {qualityText(j.result?.quality || j.progress?.latest_quality)}
                </p>
                <p className="subtle">
                  {j.result?.iterations ?? j.progress?.iterations ?? 0}{" "}
                  iterations · {j.progress?.state || ""} ·{" "}
                  {(j.bytes / 1024 ** 2).toFixed(1)} MiB saved
                </p>
                {j.options.stop_when && j.options.stop_when !== "global" && (
                  <p className="subtle">
                    Training goal:{" "}
                    {j.options.stop_when === "both"
                      ? "overall and saved-decision targets"
                      : "saved-decision local regret"}
                    .
                    {j.result?.target_met &&
                      j.result.global_target_met === false &&
                      " Overall accuracy target is still unmet."}
                  </p>
                )}
                {(j.result?.local_quality || j.progress?.local_quality) &&
                  (() => {
                    const local = (j.result?.local_quality ||
                      j.progress?.local_quality)!;
                    return (
                      <p className="subtle">
                        Saved-decision checks: {local.assessed}/{local.total}{" "}
                        covered · worst local regret{" "}
                        {local.maximum_regret_chips?.toFixed(4) ??
                          "unavailable"}{" "}
                        chips · target {local.tolerance_chips.toFixed(4)} chips
                        · {local.target_met ? "met" : "not met"}. Scope: frozen
                        saved decisions only.
                      </p>
                    );
                  })()}
                {(saving(j) ||
                  (j.status === "running" && stopping.includes(j.id))) && (
                  <p role="status" className="solve-notice">
                    {j.progress?.state === "saving_resume_checkpoint"
                      ? "Saving the resume checkpoint…"
                      : j.progress?.state === "saving_and_checking_policy"
                        ? "Writing and checking the playable strategy…"
                        : j.progress?.state === "evaluating"
                          ? "Measuring the last completed strategy…"
                          : "Stop requested. Finishing the last completed strategy…"}{" "}
                    This can take several minutes for large spots. Keep the app
                    running. No further training iterations will be started.
                  </p>
                )}
                {j.range_note && <p className="subtle">{j.range_note}</p>}
                {j.error && <p className="error">{j.error}</p>}
                <div className="row wrap">
                  {j.has_policy && (
                    <>
                      <button
                        onClick={() => {
                          setSelected(j.id);
                          setTab("Strategy");
                        }}
                      >
                        Browse strategy
                      </button>
                      <button
                        className="primary"
                        onClick={() => {
                          setSelected(j.id);
                          setTab("Practise");
                        }}
                      >
                        Practise
                      </button>
                    </>
                  )}
                  <button
                    onClick={() => {
                      setSpot(structuredClone(j.spot));
                      setTitle(j.title + " copy");
                      setRangeNote(j.range_note || manualRangeNote);
                      setHandDerived(false);
                      setTab("Build spot");
                    }}
                  >
                    Copy and edit spot
                  </button>
                  {(j.can_resume || j.has_policy) &&
                    !["running", "finalizing"].includes(j.status) && (
                      <ContinueSolve
                        job={j}
                        disabled={
                          busy ||
                          jobs.some(
                            (job) =>
                              job.status === "running" ||
                              job.status === "finalizing",
                          )
                        }
                        onContinue={(next) => continueIterations(j, next)}
                      />
                    )}
                  {["running", "finalizing"].includes(j.status) ? (
                    <button
                      disabled={saving(j) || stopping.includes(j.id)}
                      onClick={async () => {
                        setStopping((old) => [...old, j.id]);
                        try {
                          await api(`/jobs/${j.id}/stop`, {});
                          await refresh();
                        } catch (e) {
                          setStopping((old) => old.filter((id) => id !== j.id));
                          setError((e as Error).message);
                        }
                      }}
                    >
                      {saving(j) || stopping.includes(j.id)
                        ? "Saving…"
                        : "Stop and save"}
                    </button>
                  ) : (
                    <button
                      className="danger"
                      onClick={async () => {
                        if (
                          confirm("Delete this saved solve and its policy?")
                        ) {
                          try {
                            await api(`/jobs/${j.id}`, {}, "DELETE");
                            await refresh();
                          } catch (e) {
                            setError((e as Error).message);
                          }
                        }
                      }}
                    >
                      Delete
                    </button>
                  )}
                </div>
              </article>
            ))}
          </section>
        )}
        {(tab === "Strategy" || tab === "Practise") && (
          <>
            <div className="panel compact">
              <label>
                Saved strategy
                <select
                  value={selected}
                  onChange={(e) => setSelected(e.target.value)}
                >
                  <option value="">Select a solved spot</option>
                  {jobs
                    .filter((j) => j.has_policy)
                    .map((j) => (
                      <option key={j.id} value={j.id}>
                        {j.title}
                      </option>
                    ))}
                </select>
              </label>
            </div>
            {job && usable ? (
              tab === "Strategy" ? (
                <Strategy key={job.id} job={job} />
              ) : (
                <Practice key={job.id} job={job} />
              )
            ) : (
              <section className="panel">
                Select a saved strategy, or solve a spot first.
              </section>
            )}
          </>
        )}
        <footer>
          Conditional HU analysis · exact rank chance and best-response
          measurement · no full-hand or multiway equilibrium claim.
        </footer>
      </main>
    </>
  );
}
createRoot(document.getElementById("root")!).render(
  <React.StrictMode>
    <App />
  </React.StrictMode>,
);
