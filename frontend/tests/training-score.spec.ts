import { test, expect } from "@playwright/test";

test("ungraded feedback stays below all legal options and local training stays in Library", async ({
  page,
  request,
}) => {
  const presets = await (await request.get("/api/presets")).json();
  const spot = structuredClone(presets[0].spot);
  spot.game = "rank-hu-seventh-v1";
  spot.boards = [
    ["K", "7", "8", "J"],
    ["2", "6", "9", "Q"],
  ];
  spot.ranges = [null, null];
  spot.bet_cap = 2;
  spot.root_actions = ["bet"];
  spot.paid = [9, 17];
  const created = await request.post("/api/jobs", {
    data: {
      title: `Ungraded score ${Date.now()}`,
      spot,
      options: {
        iterations: 1,
        seconds: 120,
        memory_mb: 1024,
        threads: 1,
        keep_checkpoint: false,
      },
    },
  });
  expect(created.ok()).toBeTruthy();
  const job = await created.json();
  await expect
    .poll(
      async () =>
        (await (await request.get("/api/jobs")).json()).find(
          (j: any) => j.id === job.id,
        )?.status,
      { timeout: 30000 },
    )
    .toBe("partial");
  await page.goto("/");
  await page.getByRole("button", { name: "Library", exact: true }).click();
  const entry = page.locator(`#job-${job.id}`);
  await entry.getByRole("button", { name: "Practise", exact: true }).click();
  await page.getByRole("button", { name: "New hand", exact: true }).click();
  const response = page.waitForResponse((r) => r.url().endsWith("/action"));
  await page
    .locator(".practice-actions")
    .getByRole("button", { name: /^call$/i })
    .click();
  const session = await (await response).json();
  expect(session.last_feedback.graded).toBe(false);
  const comparison = page.getByLabel("Decision feedback", { exact: true });
  await expect(comparison.locator("tbody tr")).toHaveCount(3);
  for (const label of ["fold", "call", "raise"])
    await expect(
      comparison.getByRole("rowheader").filter({ hasText: label }),
    ).toBeVisible();
  await expect(page.getByLabel("Last decision feedback")).toContainText(
    "Decision comparison",
  );
  await expect(comparison.locator(".ungraded-note")).toContainText(
    "Ungraded comparison",
  );
  expect(
    (await comparison.locator(".ungraded-note").boundingBox())!.y,
  ).toBeGreaterThan((await comparison.locator("table").boundingBox())!.y);
  const score = page.getByLabel("Training session score", { exact: true });
  await expect(
    score
      .locator("dl>div")
      .filter({ has: page.locator("dt", { hasText: /^Ungraded$/ }) })
      .locator("dd"),
  ).toHaveText("1");
  await expect(
    score
      .locator("dl>div")
      .filter({ has: page.locator("dt", { hasText: /^Accuracy$/ }) })
      .locator("dd"),
  ).toHaveText("—");
  await comparison.screenshot({
    path: "/private/tmp/razz-ungraded-comparison.png",
  });
  await score.screenshot({ path: "/private/tmp/razz-session-score.png" });
  await page.getByRole("button", { name: "Library", exact: true }).click();
  await entry
    .getByRole("button", { name: "Train this spot", exact: true })
    .click();
  const form = entry.getByRole("form", { name: "Continue saved solve" });
  await expect(form.getByText(/1 saved decisions available/)).toBeVisible();
  await form.getByLabel("Train until", { exact: true }).selectOption("both");
  await form.getByLabel("Maximum iterations", { exact: true }).fill("3");
  await form
    .getByLabel("Saved-decision local target (% of pot)", { exact: true })
    .fill("0.00000001");
  await form
    .getByLabel("Decision grading tolerance (% of pot)", { exact: true })
    .fill("0.5");
  const started = page.waitForResponse(
    (r) => r.url().endsWith("/api/jobs") && r.request().method() === "POST",
  );
  await form
    .getByRole("button", { name: "Start training", exact: true })
    .click();
  const next = await started;
  expect(next.ok()).toBeTruthy();
  const payload = next.request().postDataJSON();
  expect(payload.resume_job).toBeNull();
  expect(payload.training_source_job).toBe(job.id);
  expect(payload.options.stop_when).toBe("both");
  expect(payload.options.grading_pot_fraction).toBe(0.005);
  expect(payload.options.local_target_pot_fraction).toBeCloseTo(1e-10, 16);
  const result = await next.json();
  let saved: any;
  await expect
    .poll(
      async () => {
        saved = (await (await request.get("/api/jobs")).json()).find(
          (j: any) => j.id === result.id,
        );
        return saved.status;
      },
      { timeout: 30000 },
    )
    .toBe("partial");
  expect(saved.result.starting_iterations).toBe(0);
  expect(saved.result.local_quality.total).toBe(1);
  await expect(
    page.getByRole("heading", { name: "Saved spots", exact: true }),
  ).toBeVisible();
});
