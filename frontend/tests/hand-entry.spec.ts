import { test, expect } from "@playwright/test";

test("enter third street, propagate assumptions, solve and browse", async ({
  page,
}) => {
  await page.goto("/");
  await page.getByRole("button", { name: "Enter hand", exact: true }).click();
  const hand = page.getByLabel("Hand entry", { exact: true });
  await hand.getByLabel("Hand bet_cap", { exact: true }).fill("1");
  for (const [seat, pair] of [
    [1, "A3"],
    [2, "A4"],
  ] as const) {
    await hand
      .getByLabel(`Hand seat ${seat} starting rule`)
      .selectOption("custom");
    const panel = hand.locator(".range-panel").filter({
      has: page.getByRole("heading", {
        name: `Seat ${seat} · hidden two-card range`,
        exact: true,
      }),
    });
    await panel.getByText("Weighted text editor", { exact: true }).click();
    await panel
      .getByLabel(`Seat ${seat} range text`, { exact: true })
      .fill(`${pair}: 1`);
    await panel
      .getByRole("button", { name: "Apply text range", exact: true })
      .click();
  }
  for (const action of ["bring in", "complete", "call", "bet", "call"]) {
    await hand.getByRole("button", { name: action, exact: true }).click();
  }
  await expect(
    hand.getByText("Committed: Seat 1 = 9, Seat 2 = 9. Pot: 18 chips.", {
      exact: true,
    }),
  ).toBeVisible();
  await hand
    .getByLabel("Action 5 filter", { exact: true })
    .selectOption("three_card_low");
  await hand.getByLabel("Action 5 ceiling", { exact: true }).selectOption("8");
  await hand
    .getByRole("button", { name: "Generate fifth-street ranges", exact: true })
    .click();
  await expect(
    hand.getByRole("heading", { name: "Assumption-based ranges", exact: true }),
  ).toBeVisible();
  await hand
    .getByRole("button", { name: "Use fifth-street spot", exact: true })
    .click();
  await expect(
    page.getByText(/Assumption-based ranges · editable below/),
  ).toBeVisible();
  await expect(
    page.getByLabel("Seat 1 committed chips", { exact: true }),
  ).toBeDisabled();
  await expect(
    page.getByLabel("Seat 1 committed chips", { exact: true }),
  ).toHaveValue("9");
  // Propagated ranges remain editable with the existing grid.
  const propagated = page.locator(".range-panel:visible").first();
  await propagated.getByRole("button", { name: "A3", exact: true }).click();
  await propagated
    .getByLabel("Seat 1 selected weight", { exact: true })
    .fill("0.75");
  await expect(
    propagated.getByLabel("Seat 1 selected weight", { exact: true }),
  ).toHaveValue("0.75");
  await page
    .getByRole("button", { name: "Estimate resources", exact: true })
    .click();
  await expect(
    page.getByText(/information sets · numeric tables/),
  ).toBeVisible();
  const title = `Hand review ${Date.now()}`;
  await page.getByLabel("Spot name", { exact: true }).fill(title);
  await page
    .getByRole("button", { name: "Solve on this Mac", exact: true })
    .click();
  const result = page.locator("article").filter({ hasText: title });
  await result
    .getByRole("button", { name: "Browse strategy", exact: true })
    .click({ timeout: 30000 });
  await expect(
    page.locator(".panel:visible").getByText(/Street 5 · Seat/),
  ).toBeVisible();
  await page.screenshot({
    path: "/private/tmp/razz-hand-entry-strategy.png",
    fullPage: true,
  });
});

test("door suit ties, undo and changed cards update the legal line", async ({
  page,
}) => {
  await page.goto("/");
  await page.getByRole("button", { name: "Enter hand", exact: true }).click();
  const hand = page.getByLabel("Hand entry", { exact: true });
  await hand.getByLabel("Hand seat 1 door").fill("Kc");
  await hand.getByLabel("Hand seat 2 door").fill("Ks");
  await expect(
    hand.getByText("Street 3 · Seat 2 to act:", { exact: true }),
  ).toBeVisible();
  await hand.getByRole("button", { name: "bring in", exact: true }).click();
  await hand.getByRole("button", { name: "fold", exact: true }).click();
  await expect(hand.getByText(/hand ended in a fold/)).toBeVisible();
  await expect(
    hand.getByRole("button", {
      name: "Generate fifth-street ranges",
      exact: true,
    }),
  ).toBeDisabled();
  await hand
    .getByRole("button", { name: "Undo last action", exact: true })
    .click();
  await expect(
    hand.getByRole("button", { name: "call", exact: true }),
  ).toBeVisible();
  await hand.getByLabel("Hand seat 1 fourth").fill("8c");
  await expect(
    hand.getByRole("button", { name: "bring in", exact: true }),
  ).toBeVisible();
  await expect(
    hand.getByRole("button", { name: "Undo last action", exact: true }),
  ).toHaveCount(0);
  await page.screenshot({
    path: "/private/tmp/razz-hand-entry.png",
    fullPage: true,
  });
});
