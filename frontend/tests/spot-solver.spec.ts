import { test, expect } from "@playwright/test";
test("build, solve, browse and practise a full-deck conditional spot", async ({
  page,
}) => {
  await page.goto("/");
  await expect(
    page.getByRole("heading", { name: "Spot solver", exact: true }),
  ).toBeVisible();
  await page
    .locator("details")
    .first()
    .getByText("Weighted text editor", { exact: true })
    .click();
  await page.getByLabel("Seat 1 range text", { exact: true }).fill("A3: 1");
  await page
    .getByRole("button", { name: "Apply text range", exact: true })
    .first()
    .click();
  const title = `Browser test ${Date.now()}`;
  await page.getByLabel("Spot name", { exact: true }).fill(title);
  await page
    .getByRole("button", { name: "Estimate resources", exact: true })
    .click();
  await expect(
    page.getByText(/information sets · numeric tables/),
  ).toBeVisible();
  await page
    .getByRole("button", { name: "Solve on this Mac", exact: true })
    .click();
  const entry = page.locator("article").filter({ hasText: title });
  await expect(entry).toBeFocused();
  await expect(entry.locator(".solve-notice")).toBeInViewport();
  await expect(
    entry.getByRole("button", { name: "Browse strategy", exact: true }),
  ).toBeVisible({ timeout: 30000 });
  await expect(entry.locator(".solve-notice")).toContainText("Solve finished");
  await entry
    .getByRole("button", { name: "Browse strategy", exact: true })
    .click();
  await expect(
    page.locator(".panel:visible").getByText(/Street 5 · Seat/),
  ).toBeVisible();
  await page.getByText("Detailed holding frequencies", { exact: true }).click();
  await expect(
    page.getByRole("columnheader", { name: "Hidden holding" }),
  ).toBeVisible();
  await page
    .getByRole("button", { name: "Practise", exact: true })
    .first()
    .click();
  await page.getByRole("button", { name: "New hand", exact: true }).click();
  await expect(page.getByText("Seat 1 · You", { exact: true })).toBeVisible();
  await page.getByRole("button", { name: "Show advice", exact: true }).click();
  await expect(
    page.getByRole("columnheader", { name: "EV (chips)", exact: true }),
  ).toBeVisible();
  await page.screenshot({
    path: "/private/tmp/razz-product-practice.png",
    fullPage: true,
  });
});

test("solve input errors are brought into view from the bottom of the setup", async ({
  page,
}) => {
  await page.setViewportSize({ width: 1280, height: 720 });
  await page.goto("/");
  await page.getByLabel("Seat 1 board", { exact: true }).fill("K");
  await page
    .getByRole("button", { name: "Solve on this Mac", exact: true })
    .click();
  const error = page.getByRole("alert");
  await expect(error).toContainText("Fifth needs three exposed ranks");
  await expect(error).toBeInViewport();
  await expect(error).toBeFocused();
});
