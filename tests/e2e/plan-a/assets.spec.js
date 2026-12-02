// End-to-end tests for the Plan A lazy asset loader (web/plan-a/assets.js).
//
// The manifest and every asset are mocked with Playwright route interception,
// so these tests run without the real asset tree. The harness page installs a
// minimal `Module.FS` that records writes.

const { test, expect } = require('@playwright/test');
const { createHash } = require('node:crypto');

const HARNESS_URL = '/assets-test.html';

const sha256 = (text) => createHash('sha256').update(text).digest('hex');

const CORE_FILES = {
  'resources/core/alpha.txt': 'alpha\n',
  'resources/core/beta.txt': 'beta\n',
};
const GUI_FILES = {
  'resources/gui/gamma.txt': 'gamma\n',
};
const ALL_FILES = { ...CORE_FILES, ...GUI_FILES };

function makeGroup(id, files) {
  const entries = Object.entries(files).map(([path, body]) => ({
    path,
    size: Buffer.byteLength(body),
    sha256: sha256(body),
  }));
  return {
    id,
    files: entries,
    bytes: entries.reduce((sum, entry) => sum + entry.size, 0),
  };
}

function makeManifest(groups = [
  makeGroup('core', CORE_FILES),
  makeGroup('gui', GUI_FILES),
]) {
  return { version: 1, groups };
}

function groupBytes(files) {
  return Object.values(files).reduce((sum, body) => sum + Buffer.byteLength(body), 0);
}

/**
 * Intercept the manifest and every `/resources/...` file.
 *
 * @returns {{manifestRequests: string[], fileRequests: string[]}}
 */
async function mockAssets(page, options = {}) {
  const {
    manifest = makeManifest(),
    files = ALL_FILES,
    overrides = {},
  } = options;
  const manifestRequests = [];
  const fileRequests = [];

  await page.route('**/assets/manifest.json', (route) => {
    manifestRequests.push(new URL(route.request().url()).pathname);
    return route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify(manifest),
    });
  });

  await page.route('**/resources/**', (route) => {
    const pathname = new URL(route.request().url()).pathname;
    fileRequests.push(pathname);
    const path = pathname.replace(/^\//, '');
    const override = overrides[pathname] || overrides[path];
    if (override) return override(route);
    const body = files[path];
    if (body === undefined) {
      return route.fulfill({ status: 404, body: 'not found' });
    }
    return route.fulfill({ status: 200, body });
  });

  return { manifestRequests, fileRequests };
}

async function openHarness(page) {
  const pageErrors = [];
  page.on('pageerror', (error) => pageErrors.push(String(error)));
  await page.goto(HARNESS_URL);
  await page.waitForFunction(() => window.__ready === true);
  return pageErrors;
}

async function runLoader(page, groupId = 'core') {
  return page.evaluate(async (id) => {
    window.loader = window.__createLoader();
    return window.loader.ensureGroup(id);
  }, groupId);
}

test('core group fetches the manifest and only core files', async ({ page }) => {
  const requests = await mockAssets(page);
  await openHarness(page);

  const result = await page.evaluate(async () => {
    const events = [];
    const loader = window.__createLoader();
    const summary = await loader.ensureGroup('core', {
      onProgress: (event) => events.push(event),
    });
    return { summary, events };
  });

  expect(result.summary).toEqual({
    group: 'core',
    files: 2,
    bytes: groupBytes(CORE_FILES),
    cached: 0,
  });

  expect(requests.manifestRequests).toEqual(['/assets/manifest.json']);
  expect(requests.fileRequests).toEqual([
    '/resources/core/alpha.txt',
    '/resources/core/beta.txt',
  ]);

  // Progress covers every file and ends with a done event.
  const fileEvents = result.events.filter((event) => event.phase === 'file');
  expect(fileEvents.map((event) => event.path)).toEqual([
    'resources/core/alpha.txt',
    'resources/core/beta.txt',
  ]);
  expect(fileEvents.map((event) => event.loaded)).toEqual([1, 2]);
  expect(fileEvents.every((event) => event.total === 2)).toBe(true);
  expect(fileEvents.every((event) => event.fromCache === false)).toBe(true);
  expect(result.events.at(-1)).toMatchObject({
    phase: 'done',
    loaded: 2,
    total: 2,
    bytes: groupBytes(CORE_FILES),
    cached: 0,
  });
});

test('loader writes files into the Emscripten FS at manifest paths', async ({ page }) => {
  await mockAssets(page);
  await openHarness(page);
  await runLoader(page);

  const state = await page.evaluate(() => ({
    writes: window.__fsWrites,
    dirs: window.__fsDirs,
  }));

  expect(Object.keys(state.writes).sort()).toEqual([
    '/resources/core/alpha.txt',
    '/resources/core/beta.txt',
  ]);
  expect(state.writes['/resources/core/alpha.txt'].text).toBe('alpha\n');
  expect(state.writes['/resources/core/beta.txt'].text).toBe('beta\n');
  expect(state.writes['/resources/core/alpha.txt'].size).toBe(6);
  expect(state.dirs).toContain('/resources/core');

  // The GUI group was not requested, so the GUI file is not installed.
  expect(state.writes['/resources/gui/gamma.txt']).toBeUndefined();
});

test('a second ensureGroup is served from Cache Storage without requests', async ({ page }) => {
  const requests = await mockAssets(page);
  await openHarness(page);

  await page.evaluate(async () => {
    window.loader = window.__createLoader();
    window.firstResult = await window.loader.ensureGroup('core');
  });

  expect(requests.manifestRequests).toHaveLength(1);
  expect(requests.fileRequests).toHaveLength(2);

  const cacheKeys = await page.evaluate(async () => {
    const cache = await caches.open('ee-assets-v1');
    return (await cache.keys()).map((request) => request.url);
  });
  expect(cacheKeys).toHaveLength(2);
  expect(cacheKeys.every((url) => url.startsWith('https://ee-assets.invalid/ee-assets-v1/sha256/'))).toBe(true);

  // The second load must not touch the network at all.
  requests.manifestRequests.length = 0;
  requests.fileRequests.length = 0;
  const second = await page.evaluate(() => window.loader.ensureGroup('core'));

  expect(requests.manifestRequests).toEqual([]);
  expect(requests.fileRequests).toEqual([]);
  expect(second).toEqual({
    group: 'core',
    files: 2,
    bytes: groupBytes(CORE_FILES),
    cached: 2,
  });
});

test('a SHA-256 mismatch rejects the group and writes nothing', async ({ page }) => {
  const body = CORE_FILES['resources/core/alpha.txt'];
  const manifest = makeManifest([{
    id: 'core',
    files: [{
      path: 'resources/core/alpha.txt',
      size: Buffer.byteLength(body),
      sha256: sha256('tampered content'),
    }],
    bytes: Buffer.byteLength(body),
  }]);

  await mockAssets(page, {
    manifest,
    files: { 'resources/core/alpha.txt': body },
  });
  await openHarness(page);

  const error = await page.evaluate(async () => {
    const loader = window.__createLoader();
    try {
      await loader.ensureGroup('core');
      return null;
    } catch (caught) {
      return { name: caught.name, code: caught.code, message: caught.message };
    }
  });

  expect(error).not.toBeNull();
  expect(error.name).toBe('AssetError');
  expect(error.code).toBe('hash-mismatch');
  expect(error.message).toContain('resources/core/alpha.txt');
  expect(error.message).toContain('SHA-256 mismatch');

  const fsWrites = await page.evaluate(() => Object.keys(window.__fsWrites));
  expect(fsWrites).toEqual([]);

  const cacheKeys = await page.evaluate(async () => {
    const cache = await caches.open('ee-assets-v1');
    return (await cache.keys()).length;
  });
  expect(cacheKeys).toBe(0);
});

test('a 404 rejects the group with a clear HTTP error', async ({ page }) => {
  const body = CORE_FILES['resources/core/alpha.txt'];
  const manifest = makeManifest([{
    id: 'core',
    files: [{
      path: 'resources/core/alpha.txt',
      size: Buffer.byteLength(body),
      sha256: sha256(body),
    }],
    bytes: Buffer.byteLength(body),
  }]);

  await mockAssets(page, {
    manifest,
    files: { 'resources/core/alpha.txt': body },
    overrides: {
      'resources/core/alpha.txt': (route) => route.fulfill({ status: 404, body: 'missing' }),
    },
  });
  await openHarness(page);

  const error = await page.evaluate(async () => {
    const loader = window.__createLoader();
    try {
      await loader.ensureGroup('core');
      return null;
    } catch (caught) {
      return { name: caught.name, code: caught.code, status: caught.status, message: caught.message };
    }
  });

  expect(error).not.toBeNull();
  expect(error.code).toBe('http-error');
  expect(error.status).toBe(404);
  expect(error.message).toContain('resources/core/alpha.txt');
  expect(error.message).toContain('HTTP 404');

  const fsWrites = await page.evaluate(() => Object.keys(window.__fsWrites));
  expect(fsWrites).toEqual([]);
});

test('an aborted download rejects with the aborted code', async ({ page }) => {
  const body = CORE_FILES['resources/core/alpha.txt'];
  const manifest = makeManifest([{
    id: 'core',
    files: [{
      path: 'resources/core/alpha.txt',
      size: Buffer.byteLength(body),
      sha256: sha256(body),
    }],
    bytes: Buffer.byteLength(body),
  }]);

  await mockAssets(page, {
    manifest,
    files: { 'resources/core/alpha.txt': body },
    overrides: {
      'resources/core/alpha.txt': async (route) => {
        // Let the abort win the race, then answer (a no-op if cancelled).
        await new Promise((resolve) => setTimeout(resolve, 300));
        await route.fulfill({ status: 200, body }).catch(() => {});
      },
    },
  });
  await openHarness(page);

  const resultPromise = page.evaluate(async () => {
    const controller = new AbortController();
    window.__abortAssets = () => controller.abort();
    const loader = window.__createLoader();
    try {
      await loader.ensureGroup('core', { signal: controller.signal });
      return null;
    } catch (caught) {
      return { name: caught.name, code: caught.code, message: caught.message };
    }
  });

  await page.waitForTimeout(75);
  await page.evaluate(() => window.__abortAssets());

  const error = await resultPromise;
  expect(error).not.toBeNull();
  expect(error.name).toBe('AssetError');
  expect(error.code).toBe('aborted');

  const fsWrites = await page.evaluate(() => Object.keys(window.__fsWrites));
  expect(fsWrites).toEqual([]);
});

test('a missing manifest rejects with manifest-unavailable', async ({ page }) => {
  await page.route('**/assets/manifest.json', (route) => route.fulfill({ status: 404, body: 'nope' }));
  await openHarness(page);

  const error = await page.evaluate(async () => {
    const loader = window.__createLoader();
    try {
      await loader.ensureGroup('core');
      return null;
    } catch (caught) {
      return { code: caught.code, status: caught.status, message: caught.message };
    }
  });

  expect(error).not.toBeNull();
  expect(error.code).toBe('manifest-unavailable');
  expect(error.status).toBe(404);
  expect(error.message).toContain('HTTP 404');
});
