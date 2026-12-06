import { defineConfig } from "@playwright/test";
export default defineConfig({
  testDir: "./tests",
  workers: 1,
  timeout: 60000,
  use: {
    baseURL: process.env.RAZZ_BROWSER_BASE || "http://127.0.0.1:8788",
    headless: true,
    launchOptions: {
      executablePath:
        process.env.RAZZ_CHROME ||
        "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome",
    },
  },
});
