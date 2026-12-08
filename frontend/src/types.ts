export const RANKS = "A23456789TJQK".split("");
export type Holding = { ranks: string[]; weight: number; seventh?: string };
export type Range = Holding[] | null;
export type Spot = {
  game: string;
  boards: string[][];
  dead: string[];
  ranges: Range[];
  paid: number[];
  bet: number;
  bet_cap: number;
  root_actions?: string[];
};
export type Options = {
  iterations: number;
  seconds: number;
  memory_mb: number;
  threads: number;
  target_pot_fraction: number;
  grading_pot_fraction?: number;
  local_target_pot_fraction?: number;
  stop_when?: "global" | "local" | "both";
  keep_checkpoint: boolean;
};
export type Quality = {
  exploitability_chips: number;
  exploitability_mbb: number;
  exploitability_percent_starting_pot: number;
  meets_tolerance?: boolean;
};
export type LocalQuality = {
  assessed: number;
  total: number;
  maximum_regret_chips: number | null;
  tolerance_chips: number;
  target_met: boolean;
  scope: string;
};
export type Job = {
  id: string;
  title: string;
  range_note?: string;
  spot: Spot;
  options: Options;
  status: string;
  location: string;
  created: number;
  stop_requested?: boolean;
  has_policy: boolean;
  can_resume: boolean;
  bytes: number;
  error?: string;
  result?: {
    quality: Quality;
    local_quality?: LocalQuality | null;
    global_target_met?: boolean;
    target_met?: boolean;
    iterations: number;
    elapsed_wall_seconds?: number;
  };
  progress?: {
    state: string;
    iterations: number;
    elapsed_wall_seconds?: number;
    latest_quality?: Quality;
    local_quality?: LocalQuality | null;
  };
};
export type ClassSummary = {
  reachable: boolean;
  evs_computed: boolean;
  classes: {
    id: string;
    label: string;
    holding_count: number;
    frequency: number;
    action_frequencies: number[] | null;
    action_evs: number[] | null;
    policy_ev: number | null;
  }[];
  action_frequencies: number[] | null;
  action_evs: number[] | null;
  policy_ev: number | null;
};
export type StrategyRow = {
  range_probability?: number;
  holding: string[];
  seventh: string | null;
  covered: boolean;
  probabilities: number[];
};
export type Browse = {
  history: string;
  street: number;
  actor: number;
  terminal: boolean;
  needs_sixth?: boolean;
  draws: string[][];
  actions: string[];
  rows: StrategyRow[];
  summary?: ClassSummary;
};
export type View = {
  hero: number;
  street: number;
  actor: number;
  terminal: boolean;
  pot: number;
  actions: string[];
  history: string;
  utility?: number[];
  seats: {
    seat: number;
    cards: (string | null)[];
    folded: boolean;
    paid: number;
    round: number;
  }[];
};
export type Advice = {
  graded: boolean;
  note: string;
  local_regret: number;
  grading_reasons?: string[];
  quality?: Quality & {
    grading_tolerance?: number;
    meets_grading_tolerance?: boolean;
  };
  chosen_action?: string;
  comparison_tolerance?: number;
  policy: { actions: string[]; probabilities: number[]; covered?: boolean };
  actions: { action: string; ev: number; estimated_loss: number }[];
};
export type Session = {
  id: string;
  job_id: string;
  revision: number;
  view: View;
  last_feedback: Advice | null;
};
export async function api<T>(
  path: string,
  body?: unknown,
  method = "POST",
): Promise<T> {
  const response = await fetch(
    "/api" + path,
    body === undefined
      ? undefined
      : {
          method,
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify(body),
        },
  );
  const data = await response.json();
  if (!response.ok)
    throw new Error(
      typeof data.detail === "string"
        ? data.detail
        : JSON.stringify(data.detail),
    );
  return data;
}
export const actionLabel = (s: string) => s.replaceAll("_", " ");
export const qualityText = (q?: Quality) =>
  q
    ? `${q.exploitability_percent_starting_pot.toFixed(3)}% pot · ${q.exploitability_mbb.toFixed(2)} mbb`
    : "Not measured yet";
export const ranksFromText = (s: string) =>
  s
    .toUpperCase()
    .replaceAll("10", "T")
    .replace(/[\s,;/]+/g, "")
    .split("");
export function ways(pair: string[], spot: Spot, seventh?: string) {
  const known = [...spot.boards.flat(), ...spot.dead];
  const a = 4 - known.filter((x) => x === pair[0]).length;
  const b = 4 - known.filter((x) => x === pair[1]).length;
  if (a < 0 || b < 0) return 0;
  const holes = pair[0] === pair[1] ? (a * (a - 1)) / 2 : a * b;
  return seventh
    ? holes *
        Math.max(
          0,
          4 -
            known.filter((r) => r === seventh).length -
            pair.filter((r) => r === seventh).length,
        )
    : holes;
}
export function effectiveSpot(spot: Spot): Spot {
  return {
    ...spot,
    ranges: spot.ranges.map((r) =>
      r === null
        ? null
        : r.filter((h) => h.weight > 0 && ways(h.ranks, spot, h.seventh) > 0),
    ),
  };
}

export const rootStreet = (spot: Spot) =>
  spot.game === "rank-hu-seventh-v1"
    ? 7
    : spot.game === "rank-hu-sixth-v1"
      ? 6
      : 5;
