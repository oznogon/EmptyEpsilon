// End-to-end tests for the Plan A static HUD prototype.
//
// These run against `EmptyEpsilon/web/plan-a/index.html` served statically and
// exercise the frozen bridge contract in docs/web/contracts.md without needing
// the wasm bridge: `?mock=1` serves a deterministic mock state.

const { test, expect } = require('@playwright/test');

const MOCK_QUERY = new URLSearchParams({
  mock: '1',
  server: 'ws://127.0.0.1:35666/ee',
  position: 'helms',
  password: 'hunter2',
}).toString();

const MOCK_URL = `/index.html?${MOCK_QUERY}`;

async function openMockHud(page) {
  const consoleErrors = [];
  page.on('console', (message) => {
    if (message.type() === 'error') consoleErrors.push(message.text());
  });
  page.on('pageerror', (error) => consoleErrors.push(String(error)));
  await page.goto(MOCK_URL);
  await expect(page.getByTestId('ship-name')).toHaveText('ISS Mockery');
  return consoleErrors;
}

// <input type="range"> cannot be filled by Playwright, so set it directly.
async function setRange(page, testId, value) {
  await page.getByTestId(testId).evaluate((element, next) => {
    element.value = String(next);
    element.dispatchEvent(new Event('input', { bubbles: true }));
  }, value);
}

async function startCommandRecorder(page) {
  await page.evaluate(() => {
    window.__cmds = [];
    window.EE.onCommand((envelope) => window.__cmds.push(envelope));
  });
}

async function lastCommand(page) {
  return page.evaluate(() => window.__cmds[window.__cmds.length - 1]);
}

test('renders HUD fields from the mock bridge state', async ({ page }) => {
  const errors = await openMockHud(page);

  await expect(page.getByTestId('connection-status')).toHaveText('connected');
  await expect(page.getByTestId('connection-dot')).toHaveAttribute('data-status', 'connected');
  await expect(page.getByTestId('bridge-mode')).toHaveText('mock');
  await expect(page.getByTestId('client-id')).toHaveText('1');

  await expect(page.getByTestId('hull-value')).toHaveText('75%');
  await expect(page.getByTestId('shield-front-value')).toHaveText('50%');
  await expect(page.getByTestId('shield-rear-value')).toHaveText('40%');
  await expect(page.getByTestId('energy-value')).toHaveText('1000');
  await expect(page.getByTestId('alert-level')).toHaveText('normal');

  await expect(page.getByTestId('hull-bar')).toHaveCSS('width', /.+/);

  const logEntries = page.getByTestId('log-list').locator('li');
  await expect(logEntries).toHaveCount(3);
  await expect(page.getByTestId('log-list')).toContainText('Mock bridge online');

  await expect(page.getByTestId('players-list').locator('[data-testid="player-item"]')).toHaveCount(3);
  await expect(page.getByTestId('players-list')).toContainText('Ada');
  await expect(page.getByTestId('players-list')).toContainText('helms');

  await expect(page.getByTestId('crew-position-option')).toHaveCount(6);
  await expect(page.getByTestId('crew-positions')).toContainText('weapons');

  const systemRows = page.getByTestId('system-power-row');
  await expect(systemRows).toHaveCount(9);
  await expect(page.getByTestId('system-power-list')).toContainText('reactor');

  expect(errors).toEqual([]);
});

test('shows server, position and password configuration from the URL', async ({ page }) => {
  await openMockHud(page);

  await expect(page.getByTestId('server-value')).toHaveText('ws://127.0.0.1:35666/ee');
  await expect(page.getByTestId('position-value')).toHaveText('helms');
  await expect(page.getByTestId('password-value')).toHaveText('*******');
  await expect(page.getByTestId('password-value')).toHaveAttribute('data-has-password', 'true');
  await expect(page.getByTestId('password-value')).not.toHaveText('hunter2');
});

test('radar canvas paints non-blank pixels', async ({ page }) => {
  await openMockHud(page);

  // Canvas is sized by CSS and drawn on a requestAnimationFrame loop.
  await expect.poll(async () => page.evaluate(() => {
    const canvas = document.querySelector('[data-testid="radar-canvas"]');
    if (!canvas) return 0;
    const context = canvas.getContext('2d');
    const { data } = context.getImageData(0, 0, canvas.width, canvas.height);
    let painted = 0;
    for (let index = 3; index < data.length; index += 4) {
      if (data[index] > 0) painted += 1;
    }
    return painted;
  })).toBeGreaterThan(1000);

  const stats = await page.evaluate(() => {
    const canvas = document.querySelector('[data-testid="radar-canvas"]');
    const context = canvas.getContext('2d');
    const { data } = context.getImageData(0, 0, canvas.width, canvas.height);
    const colors = new Set();
    let painted = 0;
    for (let index = 0; index < data.length; index += 4) {
      if (data[index + 3] === 0) continue;
      painted += 1;
      colors.add(`${data[index]},${data[index + 1]},${data[index + 2]}`);
    }
    return { width: canvas.width, height: canvas.height, painted, colors: colors.size };
  });

  expect(stats.width).toBeGreaterThan(100);
  expect(stats.height).toBeGreaterThan(100);
  expect(stats.painted).toBeGreaterThan(1000);
  expect(stats.colors).toBeGreaterThan(2);
});

test('impulse button sends the contract envelope', async ({ page }) => {
  await openMockHud(page);
  await startCommandRecorder(page);

  await setRange(page, 'impulse-input', 0.6);
  await expect(page.getByTestId('impulse-value')).toHaveText('0.60');
  await page.getByTestId('btn-impulse').click();

  await expect.poll(() => page.evaluate(() => window.__cmds.length)).toBe(1);
  expect(await lastCommand(page)).toEqual({ cmd: 'impulse', value: 0.6 });

  // The envelope is also recorded through window.EE.history.
  expect(await page.evaluate(() => window.EE.history.at(-1).envelope))
    .toEqual({ cmd: 'impulse', value: 0.6 });
  await expect(page.getByTestId('last-command')).toContainText('"cmd":"impulse"');
});

test('rotate, shields, power and fire send contract envelopes', async ({ page }) => {
  await openMockHud(page);
  await startCommandRecorder(page);

  await page.getByTestId('rotate-input').fill('90');
  await page.getByTestId('btn-rotate').click();
  await expect.poll(() => page.evaluate(() => window.__cmds.length)).toBe(1);
  expect(await lastCommand(page)).toEqual({ cmd: 'rotate', value: 90 });

  // Mock state starts with shields up, so toggling sends false.
  await page.getByTestId('btn-shields').click();
  await expect.poll(() => page.evaluate(() => window.__cmds.length)).toBe(2);
  expect(await lastCommand(page)).toEqual({ cmd: 'shields', value: false });
  await expect(page.getByTestId('shields-state')).toHaveText('down');

  await page.locator('[data-testid="crew-position-option"][data-position="engineering"]').click();
  await expect(page.locator('[data-position-panel="power"]')).toBeVisible();
  await page.getByTestId('power-system-select').selectOption('reactor');
  await setRange(page, 'power-value-input', 2.4);
  await expect(page.getByTestId('power-value')).toHaveText('80%');
  await page.getByTestId('btn-power').click();
  await expect.poll(() => page.evaluate(() => window.__cmds.length)).toBe(4);
  expect(await lastCommand(page)).toEqual({ cmd: 'power', system: 'reactor', value: 2.4 });

  await page.locator('[data-testid="crew-position-option"][data-position="weapons"]').click();
  await expect(page.locator('[data-position-panel="weapons"]')).toBeVisible();
  await page.getByTestId('fire-tube-select').selectOption('4');
  await page.getByTestId('fire-angle-input').fill('45');
  await page.getByTestId('btn-fire').click();
  await expect.poll(() => page.evaluate(() => window.__cmds.length)).toBe(6);
  expect(await lastCommand(page)).toEqual({ cmd: 'fire', tube: 4, target_angle: 45 });
});

test('impulse supports reverse thrust and power supports 0-300%', async ({ page }) => {
  await openMockHud(page);
  await startCommandRecorder(page);

  await expect(page.getByTestId('impulse-input')).toHaveAttribute('min', '-1');
  await expect(page.getByTestId('impulse-input')).toHaveAttribute('max', '1');
  await setRange(page, 'impulse-input', -0.55);
  await expect(page.getByTestId('impulse-value')).toHaveText('-0.55');
  await page.getByTestId('btn-impulse').click();
  expect(await lastCommand(page)).toEqual({ cmd: 'impulse', value: -0.55 });

  await page.locator('[data-testid="crew-position-option"][data-position="engineering"]').click();
  await expect(page.locator('[data-position-panel="power"]')).toBeVisible();
  await expect(page.getByTestId('power-value-input')).toHaveAttribute('max', '3');
  await setRange(page, 'power-value-input', 3);
  expect(await page.getByTestId('power-value').textContent()).toBe('100%');
  await page.getByTestId('btn-power').click();
  expect((await lastCommand(page)).value).toBe(3);
});

test('tube dropdown follows the bridge tube list', async ({ page }) => {
  await openMockHud(page);
  const optionCount = await page.getByTestId('fire-tube-select').locator('option').count();
  expect(optionCount).toBe(5);
  await expect(page.getByTestId('fire-tube-select')).toContainText('Tube 5');
});

test('radar orientation toggles between heading-up and north-up', async ({ page }) => {
  await openMockHud(page);
  await expect(page.getByTestId('radar-mode-toggle')).toHaveText('Heading up');
  // Facing east, a contact to the east is ahead and must project upward
  // (negative y in EmptyEpsilon's +Y-down world).
  const headingPoint = await page.evaluate(() => window.EE.projectRadarPoint(1, 0, 90, 'heading'));
  expect(headingPoint.x).toBeCloseTo(0, 6);
  expect(headingPoint.y).toBeCloseTo(-1, 6);
  expect(await page.evaluate(() => window.EE.projectRadarPoint(1, 0, 90, 'north')))
    .toEqual({ x: 1, y: 0 });

  // Facing north, a contact behind (south, +y) stays behind (positive y).
  expect(await page.evaluate(() => window.EE.projectRadarPoint(0, 1, 0, 'heading')))
    .toEqual({ x: 0, y: 1 });

  await page.getByTestId('radar-mode-toggle').click();
  await expect(page.getByTestId('radar-mode-toggle')).toHaveText('North up');
  expect(await page.evaluate(() => window.EE.radarMode)).toBe('north');
});

test('rejects commands outside the whitelist', async ({ page }) => {
  await openMockHud(page);

  const response = await page.evaluate(() => window.EE.sendCommand({ cmd: 'eval', code: '1+1' }));
  expect(response).toEqual({ ok: false, error: 'unsupported' });

  // Non-JSON input is also rejected without throwing.
  const badJson = await page.evaluate(() => window.EE.sendCommand('{not json'));
  expect(badJson.ok).toBe(false);
});

test('supported crew positions switch control panels', async ({ page }) => {
  await openMockHud(page);

  await expect(page.locator('[data-position-panel="helm"]')).toBeVisible();
  await expect(page.locator('[data-position-panel="weapons"]')).toBeHidden();

  await page.locator('[data-testid="crew-position-option"][data-position="weapons"]').click();
  await expect(page.getByTestId('position-value')).toHaveText('weapons');
  await expect(
    page.locator('[data-testid="crew-position-option"][data-position="weapons"]'),
  ).toHaveAttribute('data-selected', 'true');
  await expect(page.locator('[data-position-panel="helm"]')).toBeHidden();
  await expect(page.locator('[data-position-panel="weapons"]')).toBeVisible();

  await page.locator('[data-testid="crew-position-option"][data-position="engineering"]').click();
  await expect(page.locator('[data-position-panel="power"]')).toBeVisible();
  await expect(page.locator('[data-position-panel="weapons"]')).toBeHidden();
});

test('unsupported crew positions are disabled and do not send commands', async ({ page }) => {
  await openMockHud(page);
  await startCommandRecorder(page);

  const science = page.locator('[data-testid="crew-position-option"][data-position="science"]');
  await expect(science).toBeDisabled();
  await expect(science).toHaveAttribute('data-supported', 'false');
  await science.evaluate((element) => element.click());
  expect(await page.evaluate(() => window.__cmds.length)).toBe(0);
});
