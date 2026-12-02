const STORAGE_KEY = 'ee.pwa.config';
const LANGUAGE_RE = /^[A-Za-z]{2,8}(?:_[A-Za-z0-9]{2,8})?$/;

const form = document.getElementById('launch-form');
const serverInput = document.getElementById('server');
const portInput = document.getElementById('port');
const positionInput = document.getElementById('position');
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
    if (!url.pathname || url.pathname === '/') url.pathname = '/ee';
    return url.toString();
  }

  host = host.replace(/^\/+|\/+$/g, '');
  const hasPort = /:\d+$/.test(host) || /^\[[^\]]+\]:\d+$/.test(host);
  if (suppliedPort && !hasPort) host += `:${suppliedPort}`;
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
}

function configFromQuery() {
  const params = new URLSearchParams(window.location.search);
  const split = splitServer(params.get('server') || '');
  const config = {
    server: split.host,
    port: params.get('port') || split.port,
    position: params.get('position') || '',
    lang: params.get('lang') || '',
  };
  if (!config.server && !config.port && !config.position && !config.lang) return null;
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

    const config = {
      server: serverInput.value.trim(),
      port: portInput.value.trim(),
      position,
      lang,
    };
    saveConfig(config);

    const target = new URL('render.html', window.location.href);
    target.search = new URLSearchParams({
      wasm: '1',
      gui: '1',
      assets: 'required',
      server,
      position,
      ...(lang ? { lang } : {}),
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
