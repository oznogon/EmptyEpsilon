// Playwright config for the Plan A static HUD prototype.
//
// The page has no build step, so any static file server works. The default
// command below uses Python's stdlib server; override with EE_STATIC_SERVER
// (for example `npx http-server ../../../web/plan-a -p 8123 -a 127.0.0.1`).
const { defineConfig } = require('@playwright/test');
const path = require('node:path');

const PORT = Number(process.env.EE_E2E_PORT || 8123);
const BASE_URL = `http://127.0.0.1:${PORT}`;
// Resolve from this config file, not the process cwd, so the webServer works
// no matter where `playwright test` is invoked from.
const STATIC_ROOT = path.resolve(__dirname, '../../../web/plan-a');

module.exports = defineConfig({
  testDir: __dirname,
  testMatch: /.*\.spec\.js$/,
  timeout: 30000,
  expect: { timeout: 5000 },
  fullyParallel: false,
  workers: 1,
  reporter: [['list']],
  use: {
    baseURL: BASE_URL,
    headless: true,
    viewport: { width: 1440, height: 1000 },
    trace: 'retain-on-failure',
    screenshot: 'only-on-failure',
  },
  webServer: {
    command:
      process.env.EE_STATIC_SERVER ||
      `python3 -m http.server ${PORT} --bind 127.0.0.1 --directory "${STATIC_ROOT}"`,
    url: `${BASE_URL}/index.html`,
    reuseExistingServer: !process.env.CI,
    timeout: 20000,
  },
});
