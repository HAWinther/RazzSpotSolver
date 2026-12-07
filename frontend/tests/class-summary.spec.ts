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
