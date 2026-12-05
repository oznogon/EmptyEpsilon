// PWA shell cache. The package script replaces the build id placeholder with
// a build hash so a new client creates a new cache and retires the old shell.
const CACHE_VERSION = '__EE_BUILD_ID__';
const CACHE_PREFIX = 'ee-pwa-';
const CACHE_NAME = CACHE_PREFIX + CACHE_VERSION;

const SHELL = [
  './launcher.html',
  './launcher.css',
  './launcher.js',
  './client.html',
  './render.html',
  './pwa.js',
  './bootstrap.js',
  './assets.js',
  './app.js',
  './bridge.js',
  './theme.js',
  './ui.js',
  './radar.js',
  './screens/common.js',
  './screens/controls.js',
  './screens/menu.js',
  './screens/helm.js',
  './screens/weapons.js',
  './screens/science.js',
  './screens/engineering.js',
  './screens/powermanagement.js',
  './screens/relay.js',
  './screens/tactical.js',
  './screens/operations.js',
  './screens/singlepilot.js',
  './screens/weapon-stations.js',
  './screens/damagecontrol.js',
  './screens/database.js',
  './screens/dockingbay.js',
  './screens/strategicmap.js',
  './screens/comms.js',
  './screens/shiplog.js',
  './screens/radar.js',
  './screens/targetanalysis.js',
  './screens/briefing.js',
  './screens/drones.js',
  './screens/spectator.js',
  './style.css',
  './manifest.json',
  './icons/icon-192.png',
  './icons/icon-512.png',
  './icons/icon-maskable-512.png',
  './icons/apple-touch-icon.png',
  './assets/manifest.json',
];

const SHELL_PATHS = new Set(SHELL.map((path) => new URL(path, self.registration.scope).pathname));

self.addEventListener('install', (event) => {
  event.waitUntil((async () => {
    const cache = await caches.open(CACHE_NAME);
    // Best effort: a missing optional shell file must not make the PWA
    // uninstallable. The wasm bundle is cached lazily on first use.
    await Promise.allSettled(SHELL.map((url) => cache.add(url)));
    await self.skipWaiting();
  })());
});

self.addEventListener('activate', (event) => {
  event.waitUntil((async () => {
    const keys = await caches.keys();
    await Promise.all(
      keys
        .filter((key) => key.startsWith(CACHE_PREFIX) && key !== CACHE_NAME)
        .map((key) => caches.delete(key)),
    );
    await self.clients.claim();
  })());
});

async function cacheMatch(request) {
  const cache = await caches.open(CACHE_NAME);
  return (await cache.match(request, { ignoreSearch: true }))
    || (await caches.match(request, { ignoreSearch: true }));
}

async function networkFirst(request) {
  const cache = await caches.open(CACHE_NAME);
  try {
    const response = await fetch(request);
    if (response.ok) await cache.put(request, response.clone());
    return response;
  } catch (error) {
    const cached = await cacheMatch(request);
    if (cached) return cached;
    throw error;
  }
}

async function staleWhileRevalidate(request) {
  const cache = await caches.open(CACHE_NAME);
  const cached = await cache.match(request);
  const network = fetch(request)
    .then(async (response) => {
      if (response.ok) await cache.put(request, response.clone());
      return response;
    })
    .catch(() => null);
  return cached || (await network) || Response.error();
}

self.addEventListener('fetch', (event) => {
  const request = event.request;
  if (request.method !== 'GET') return;

  const url = new URL(request.url);
  if (url.origin !== self.location.origin) return;

  // WebSocket traffic never reaches a service worker, but do not interfere
  // with Caddy's /ee endpoint or non-static API paths.
  if (url.pathname.endsWith('/ee')) return;
  if (url.pathname.startsWith('/exec.lua')
    || url.pathname.startsWith('/get.lua')
    || url.pathname.startsWith('/set.lua')) return;

  if (request.mode === 'navigate') {
    event.respondWith(networkFirst(request));
    return;
  }

  if (url.pathname.endsWith('/EmptyEpsilon.js')
    || url.pathname.endsWith('/EmptyEpsilon.wasm')) {
    // Always prefer the freshly packaged wasm/JS while online so a rebuilt
    // client is picked up immediately instead of after a second reload.
    event.respondWith(networkFirst(request));
    return;
  }

  if (SHELL_PATHS.has(url.pathname)
    || url.pathname.endsWith('/assets/manifest.json')) {
    event.respondWith(staleWhileRevalidate(request));
  }
});
