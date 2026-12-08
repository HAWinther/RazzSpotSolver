import { test, expect } from "@playwright/test";

test("refresh stays in Library and continuation resumes the saved checkpoint", async ({
  page,
  request,
}) => {
  const presets = await (await request.get("/api/presets")).json();
  const response = await request.post("/api/jobs", {
    data: {
      title: `Library continuation ${Date.now()}`,
      spot: presets[0].spot,
      options: {
        iterations: 3,
        seconds: 120,
        memory_mb: 1024,
        threads: 1,
        target_pot_fraction: 1e-12,
        keep_checkpoint: true,
      },
    },
  });
  expect(response.ok()).toBeTruthy();
  const source = await response.json();
  let saved: any;
  await expect
    .poll(
      async () => {
        saved = (await (await request.get("/api/jobs")).json()).find(
          (j: any) => j.id === source.id,
        );
        return saved.status;
      },
      { timeout: 30000 },
    )
    .toBe("partial");
  expect(saved.can_resume).toBeTruthy();
  expect(saved.result.iterations).toBe(3);
  const originalHash = saved.sha256;
  await page.goto("/");
  await page.getByRole("button", { name: "Library", exact: true }).click();
  await page.evaluate(() => {
    (window as any).libraryMarker = "unchanged";
  });
  await page.getByRole("button", { name: "Refresh", exact: true }).click();
  await expect(
    page.getByRole("heading", { name: "Saved spots", exact: true }),
  ).toBeVisible();
  await expect(page.getByRole("status")).toContainText("Updated at");
  expect(await page.evaluate(() => (window as any).libraryMarker)).toBe(
    "unchanged",
  );
  const entry = page.locator(`#job-${source.id}`);
  const continuedResponse = page.waitForResponse(
    (r) => r.url().endsWith("/api/jobs") && r.request().method() === "POST",
  );
  await entry
    .getByRole("button", { name: "Continue iterations", exact: true })
    .click();
  const form = entry.getByRole("form", { name: "Continue saved solve" });
  await form
    .getByLabel("Maximum additional iterations", { exact: true })
    .fill("7");
  await form
    .getByLabel("Accuracy target (% of pot)", { exact: true })
    .fill("0.00000000001");
  await form.getByLabel("Time budget (seconds)", { exact: true }).fill("60");
  await form
    .getByRole("button", { name: "Continue solve", exact: true })
    .click();
  const result = await continuedResponse;
  expect(result.ok()).toBeTruthy();
  const payload = result.request().postDataJSON();
  expect(payload.resume_job).toBe(source.id);
  expect(payload.spot).toEqual(saved.spot);
  expect(payload.options).toEqual({
    ...saved.options,
    iterations: 7,
    seconds: 60,
    target_pot_fraction: 1e-11 / 100,
    grading_pot_fraction: saved.options.grading_pot_fraction,
    local_target_pot_fraction: saved.options.local_target_pot_fraction,
    stop_when: "global",
  });
  const continued = await result.json();
  expect(continued.id).not.toBe(source.id);
  await expect(
    page.getByRole("heading", { name: "Saved spots", exact: true }),
  ).toBeVisible();
  await expect(page.locator(`#job-${continued.id}`)).toBeFocused();
  let finished: any;
  await expect
    .poll(
      async () => {
        finished = (await (await request.get("/api/jobs")).json()).find(
          (j: any) => j.id === continued.id,
        );
        return finished.status;
      },
      { timeout: 30000 },
    )
    .toBe("partial");
  expect(finished.result.starting_iterations).toBe(3);
  expect(finished.result.iterations).toBe(10);
  expect(finished.can_resume).toBeTruthy();
  const original = (await (await request.get("/api/jobs")).json()).find(
    (j: any) => j.id === source.id,
  );
  expect(original.result.iterations).toBe(3);
  expect(original.sha256).toBe(originalHash);
});

test("an already solved spot suggests a tighter target and can run more than 25 extra iterations", async ({
  page,
  request,
}) => {
  const presets = await (await request.get("/api/presets")).json();
  const response = await request.post("/api/jobs", {
    data: {
      title: `Tighter continuation ${Date.now()}`,
      spot: presets[0].spot,
      options: {
        iterations: 200,
        seconds: 120,
        memory_mb: 1024,
        threads: 1,
        target_pot_fraction: 0.01,
        keep_checkpoint: true,
      },
    },
  });
  expect(response.ok()).toBeTruthy();
  const source = await response.json();
  let saved: any;
  await expect
    .poll(
      async () => {
        saved = (await (await request.get("/api/jobs")).json()).find(
          (j: any) => j.id === source.id,
        );
        return saved.status;
      },
      { timeout: 30000 },
    )
    .toBe("ready");
  await page.goto("/");
  await page.getByRole("button", { name: "Library", exact: true }).click();
  const entry = page.locator(`#job-${source.id}`);
  await entry
    .getByRole("button", { name: "Continue iterations", exact: true })
    .click();
  const form = entry.getByRole("form", { name: "Continue saved solve" });
  const target = form.getByLabel("Accuracy target (% of pot)", { exact: true });
  expect(Number(await target.inputValue())).toBeLessThan(
    saved.result.quality.exploitability_percent_starting_pot,
  );
  expect(Number(await target.inputValue())).toBeLessThan(1);
  await target.fill("1");
  await expect(form.getByRole("note")).toContainText("already met");
  await form.getByRole("button", { name: "Cancel", exact: true }).click();
  await expect(form).toHaveCount(0);
  await entry
    .getByRole("button", { name: "Continue iterations", exact: true })
    .click();
  let posts = 0;
  page.on("request", (r) => {
    if (r.method() === "POST" && r.url().endsWith("/api/jobs")) posts++;
  });
  await target.fill("0");
  await form
    .getByRole("button", { name: "Continue solve", exact: true })
    .click();
  await expect(form.getByRole("alert")).toContainText("greater than 0");
  expect(posts).toBe(0);
  await target.fill("0.0000000001");
  await expect(form.getByRole("alert")).toHaveCount(0);
  await form
    .getByLabel("Maximum additional iterations", { exact: true })
    .fill("50");
  await expect(form.getByRole("note")).toHaveCount(0);
  await form.screenshot({
    path: "/private/tmp/razz-continuation-controls.png",
  });
  const continuing = page.waitForResponse(
    (r) => r.url().endsWith("/api/jobs") && r.request().method() === "POST",
  );
  await form
    .getByRole("button", { name: "Continue solve", exact: true })
    .click();
  const started = await (await continuing).json();
  let finished: any;
  await expect
    .poll(
      async () => {
        finished = (await (await request.get("/api/jobs")).json()).find(
          (j: any) => j.id === started.id,
        );
        return finished.status;
      },
      { timeout: 30000 },
    )
    .toBe("partial");
  expect(finished.result.starting_iterations).toBe(saved.result.iterations);
  expect(finished.result.iterations).toBe(saved.result.iterations + 50);
  expect(finished.result.reason).toBe("iteration_budget");
  await expect(
    page.getByRole("heading", { name: "Saved spots", exact: true }),
  ).toBeVisible();
});

test("stop acknowledges immediately and saving hides unsafe controls", async ({
  page,
  request,
}) => {
  const presets = await (await request.get("/api/presets")).json();
  let release!: () => void;
  const gate = new Promise<void>((resolve) => {
    release = resolve;
  });
  const job = {
    id: "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaaa",
    title: "Stop acknowledgement",
    spot: presets[0].spot,
    options: {
      iterations: 500,
      seconds: 120,
      memory_mb: 1024,
      threads: 1,
      target_pot_fraction: 0.01,
    },
    status: "running",
    location: "mac",
    created: 1,
    has_policy: false,
    can_resume: true,
    bytes: 0,
    progress: { state: "solving", iterations: 27 },
  };
  await page.route("**/api/jobs", (route) => route.fulfill({ json: [job] }));
  await page.route(`**/api/jobs/${job.id}/stop`, async (route) => {
    await gate;
    job.progress.state = "saving_and_checking_policy";
    await route.fulfill({ json: { ok: true } });
  });
  await page.goto("/");
  await page.getByRole("button", { name: "Library", exact: true }).click();
  const entry = page.locator(`#job-${job.id}`);
  await entry
    .getByRole("button", { name: "Stop and save", exact: true })
    .click();
  await expect(
    entry.getByRole("button", { name: "Saving…", exact: true }),
  ).toBeDisabled();
  await expect(entry.getByRole("status")).toContainText("Stop requested");
  release();
  await expect(entry.getByRole("status")).toContainText("Writing and checking");
  await expect(
    entry.getByRole("button", { name: "Continue iterations", exact: true }),
  ).toHaveCount(0);
  await expect(
    entry.getByRole("button", { name: "Delete", exact: true }),
  ).toHaveCount(0);
  await page.reload();
  await page.getByRole("button", { name: "Library", exact: true }).click();
  await expect(
    entry.getByRole("button", { name: "Saving…", exact: true }),
  ).toBeDisabled();
});
