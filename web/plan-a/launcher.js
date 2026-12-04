const STORAGE_KEY = 'ee.pwa.config';
// Server passwords are never written to the URL (history, proxy logs, Referer).
// The render page reads this per-tab value instead; sessionStorage is scoped to
// the tab and survives reloads, so reconnect after a refresh still works.
const PASSWORD_KEY = 'ee.server_password';
const LANGUAGE_RE = /^[A-Za-z]{2,8}(?:_[A-Za-z0-9]{2,8})?$/;

const form = document.getElementById('launch-form');
const serverInput = document.getElementById('server');
const portInput = document.getElementById('port');
const positionInput = document.getElementById('position');
const passwordInput = document.getElementById('password');
const shipInput = document.getElementById('ship');
const autoConnectInput = document.getElementById('autoconnect');
const langInput = document.getElementById('lang');
const errorNode = document.getElementById('error');
const installButton = document.getElementById('install');

let deferredInstallPrompt = null;

function splitServer(value) {
  const raw = (value || '').trim();
  if (!raw) return { host: '', port: '' };
  const withScheme = /^[A-Za-z][A-Za-z0-9+.-]*:\/\//.test(raw);
  const candidate = withScheme ? raw : `https://${raw}`;
  try {
    const url = new URL(candidate);
    return { host: url.hostname, port: url.port || '' };
  } catch (error) {
    return { host: raw, port: '' };
  }
}

// The game socket normally shares the page's origin, so when the page is
// served on a non-default port (for example the Caddy front end on :8443) a
// bare host name must not fall back to wss://...:443. Only inherit the port
// when the entered host is the host serving this page.
function inheritPagePort(hostname) {
  const pagePort = window.location.port;
  if (!pagePort) return '';
  if (hostname.toLowerCase() !== window.location.hostname.toLowerCase()) return '';
  return pagePort;
}

function buildServerUrl(hostValue, portValue) {
  let host = (hostValue || '').trim();
  if (!host) throw new Error('Enter the server domain or IP address.');
  if (/\s/.test(host)) throw new Error('The server address cannot contain spaces.');

  const suppliedPort = (portValue || '').trim();
  if (suppliedPort && (!/^\d+$/.test(suppliedPort)
    || Number(suppliedPort) < 1 || Number(suppliedPort) > 65535)) {
    throw new Error('The port must be a number from 1 to 65535.');
  }

  const scheme = window.location.protocol === 'https:' ? 'wss' : 'ws';

  if (/^[A-Za-z][A-Za-z0-9+.-]*:\/\//.test(host)) {
    const url = new URL(host);
    if (url.protocol === 'http:') url.protocol = 'ws:';
    else if (url.protocol === 'https:') url.protocol = 'wss:';
    else if (url.protocol !== 'ws:' && url.protocol !== 'wss:') {
      throw new Error('Use a ws://, wss://, http://, or https:// server address.');
    }
    if (suppliedPort) url.port = suppliedPort;
    else if (!url.port) url.port = inheritPagePort(url.hostname);
    if (!url.pathname || url.pathname === '/') url.pathname = '/ee';
    return url.toString();
  }

  host = host.replace(/^\/+|\/+$/g, '');
  const hasPort = /:\d+$/.test(host) || /^\[[^\]]+\]:\d+$/.test(host);
  if (suppliedPort && !hasPort) {
    host += `:${suppliedPort}`;
  } else if (!hasPort) {
    const pagePort = inheritPagePort(host.replace(/^\[|\]$/g, ''));
    if (pagePort) host += `:${pagePort}`;
  }
  return `${scheme}://${host}/ee`;
}

function loadSavedConfig() {
  try {
    return JSON.parse(window.localStorage.getItem(STORAGE_KEY) || '{}') || {};
  } catch (error) {
    return {};
  }
}

function saveConfig(config) {
  try {
    window.localStorage.setItem(STORAGE_KEY, JSON.stringify(config));
  } catch (error) {
    // Private browsing or a storage policy can disable localStorage; launching
    // still works for this page load.
  }
}

function applyConfig(config) {
  serverInput.value = config.server || '';
  portInput.value = config.port || '';
  if (config.position) positionInput.value = config.position;
  langInput.value = config.lang || '';
  shipInput.value = config.ship || '';
  autoConnectInput.checked = config.autoconnect === true || config.autoconnect === '1';
}

function configFromQuery() {
  const params = new URLSearchParams(window.location.search);
  const split = splitServer(params.get('server') || '');
  const config = {
    server: split.host,
    port: params.get('port') || split.port,
    position: params.get('position') || '',
    lang: params.get('lang') || '',
    ship: params.get('ship') || '',
    autoconnect: params.get('autoconnect') === '1',
  };
  if (!config.server && !config.port && !config.position && !config.lang
    && !config.ship && !config.autoconnect) return null;
  return config;
}

function launch() {
  errorNode.textContent = '';
  try {
    const server = buildServerUrl(serverInput.value, portInput.value);
    const position = positionInput.value;
    const lang = langInput.value.trim();
    if (lang && !LANGUAGE_RE.test(lang)) {
      throw new Error('Language must look like fr, de, or en_GB.');
    }

    const ship = shipInput.value.trim();
    const autoconnect = autoConnectInput.checked;
    const config = {
      server: serverInput.value.trim(),
      port: portInput.value.trim(),
      position,
      lang,
      ship,
      autoconnect,
    };
    saveConfig(config);

    const target = new URL('render.html', window.location.href);
    const password = passwordInput.value;
    try {
      if (password) window.sessionStorage.setItem(PASSWORD_KEY, password);
      else window.sessionStorage.removeItem(PASSWORD_KEY);
    } catch (error) {
      // Private browsing or a storage policy can disable sessionStorage. The
      // server password cannot be passed through the URL, so launching without
      // it is the safe failure mode.
      if (password) throw new Error('This browser blocks session storage, so the server password cannot be passed securely.');
    }
    target.search = new URLSearchParams({
      wasm: '1',
      gui: '1',
      assets: 'required',
      server,
      position,
      ...(lang ? { lang } : {}),
      ...(ship ? { ship } : {}),
      ...(autoconnect ? { autoconnect: '1' } : {}),
    }).toString();
    window.location.assign(target);
  } catch (error) {
    errorNode.textContent = error.message || String(error);
  }
}

const queryConfig = configFromQuery();
applyConfig(queryConfig || loadSavedConfig());
if (queryConfig) saveConfig(queryConfig);

form.addEventListener('submit', (event) => {
  event.preventDefault();
  launch();
});

if (window.matchMedia('(display-mode: standalone)').matches
  || window.matchMedia('(display-mode: fullscreen)').matches) {
  installButton.hidden = true;
}

window.addEventListener('beforeinstallprompt', (event) => {
  event.preventDefault();
  deferredInstallPrompt = event;
  installButton.hidden = false;
});

installButton.addEventListener('click', async () => {
  if (!deferredInstallPrompt) return;
  deferredInstallPrompt.prompt();
  await deferredInstallPrompt.userChoice;
  deferredInstallPrompt = null;
  installButton.hidden = true;
});

window.addEventListener('appinstalled', () => {
  deferredInstallPrompt = null;
  installButton.hidden = true;
});

const registryStatus = document.getElementById('registry-status');
const serverList = document.getElementById('server-list');
const refreshRegistry = document.getElementById('refresh-registry');

function parseRegistry(text) {
  const servers = [];
  for (const rawLine of text.split(/\r?\n/)) {
    const line = rawLine.trim();
    if (!line) continue;
    const match = line.match(/^([^:]+):(\d+):(\d+):(.*)$/);
    if (!match) continue;
    const port = Number(match[2]);
    if (!Number.isInteger(port) || port < 1 || port > 65535) continue;
    servers.push({
      address: match[1],
      port: String(port),
      version: Number(match[3]),
      name: match[4].trim() || match[1],
    });
  }
  return servers;
}

async function loadRegistry() {
  refreshRegistry.disabled = true;
  registryStatus.textContent = 'Loading registry...';
  serverList.replaceChildren();
  try {
    const response = await fetch('./master-list', { cache: 'no-store' });
    if (!response.ok) throw new Error(`HTTP ${response.status}`);
    const servers = parseRegistry(await response.text());
    if (servers.length === 0) {
      registryStatus.textContent = 'No public servers are registered right now.';
      return;
    }
    registryStatus.textContent = `${servers.length} server${servers.length === 1 ? '' : 's'} found. Select one to fill the address fields.`;
    for (const server of servers) {
      const item = document.createElement('li');
      const button = document.createElement('button');
      button.type = 'button';
      const name = document.createElement('strong');
      name.textContent = server.name;
      const detail = document.createElement('span');
      detail.textContent = `${server.address}:${server.port}  ·  version ${server.version}`;
      button.append(name, detail);
      button.addEventListener('click', () => {
        serverInput.value = server.address;
        portInput.value = server.port;
        serverInput.focus();
      });
      item.append(button);
      serverList.append(item);
    }
  } catch (error) {
    registryStatus.textContent = 'Public registry unavailable. Enter the server address manually.';
    console.warn('registry unavailable:', error);
  } finally {
    refreshRegistry.disabled = false;
  }
}

refreshRegistry.addEventListener('click', loadRegistry);
loadRegistry();
