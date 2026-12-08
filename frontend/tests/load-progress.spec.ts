import { test, expect } from "@playwright/test";

for (const view of ["practice", "strategy"] as const) {
  test(`${view} shows decoded progress, quality verification and clears the loader`, async ({
    page,
    request,
  }) => {
    const presets = await (await request.get("/api/presets")).json();
    const created = await request.post("/api/jobs", {
      data: {
        title: `Loading feedback ${Date.now()}`,
        spot: presets[0].spot,
        options: { iterations: 100, seconds: 120, memory_mb: 1024, threads: 1 },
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
      .toBe("ready");
    // A real session/strategy. Only the progress presentation and response timing
    // are controlled; native progress and HTTP concurrency have separate real tests.
    let release!: () => void;
    const held = new Promise<void>((resolve) => {
      release = resolve;
    });
    let phase = {
      stage: "reading_strategy",
      completed: 16 * 1024 ** 2,
      total: 64 * 1024 ** 2,
    };
    let polls = 0;
    await page.route("**/load-progress", async (route) => {
      polls++;
      await route.fulfill({ json: phase });
    });
    await page.route(
      view === "practice" ? "**/api/sessions" : "**/browse",
      async (route) => {
        const response = await route.fetch();
        await held;
        await route.fulfill({ response });
      },
    );
    try {
      await page.goto("/");
      await page.getByRole("button", { name: "Library", exact: true }).click();
      await page
        .locator(`#job-${job.id}`)
        .getByRole("button", {
          name: view === "practice" ? "Practise" : "Browse strategy",
          exact: true,
        })
        .click();
      if (view === "practice")
        await page
          .getByRole("button", { name: "New hand", exact: true })
          .click();
      const progress = page.getByRole("progressbar", {
        name: "Strategy loading progress",
      });
      await expect(progress).toHaveAttribute("value", "25");
      await expect(
        page.getByLabel("Strategy loading", { exact: true }),
      ).toContainText("16.0 / 64.0 MiB decoded");
      phase = { ...phase, completed: 48 * 1024 ** 2 };
      await expect(progress).toHaveAttribute("value", "75");
      await page
        .getByLabel("Strategy loading", { exact: true })
        .screenshot({ path: `/private/tmp/razz-${view}-load-progress.png` });
      phase = { stage: "checking_quality", completed: 0, total: 0 };
      await expect(
        page
          .getByRole("status")
          .filter({ hasText: "Verifying solution quality" }),
      ).toBeVisible();
      await expect(progress).not.toHaveAttribute("value");
      release();
      await expect(
        page.getByLabel("Strategy loading", { exact: true }),
      ).toHaveCount(0);
      if (view === "practice")
        await expect(
          page
            .locator('[data-player="opponent"]')
            .getByRole("img", { name: "Hidden card", exact: true }),
        ).toHaveCount(2);
      if (view === "strategy")
        await expect(
          page.getByLabel("Private holding frequency grid", { exact: true }),
        ).toBeVisible();
      const stopped = polls;
      await page.waitForTimeout(700);
      expect(polls).toBe(stopped);
    } finally {
      release();
    }
  });
}
