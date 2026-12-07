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
  const result = await continuedResponse;
  expect(result.ok()).toBeTruthy();
  const payload = result.request().postDataJSON();
  expect(payload.resume_job).toBe(source.id);
  expect(payload.spot).toEqual(saved.spot);
  expect(payload.options).toEqual(saved.options);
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
  expect(finished.result.iterations).toBe(6);
  expect(finished.can_resume).toBeTruthy();
  const original = (await (await request.get("/api/jobs")).json()).find(
    (j: any) => j.id === source.id,
  );
  expect(original.result.iterations).toBe(3);
  expect(original.sha256).toBe(originalHash);
});
