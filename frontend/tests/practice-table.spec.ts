import { test, expect, Page } from "@playwright/test";
import { decisionReview } from "../src/practiceFeedback";
import type { Advice } from "../src/types";

let titles: Record<number, string> = {};
test.beforeAll(async ({ request }) => {
  const presets = await (await request.get("/api/presets")).json();
  for (const street of [5, 7]) {
    const spot = structuredClone(presets[0].spot);
    if (street === 7) {
      spot.game = "rank-hu-seventh-v1";
      spot.boards = [
        ["K", "7", "8", "J"],
        ["2", "6", "9", "Q"],
      ];
      spot.ranges = [null, null];
    }
    titles[street] = `Table visual ${street} ${Date.now()}`;
    const response = await request.post("/api/jobs", {
      data: {
        title: titles[street],
        spot,
        options: { iterations: 200, seconds: 120, memory_mb: 1024, threads: 1 },
      },
    });
    expect(response.ok()).toBeTruthy();
    const job = await response.json();
    await expect
      .poll(
        async () => {
          const all = await (await request.get("/api/jobs")).json();
          return all.find((j: { id: string }) => j.id === job.id)?.status;
        },
        { timeout: 30000 },
      )
      .toBe("ready");
  }
});

async function practise(page: Page, street: number, hero = 0) {
  // A fixed deal for reproducible screenshots; the native strategy is real.
  await page.route("**/api/sessions", async (route) => {
    const body = route.request().postDataJSON();
    await route.continue({ postData: JSON.stringify({ ...body, seed: 13 }) });
  });
  await page.goto("/");
  await page.getByRole("button", { name: "Library", exact: true }).click();
  const job = page.locator("article").filter({ hasText: titles[street] });
  await job.getByRole("button", { name: "Practise", exact: true }).click();
  await page
    .getByLabel("Your seat", { exact: true })
    .selectOption(String(hero));
  const response = page.waitForResponse(
    (r) => r.url().endsWith("/api/sessions") && r.request().method() === "POST",
  );
  await page.getByRole("button", { name: "New hand", exact: true }).click();
  const session = await (await response).json();
  await expect(page.locator('[data-player="hero"] h3')).toHaveText(
    `Seat ${hero + 1} · You`,
  );
  return session;
}

test("illustrated cards, opposite seats and working advice/actions", async ({
  page,
}) => {
  await page.setViewportSize({ width: 1440, height: 1080 });
  const session = await practise(page, 5);
  const hero = page.locator('[data-player="hero"]');
  const opponent = page.locator('[data-player="opponent"]');
  await expect(hero.getByRole("img")).toHaveCount(5);
  await expect(hero.locator('[data-face="front"]')).toHaveCount(5);
  await expect(
    opponent.getByRole("img", { name: "Hidden card", exact: true }),
  ).toHaveCount(2);
  await expect(opponent.locator('[data-face="front"]')).toHaveCount(3);
  expect((await hero.boundingBox())!.y).toBeGreaterThan(
    (await opponent.boundingBox())!.y,
  );
  expect(await hero.locator(".playing-card").allTextContents()).not.toEqual(
    session.view.seats[0].cards,
  );
  await expect(
    hero.getByRole("img", { name: "King of clubs", exact: true }),
  ).toBeVisible();
  for (const player of [hero, opponent]) {
    const hole = await player.locator(".hole-card").first().boundingBox();
    const up = await player.locator(".up-card").first().boundingBox();
    expect(hole!.y - up!.y).toBeGreaterThan(5);
  }
  await expect(page.getByText(/committed so far/)).toHaveCount(0);
  await page.screenshot({
    path: "/private/tmp/razz-poker-table-desktop.png",
    fullPage: true,
    animations: "disabled",
  });
  await page.getByRole("button", { name: "Show advice", exact: true }).click();
  await expect(
    page.getByRole("columnheader", { name: "EV (chips)", exact: true }),
  ).toBeVisible();
  const action = session.view.actions.includes("call") ? "call" : "check";
  const response = page.waitForResponse((r) =>
    r.url().endsWith(`/sessions/${session.id}/action`),
  );
  await page
    .locator(".practice-actions")
    .getByRole("button", { name: new RegExp(`^${action}$`, "i") })
    .click();
  expect((await (await response).json()).revision).toBe(session.revision + 1);
});

test("seventh-card masking and selecting the other hero seat", async ({
  page,
}) => {
  const session = await practise(page, 7, 1);
  const hero = page.locator('[data-player="hero"]');
  const opponent = page.locator('[data-player="opponent"]');
  expect(session.view.hero).toBe(1);
  await expect(hero.locator('[data-face="front"]')).toHaveCount(7);
  await expect(
    opponent.getByRole("img", { name: "Hidden card", exact: true }),
  ).toHaveCount(3);
  await expect(opponent.locator('[data-face="front"]')).toHaveCount(4);
  await expect(
    hero.locator(".card-slot").last().locator('[data-face="front"]'),
  ).toBeVisible();
  await expect(
    opponent.locator(".card-slot").last().locator('[data-face="back"]'),
  ).toBeVisible();
  await page.getByLabel("Your seat", { exact: true }).selectOption("0");
  await expect(hero.locator("h3")).toHaveText("Seat 2 · You"); // Current hand never relabelled.
  await page.getByRole("button", { name: "New hand", exact: true }).click();
  await expect(hero.locator("h3")).toHaveText("Seat 1 · You");
  await page.screenshot({
    path: "/private/tmp/razz-poker-table-seventh.png",
    fullPage: true,
    animations: "disabled",
  });
});

test("mobile table fits seven-card hands without page overflow", async ({
  page,
}) => {
  await page.setViewportSize({ width: 390, height: 844 });
  await practise(page, 7, 1);
  await expect(page.locator('[data-player="hero"] .playing-card')).toHaveCount(
    7,
  );
  expect(
    await page.evaluate(() => document.documentElement.scrollWidth),
  ).toBeLessThanOrEqual(390);
  const cards = await page.locator(".playing-card").evaluateAll((nodes) =>
    nodes.map((n) => ({
      left: n.getBoundingClientRect().left,
      right: n.getBoundingClientRect().right,
    })),
  );
  expect(cards.every((box) => box.left >= 0 && box.right <= 390)).toBeTruthy();
  await page.screenshot({
    path: "/private/tmp/razz-poker-table-mobile.png",
    fullPage: true,
    animations: "disabled",
  });
});

test("a graded mistake displays better options and a wager moves into the pot", async ({
  page,
}) => {
  await page.setViewportSize({ width: 1440, height: 1080 });
  const session = await practise(page, 5, 1);
  expect(session.view.actions).toContain("check");
  const response = page.waitForResponse((r) =>
    r.url().endsWith(`/sessions/${session.id}/action`),
  );
  await page
    .locator(".practice-actions")
    .getByRole("button", { name: /^check$/i })
    .click();
  const next = await (await response).json();
  expect(next.last_feedback.graded).toBeTruthy();
  expect(next.last_feedback.chosen_action).toBe("check");
  await expect(
    page.locator(".decision-feedback.verdict-mistake"),
  ).toBeVisible();
  await expect(page.getByLabel("Last decision feedback")).toContainText(
    "Mistake",
  );
  await expect(
    page.getByLabel("Decision feedback", { exact: true }),
  ).toContainText("bet");
  const score = page.getByLabel("Training session score", { exact: true });
  await expect(
    score
      .locator("dl > div")
      .filter({ has: page.locator("dt", { hasText: /^Mistakes$/ }) })
      .locator("dd"),
  ).toHaveText("1");
  await page.screenshot({
    path: "/private/tmp/razz-poker-table-mistake.png",
    fullPage: true,
    animations: "disabled",
  });
  // A genuine user bet is rendered immediately; round contributions, not lifetime paid.
  await page.getByRole("button", { name: "New hand", exact: true }).click();
  const bettingResponse = page.waitForResponse((r) =>
    r.url().endsWith("/action"),
  );
  await page
    .locator(".practice-actions")
    .getByRole("button", { name: /^bet$/i })
    .click();
  await expect(
    page.getByLabel("Your wager").locator(".wager-amount"),
  ).toHaveText("8");
  await page.screenshot({
    path: "/private/tmp/razz-poker-table-bet.png",
    fullPage: true,
    animations: "disabled",
  });
  const result = await (await bettingResponse).json();
  await expect(page.getByLabel("Last decision feedback")).toContainText(
    "Correct",
  );
  await expect(
    score
      .locator("dl > div")
      .filter({ has: page.locator("dt", { hasText: /^Correct$/ }) })
      .locator("dd"),
  ).toHaveText("1");
  await expect(
    score
      .locator("dl > div")
      .filter({ has: page.locator("dt", { hasText: /^Accuracy$/ }) })
      .locator("dd"),
  ).toHaveText("50.0%");
  await expect(
    page.getByRole("button", { name: "New hand", exact: true }),
  ).toBeEnabled();
  for (const [seat, label] of [
    [1, "Your wager"],
    [0, "Opponent wager"],
  ] as const) {
    const amount = result.view.terminal ? 0 : result.view.seats[seat].round;
    if (amount > 0)
      await expect(page.getByLabel(label).locator(".wager-amount")).toHaveText(
        String(amount),
      );
    else await expect(page.getByLabel(label)).toHaveCount(0);
  }
  await page.getByRole("button", { name: "Library", exact: true }).click();
  await page
    .locator("article")
    .filter({ hasText: titles[5] })
    .getByRole("button", { name: "Practise", exact: true })
    .click();
  await expect(
    page.getByLabel("Training session score", { exact: true }),
  ).toContainText("50.0%");
  await page.getByRole("button", { name: "Reset score", exact: true }).click();
  await expect(
    page
      .getByLabel("Training session score", { exact: true })
      .locator("dd")
      .first(),
  ).toHaveText("0");
});

test("decision grading respects mixed-action tolerance and ungraded solves", () => {
  const feedback = {
    graded: true,
    comparison_tolerance: 0.1,
    chosen_action: "check",
    policy: { actions: ["check", "bet"], probabilities: [0.25, 0.75] },
    actions: [
      { action: "check", ev: 1, estimated_loss: 0.05 },
      { action: "bet", ev: 1.05, estimated_loss: 0 },
    ],
  } as Advice;
  expect(decisionReview(feedback).status).toBe("within_tolerance");
  expect(decisionReview(feedback).preferred).toHaveLength(2);
  feedback.actions[0].estimated_loss = 1;
  expect(decisionReview(feedback).status).toBe("mistake");
  feedback.graded = false;
  expect(decisionReview(feedback).status).toBe("ungraded");
  feedback.graded = true;
  delete feedback.comparison_tolerance;
  expect(decisionReview(feedback).status).toBe("ungraded");
});
