import { test, expect } from "@playwright/test";

test("class frequencies and optional EVs follow the displayed node", async ({
  page,
}) => {
  await page.goto("/");
  const title = `Class view ${Date.now()}`;
  await page.getByLabel("Spot name", { exact: true }).fill(title);
  await page
    .getByRole("button", { name: "Solve on this Mac", exact: true })
    .click();
  const result = page.locator("article").filter({ hasText: title });
  await result
    .getByRole("button", { name: "Browse strategy", exact: true })
    .click({ timeout: 30000 });
  const summary = page.getByLabel("Hand class summary", { exact: true });
  await expect(
    summary.getByRole("heading", { name: "By hand class", exact: true }),
  ).toBeVisible();
  const table = summary.getByRole("table", {
    name: "Strategy by hand class",
    exact: true,
  });
  await expect(table.getByRole("row", { name: /Node total/ })).toContainText(
    "100.0%",
  );
  await summary
    .getByRole("button", { name: "Compute class EVs", exact: true })
    .click();
  await expect(
    summary.getByRole("button", { name: "Class EVs computed", exact: true }),
  ).toBeDisabled();
  await expect(
    table.locator("tbody tr").first().locator("td").last(),
  ).toHaveText(/^-?\d+\.\d{3}$/);
  await expect(
    summary.getByText(/“Bricked” here means fewer than five distinct ranks/),
  ).toBeVisible();
  const grid = page.getByLabel("Private holding frequency grid", {
    exact: true,
  });
  await expect(grid.locator("button[data-holding]")).toHaveCount(91);
  await grid.locator("button[data-holding]:enabled").first().click();
  await expect(grid.getByRole("status")).toContainText(/\d+\.\d%/);
  await expect(grid.locator('button[aria-pressed="true"]')).toHaveCount(1);
  await summary.getByText("Class and EV definitions", { exact: true }).click();
  await expect(summary.getByText(/Groups are exclusive/)).toBeVisible();
  await page.screenshot({
    path: "/private/tmp/razz-hand-class-summary.png",
    fullPage: true,
  });
  await page.getByRole("button", { name: "check →", exact: true }).click();
  await expect(
    summary.getByRole("button", { name: "Compute class EVs", exact: true }),
  ).toBeVisible();
  await expect(
    summary.getByRole("button", { name: "Class EVs computed", exact: true }),
  ).toHaveCount(0);
});

test("holding triangle weights seventh-card mixes by reach and leaves zero reach grey", async ({
  page,
  request,
}) => {
  const presets = await (await request.get("/api/presets")).json();
  const job = {
    id: "bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbbbb",
    title: "Weighted triangle",
    spot: presets[0].spot,
    options: {},
    status: "ready",
    location: "mac",
    created: 1,
    bytes: 0,
    has_policy: true,
    can_resume: false,
  };
  await page.route("**/api/jobs", (route) => route.fulfill({ json: [job] }));
  await page.route(`**/api/jobs/${job.id}/browse`, (route) =>
    route.fulfill({
      json: {
        street: 7,
        actor: 0,
        actions: ["fold", "call", "raise"],
        history: "",
        terminal: false,
        draws: [],
        rows: [
          {
            holding: ["A", "2"],
            seventh: "3",
            covered: true,
            range_probability: 0.25,
            probabilities: [1, 0, 0],
          },
          {
            holding: ["A", "2"],
            seventh: "4",
            covered: true,
            range_probability: 0.75,
            probabilities: [0, 0, 1],
          },
          {
            holding: ["A", "3"],
            seventh: "4",
            covered: true,
            range_probability: 0,
            probabilities: [0, 1, 0],
          },
        ],
      },
    }),
  );
  await page.goto("/");
  await page.getByRole("button", { name: "Library", exact: true }).click();
  await page
    .getByRole("button", { name: "Browse strategy", exact: true })
    .click();
  const grid = page.getByLabel("Private holding frequency grid", {
    exact: true,
  });
  await grid.locator('[data-holding="A2"]').click();
  await expect(grid.getByRole("status")).toHaveText(
    "A2 · fold 25.0% · call 0.0% · raise 75.0%",
  );
  await grid.locator('[data-holding="A3"]').click();
  await expect(grid.getByRole("status")).toContainText(
    "Zero reach: frequencies undefined",
  );
  await expect(grid.locator('[data-holding="KK"]')).toBeDisabled();
  await grid.screenshot({ path: "/private/tmp/razz-holding-triangle.png" });
});
