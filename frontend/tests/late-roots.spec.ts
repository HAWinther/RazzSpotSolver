import { test, expect } from "@playwright/test";

test("review a hand facing sixth and seventh street bets", async ({ page }) => {
  await page.goto("/");
  await page.getByRole("button", { name: "Enter hand", exact: true }).click();
  const hand = page.getByLabel("Hand entry", { exact: true });
  await hand.getByLabel("Hand bet_cap", { exact: true }).fill("1");
  await hand.getByLabel("Hand seat 1 sixth", { exact: true }).fill("Jc");
  await hand.getByLabel("Hand seat 2 sixth", { exact: true }).fill("Qh");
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
  for (const action of [
    "bring in",
    "complete",
    "call",
    "bet",
    "call",
    "check",
    "check",
    "bet",
  ]) {
    await hand.getByRole("button", { name: action, exact: true }).click();
  }
  await expect(
    hand.getByText("Committed: Seat 1 = 9, Seat 2 = 17. Pot: 26 chips.", {
      exact: true,
    }),
  ).toBeVisible();
  for (const street of [6, 7]) {
    if (street === 7) {
      await page
        .getByRole("button", { name: "Enter hand", exact: true })
        .click();
      await hand.getByRole("button", { name: "call", exact: true }).click();
      await hand.getByRole("button", { name: "bet", exact: true }).click();
    }
    const word = street === 6 ? "sixth" : "seventh";
    await hand
      .getByRole("button", {
        name: `Generate ${word}-street ranges`,
        exact: true,
      })
      .click();
    await hand
      .getByRole("button", { name: `Use ${word}-street spot`, exact: true })
      .click();
    await expect(page.getByLabel("Review street", { exact: true })).toHaveValue(
      String(street),
    );
    await expect(
      page.getByLabel("Review street", { exact: true }),
    ).toBeDisabled();
    if (street === 7) {
      await expect(
        page.getByRole("heading", {
          name: "Seat 1 · seventh-street private range",
          exact: true,
        }),
      ).toBeVisible();
      await page
        .getByLabel("Seat 1 private seventh range", { exact: true })
        .selectOption("T");
    }
    const title = `Facing ${word} ${Date.now()}`;
    await page.getByLabel("Spot name", { exact: true }).fill(title);
    await page
      .getByRole("button", { name: "Solve on this Mac", exact: true })
      .click();
    const result = page.locator("article").filter({ hasText: title });
    await result
      .getByRole("button", { name: "Browse strategy", exact: true })
      .click({ timeout: 30000 });
    await expect(
      page
        .locator(".panel:visible")
        .getByText(new RegExp(`Street ${street} · Seat`)),
    ).toBeVisible();
    await expect(
      page.getByRole("button", { name: "call →", exact: true }),
    ).toBeVisible();
    if (street === 7) {
      await page
        .getByText("Detailed holding frequencies", { exact: true })
        .click();
      await expect(
        page.getByRole("columnheader", {
          name: "Private seventh",
          exact: true,
        }),
      ).toBeVisible();
      await page
        .getByLabel("Acting player’s private seventh card")
        .selectOption("T");
      await expect(
        page
          .getByRole("table", { name: "Private holding strategy", exact: true })
          .locator("tbody tr"),
      ).toHaveCount(1);
    }
  }
  await page.screenshot({
    path: "/private/tmp/razz-seventh-facing.png",
    fullPage: true,
  });
});

test("manual root actions count chips once and reset", async ({ page }) => {
  await page.goto("/");
  await page.getByRole("button", { name: "Root: check", exact: true }).click();
  await page.getByRole("button", { name: "Root: bet", exact: true }).click();
  await expect(
    page.getByLabel("Seat 1 committed chips", { exact: true }),
  ).toHaveValue("17");
  await expect(
    page.getByText("Seat 2 to act · legal actions: fold, call.", {
      exact: true,
    }),
  ).toBeVisible();
  await page
    .getByRole("button", { name: "Reset root actions", exact: true })
    .click();
  await expect(
    page.getByLabel("Seat 1 committed chips", { exact: true }),
  ).toHaveValue("9");
});

test("root controls honor presets after dead-card removal", async ({
  page,
}) => {
  await page.goto("/");
  await page.getByLabel("Preset", { exact: true }).selectOption("wheel");
  await page.getByLabel("Known dead ranks", { exact: true }).fill("AAAA");
  await page.getByRole("button", { name: "Root: check", exact: true }).click();
  await page.getByRole("button", { name: "Root: bet", exact: true }).click();
  await expect(
    page.getByLabel("Seat 1 committed chips", { exact: true }),
  ).toHaveValue("17");
  await expect(
    page.getByText("Seat 2 to act · legal actions: fold, call, raise.", {
      exact: true,
    }),
  ).toBeVisible();
});
