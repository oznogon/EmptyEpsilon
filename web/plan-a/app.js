// Plan A static HUD prototype.
//
// Reads ?server=&position=&mock=1 from the URL and the server password from
// sessionStorage (never the URL), then renders the frozen bridge state shape
// from docs/web/contracts.md ("Bridge JSON (Plan A)").
//
// The native bridge, when present, is reached through one of:
//   * Module.eeBridge = { getState(), sendCommand(json) }   (JS glue)
//   * Module.ccall / Module.cwrap exporting a JSON string:
//       ee_bridge_get_state() -> JSON string
//       ee_bridge_send_command(json) -> JSON string
//   * aliases ee_get_state_json / ee_send_command
// Without a bridge (or with ?mock=1) a deterministic mock state is served.

const BRIDGE_VERSION = 1;

const params = new URLSearchParams(window.location.search);
function sessionPassword() {
  try {
    return window.sessionStorage.getItem('ee.server_password') || '';
  } catch (error) {
    return '';
  }
}
const config = {
  server: params.get('server') || '',
  position: params.get('position') || '',
  password: sessionPassword(),
  mock: params.get('mock') === '1',
};

const CREW_POSITION_ORDER = [
  'captain', 'helms', 'weapons', 'engineering', 'science', 'relay',
  'operations', 'tactical', 'damagecontrol', 'power', 'database', 'probe',
];

const DEFAULT_SYSTEMS = [
  'reactor', 'beamweapons', 'missileweapons', 'maneuver', 'impulse',
  'warp', 'jumpdrive', 'frontshield', 'rearshield',
];

const FACTION_COLORS = {
  friendly: '#35c66b',
  hostile: '#ff4d5e',
  neutral: '#ffd166',
  unknown: '#9aa5b1',
};

// Plan A ships three control surfaces. Other crew positions are shown but
// disabled rather than silently changing the server assignment.
const SUPPORTED_POSITIONS = {
  helms: 'helm',
  singlepilot: 'helm',
  weapons: 'weapons',
  tactical: 'weapons',
  beamweapons: 'weapons',
  missileweapons: 'weapons',
  engineering: 'power',
  'engineering+': 'power',
  damagecontrol: 'power',
  powermanagement: 'power',
};

const RADAR_MODE_KEY = 'ee.plan-a.radar-mode';
const RADAR_MODES = ['heading', 'north'];
let radarMode = 'heading';
try {
  const stored = window.localStorage.getItem(RADAR_MODE_KEY);
  if (RADAR_MODES.includes(stored)) radarMode = stored;
} catch (error) {
  // localStorage can be unavailable in private/strict contexts.
}

const els = {};
for (const node of document.querySelectorAll('[data-testid]')) {
  els[node.dataset.testid] = node;
}

const byTestId = (id) => document.querySelector(`[data-testid="${id}"]`);

// ---------------------------------------------------------------------------
// Mock state
// ---------------------------------------------------------------------------

function createMockState() {
  return {
    version: BRIDGE_VERSION,
    status: 'connected',
    client_id: 1,
    ship: 'ISS Mockery',
    position: config.position || 'helms',
    hull: 0.75,
    shields: { front: 0.5, rear: 0.4 },
    energy: 1000.0,
    energy_max: 1000.0,
    alert: 'normal',
    time: 12.5,
    radar: [
      { x: 1500, y: -900, faction: 'friendly', size: 14 },
      { x: -2200, y: 400, faction: 'friendly', size: 11 },
      { x: 900, y: 1800, faction: 'friendly', size: 12 },
      { x: -1600, y: -1300, faction: 'hostile', size: 20 },
      { x: 2600, y: 1100, faction: 'hostile', size: 17 },
      { x: 400, y: -2400, faction: 'neutral', size: 15 },
      { x: -3000, y: 2100, faction: 'unknown', size: 9 },
    ],
    log: [
      'Welcome aboard, helms officer.',
      'Mock bridge online (contract v1).',
      'All systems nominal.',
    ],
    // Not in the frozen state object yet; see README contract gaps.
    players: [
      { id: 1, name: 'Ada', position: 'helms' },
      { id: 2, name: 'Bishop', position: 'weapons' },
      { id: 3, name: 'Cass', position: 'engineering' },
    ],
    crew_positions: ['captain', 'helms', 'weapons', 'engineering', 'science', 'relay'],
    systems: {
      reactor: 3.0,
      beamweapons: 2.4,
      missileweapons: 2.4,
      maneuver: 3.0,
      impulse: 1.8,
      warp: 0.0,
      jumpdrive: 0.0,
      frontshield: 3.0,
      rearshield: 2.7,
    },
    tubes: [
      { index: 0, state: 'loaded', type_loaded: 1 },
      { index: 1, state: 'loaded', type_loaded: 1 },
      { index: 2, state: 'empty', type_loaded: -1 },
      { index: 3, state: 'loading', type_loaded: -1 },
      { index: 4, state: 'empty', type_loaded: -1 },
    ],
    radar_range: 4000,
    heading: 0,
    impulse: 0.0,
    shields_enabled: true,
    selected_position: config.position || 'helms',
  };
}

const mockState = createMockState();
const mockStartedAt = performance.now();

function tickMock() {
  const now = performance.now();
  mockState.time = 12.5 + (now - mockStartedAt) / 1000;
}

function cloneState(state) {
  return JSON.parse(JSON.stringify(state));
}

// ---------------------------------------------------------------------------
// Native bridge adapter
// ---------------------------------------------------------------------------

const GET_STATE_EXPORTS = ['ee_bridge_get_state', 'ee_get_state_json'];
const SEND_COMMAND_EXPORTS = ['ee_bridge_send_command', 'ee_send_command'];

function detectNativeBridge() {
  const Module = globalThis.Module;
  if (!Module || config.mock) return null;

  if (Module.eeBridge && typeof Module.eeBridge.getState === 'function') {
    return {
      kind: 'native',
      getState() {
        const raw = Module.eeBridge.getState();
        return typeof raw === 'string' ? JSON.parse(raw) : raw;
      },
      sendCommand(json) {
        const raw = Module.eeBridge.sendCommand(json);
        if (typeof raw === 'string') return raw ? JSON.parse(raw) : { ok: true };
        return raw || { ok: true };
      },
    };
  }

  if (typeof Module.ccall !== 'function' && typeof Module.cwrap !== 'function') {
    return null;
  }

  // Probe the state entry point once; a missing export throws and is skipped.
  for (const name of GET_STATE_EXPORTS) {
    try {
      const raw = Module.ccall(name, 'string', [], []);
      if (typeof raw === 'string') {
        return {
          kind: 'native',
          getState() {
            const current = Module.ccall(name, 'string', [], []);
            return JSON.parse(current);
          },
          sendCommand(json) {
            return callSendExport(Module, json);
          },
        };
      }
    } catch (error) {
      // Export absent or not ready yet; try the next candidate.
    }
  }

  return null;
}

function callSendExport(Module, json) {
  let lastError = null;
  for (const name of SEND_COMMAND_EXPORTS) {
    try {
      const raw = Module.ccall(name, 'string', ['string'], [json]);
      if (typeof raw !== 'string') continue;
      return raw ? JSON.parse(raw) : { ok: true };
    } catch (error) {
      lastError = error;
    }
  }
  return { ok: false, error: 'bridge-send-failed', detail: String(lastError || '') };
}

const nativeBridge = detectNativeBridge();
const mode = nativeBridge ? 'native' : (config.mock ? 'mock' : 'offline');

function offlineState() {
  return {
    version: BRIDGE_VERSION,
    status: 'disconnected',
    client_id: 0,
    ship: '',
    position: config.position || '',
    hull: 0,
    shields: { front: 0, rear: 0 },
    energy: 0,
    energy_max: 0,
    alert: 'normal',
    time: 0,
    tubes: [],
    radar: [],
    log: ['No native bridge detected. Add ?mock=1 for the demo state.'],
  };
}

function getState() {
  if (nativeBridge) {
    try {
      return nativeBridge.getState();
    } catch (error) {
      window.dispatchEvent(new CustomEvent('ee-bridge-error', { detail: String(error) }));
      return offlineState();
    }
  }
  if (!config.mock) return offlineState();
  tickMock();
  return cloneState(mockState);
}

// ---------------------------------------------------------------------------
// Command validation and dispatch
// ---------------------------------------------------------------------------

const COMMAND_VALIDATORS = {
  impulse(envelope) {
    return typeof envelope.value === 'number' && Number.isFinite(envelope.value)
      ? null : 'value must be a number';
  },
  rotate(envelope) {
    return typeof envelope.value === 'number' && Number.isFinite(envelope.value)
      ? null : 'value must be a number';
  },
  shields(envelope) {
    return typeof envelope.value === 'boolean' ? null : 'value must be a boolean';
  },
  power(envelope) {
    if (typeof envelope.system !== 'string' || !envelope.system) return 'system must be a string';
    return typeof envelope.value === 'number' && Number.isFinite(envelope.value)
      ? null : 'value must be a number';
  },
  fire(envelope) {
    if (!Number.isInteger(envelope.tube) || envelope.tube < 0) return 'tube must be a non-negative integer';
    return typeof envelope.target_angle === 'number' && Number.isFinite(envelope.target_angle)
      ? null : 'target_angle must be a number';
  },
  position(envelope) {
    return typeof envelope.value === 'string' && envelope.value ? null : 'value must be a position string';
  },
};

function validateEnvelope(envelope) {
  if (!envelope || typeof envelope !== 'object' || Array.isArray(envelope)) {
    return 'envelope must be an object';
  }
  const validator = COMMAND_VALIDATORS[envelope.cmd];
  if (!validator) return 'unsupported';
  return validator(envelope);
}

const commandListeners = new Set();
const commandHistory = [];

function emitCommand(envelope, response) {
  const record = { envelope, response, at: new Date().toISOString() };
  commandHistory.push(record);
  if (commandHistory.length > 50) commandHistory.shift();
  for (const listener of commandListeners) {
    try {
      listener(record.envelope, record.response);
    } catch (error) {
      // A broken listener must not break command dispatch.
    }
  }
}

function mockSendCommand(envelope) {
  const error = validateEnvelope(envelope);
  if (error) return { ok: false, error: 'unsupported' };

  switch (envelope.cmd) {
    case 'impulse':
      mockState.impulse = clamp(envelope.value, -1, 1);
      mockState.log.push(`impulse set to ${mockState.impulse.toFixed(2)}`);
      break;
    case 'rotate':
      mockState.heading = ((envelope.value % 360) + 360) % 360;
      mockState.log.push(`heading set to ${mockState.heading.toFixed(0)} deg`);
      break;
    case 'shields':
      mockState.shields_enabled = envelope.value;
      mockState.log.push(`shields ${envelope.value ? 'up' : 'down'}`);
      break;
    case 'power':
      mockState.systems[envelope.system] = clamp(envelope.value, 0, 3);
      mockState.log.push(`${envelope.system} power set to ${Math.round(clamp(envelope.value, 0, 3) / 3 * 100)}%`);
      break;
    case 'fire':
      mockState.log.push(`tube ${envelope.tube} fired at ${envelope.target_angle.toFixed(0)} deg`);
      break;
    case 'position':
      mockState.selected_position = envelope.value;
      mockState.position = envelope.value;
      mockState.log.push(`crew position set to ${envelope.value}`);
      break;
    default:
      return { ok: false, error: 'unsupported' };
  }
  if (mockState.log.length > 60) mockState.log.splice(0, mockState.log.length - 60);
  return { ok: true, cmd: envelope.cmd };
}

function sendCommand(command) {
  let envelope;
  try {
    envelope = typeof command === 'string' ? JSON.parse(command) : command;
  } catch (error) {
    return { ok: false, error: 'invalid-json' };
  }

  if (validateEnvelope(envelope)) {
    return { ok: false, error: 'unsupported' };
  }

  let response;
  if (nativeBridge) {
    try {
      response = nativeBridge.sendCommand(JSON.stringify(envelope));
    } catch (error) {
      response = { ok: false, error: 'bridge-error', detail: String(error) };
    }
  } else if (config.mock) {
    response = mockSendCommand(envelope);
  } else {
    response = { ok: false, error: 'not-connected' };
  }

  emitCommand(envelope, response);
  showLastCommand(envelope, response);
  // Force the next animation frame to pick up the new bridge state promptly.
  lastPollAt = -Infinity;
  return response;
}

// ---------------------------------------------------------------------------
// window.EE
// ---------------------------------------------------------------------------

window.EE = {
  bridgeVersion: BRIDGE_VERSION,
  mode,
  config: { ...config, password: undefined },
  getState,
  sendCommand,
  projectRadarPoint,
  get radarMode() { return radarMode; },
  setRadarMode,
  onCommand(listener) {
    commandListeners.add(listener);
    return () => commandListeners.delete(listener);
  },
  get history() {
    return commandHistory.map((entry) => ({ envelope: entry.envelope, response: entry.response }));
  },
};

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

function clamp(value, min, max) {
  return Math.min(max, Math.max(min, value));
}

function pct(value) {
  if (typeof value !== 'number' || !Number.isFinite(value)) return '--';
  return `${Math.round(clamp(value, 0, 1) * 100)}%`;
}

function num(value, digits = 0) {
  if (typeof value !== 'number' || !Number.isFinite(value)) return '--';
  return value.toFixed(digits);
}

function text(value, fallback = '--') {
  return value === undefined || value === null || value === '' ? fallback : String(value);
}

function setTestId(id, value) {
  const node = byTestId(id);
  if (node) node.textContent = value;
}

function setBar(id, ratio) {
  const node = byTestId(id);
  if (!node) return;
  const safe = typeof ratio === 'number' && Number.isFinite(ratio) ? clamp(ratio, 0, 1) : 0;
  node.style.width = `${Math.round(safe * 100)}%`;
}

// ---------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------

// The bridge is polled at ~10 Hz; radar animation uses the frame clock so the
// sweep stays smooth without one ccall per animation frame.
const POLL_INTERVAL_MS = 100;
let cachedState = null;
let lastPollAt = -Infinity;

function pollState() {
  const now = performance.now();
  if (!cachedState || now - lastPollAt >= POLL_INTERVAL_MS) {
    cachedState = getState();
    lastPollAt = now;
  }
  return cachedState;
}

let lastLogSignature = '';
let lastPlayersSignature = '';
let lastCrewSignature = '';
let lastSystemsSignature = '';
let lastStatus = null;
let lastImpulseState = null;

function renderStaticConfig() {
  setTestId('bridge-mode', mode);
  setTestId('bridge-version', String(BRIDGE_VERSION));
  setTestId('server-value', config.server || 'not set');
  setTestId('password-value', config.password ? '*'.repeat(Math.min(config.password.length, 12)) : 'none');
  if (els['password-value']) {
    els['password-value'].dataset.hasPassword = config.password ? 'true' : 'false';
    els['password-value'].title = config.password ? `${config.password.length} characters` : 'no password';
  }
  const rotate = els['rotate-input'];
  if (rotate) rotate.value = '0';
}

function renderState(state, frameSeconds = performance.now() / 1000) {
  const status = text(state.status, 'disconnected');
  const statusLabel = state.error ? `${status}: ${state.error}` : status;
  if (statusLabel !== lastStatus) {
    lastStatus = statusLabel;
    setTestId('connection-status', statusLabel);
    if (els['connection-dot']) {
      els['connection-dot'].dataset.status = state.error ? 'error' : status;
    }
  }

  setTestId('ship-name', text(state.ship, 'No ship'));
  setTestId('position-value', text(state.selected_position || state.position || config.position));

  setTestId('client-id', text(state.client_id));
  setTestId('mission-time', `${num(state.time, 1)} s`);

  setTestId('hull-value', pct(state.hull));
  setBar('hull-bar', state.hull);

  const shields = state.shields || {};
  setTestId('shield-front-value', pct(shields.front));
  setTestId('shield-rear-value', pct(shields.rear));
  setBar('shield-front-bar', shields.front);
  setBar('shield-rear-bar', shields.rear);

  setTestId('energy-value', num(state.energy, 0));
  if (els['energy-value']) {
    els['energy-value'].title = typeof state.energy_max === 'number'
      ? `${num(state.energy, 0)} / ${num(state.energy_max, 0)}`
      : '';
  }

  const heading = typeof state.heading === 'number' && Number.isFinite(state.heading)
    ? ((state.heading % 360) + 360) % 360
    : 0;
  const rotate = els['rotate-input'];
  if (rotate && document.activeElement !== rotate) {
    rotate.value = String(Math.round(heading));
  }

  const alert = text(state.alert, 'normal');
  if (els['alert-level']) {
    els['alert-level'].textContent = alert;
    els['alert-level'].dataset.alert = alert;
  }

  if (typeof state.impulse === 'number' && state.impulse !== lastImpulseState) {
    // Only refresh the slider when the bridge changed the value, so local
    // dragging is not overwritten by the next render tick.
    lastImpulseState = state.impulse;
    const impulse = clamp(state.impulse, -1, 1);
    if (els['impulse-input']) els['impulse-input'].value = String(impulse);
    setTestId('impulse-value', impulse.toFixed(2));
  }
  if (typeof state.shields_enabled === 'boolean') {
    setTestId('shields-state', state.shields_enabled ? 'up' : 'down');
    if (els['btn-shields']) els['btn-shields'].setAttribute('aria-pressed', String(state.shields_enabled));
  }

  renderLog(state.log);
  renderPlayers(state.players, state);
  renderCrewPositions(state.crew_positions, state);
  renderSystems(state.systems);
  renderTubes(state.tubes);
  renderControlPanels(state.selected_position || state.position || config.position);
  drawRadar(state, frameSeconds);
}

function renderLog(log) {
  const entries = Array.isArray(log) ? log : [];
  const signature = entries.join('\u0000');
  if (signature === lastLogSignature) return;
  lastLogSignature = signature;
  const list = byTestId('log-list');
  if (!list) return;
  list.textContent = '';
  // Newest first: the mock appends, the bridge log is chronological.
  for (const entry of entries.slice(-40).reverse()) {
    const li = document.createElement('li');
    li.textContent = text(entry);
    list.appendChild(li);
  }
}

function renderPlayers(players, state) {
  const list = Array.isArray(players) && players.length
    ? players
    : (state.client_id ? [{ id: state.client_id, name: state.ship || 'Player', position: state.position }] : []);
  const signature = JSON.stringify(list);
  if (signature === lastPlayersSignature) return;
  lastPlayersSignature = signature;

  const node = byTestId('players-list');
  if (!node) return;
  node.textContent = '';
  for (const player of list) {
    const li = document.createElement('li');
    li.className = 'player-item';
    li.dataset.testid = 'player-item';
    li.dataset.playerId = String(player.id);

    const name = document.createElement('span');
    name.dataset.testid = 'player-name';
    name.textContent = text(player.name || player.ship, `player ${player.id}`);

    const position = document.createElement('span');
    position.className = 'player-position';
    position.dataset.testid = 'player-position';
    position.textContent = text(player.position, 'idle');

    li.append(name, position);
    node.appendChild(li);
  }
}

function renderControlPanels(position) {
  const panel = SUPPORTED_POSITIONS[position];
  for (const node of document.querySelectorAll('[data-position-panel]')) {
    const key = node.dataset.positionPanel;
    if (key === 'placeholder') {
      node.hidden = Boolean(panel);
    } else {
      node.hidden = key !== panel;
    }
  }
}

function renderCrewPositions(positions, state) {
  const offered = Array.isArray(positions) && positions.length
    ? positions.map((entry) => (typeof entry === 'string' ? entry : entry && entry.id)).filter(Boolean)
    : CREW_POSITION_ORDER;
  const selected = state.selected_position || state.position || config.position || '';
  const signature = `${offered.join('|')}::${selected}`;
  if (signature === lastCrewSignature) return;
  lastCrewSignature = signature;

  const node = byTestId('crew-positions');
  if (!node) return;
  node.textContent = '';
  for (const id of offered) {
    const supported = Boolean(SUPPORTED_POSITIONS[id]);
    const button = document.createElement('button');
    button.type = 'button';
    button.className = 'chip';
    button.dataset.testid = 'crew-position-option';
    button.dataset.position = id;
    button.dataset.selected = String(id === selected);
    button.dataset.supported = String(supported);
    button.setAttribute('role', 'option');
    button.setAttribute('aria-selected', String(id === selected));
    button.textContent = id;
    if (!supported) {
      button.disabled = true;
      button.title = `No Plan A controls for ${id}`;
    } else {
      button.addEventListener('click', () => {
        const response = sendCommand({ cmd: 'position', value: id });
        if (response && response.ok) {
          mockState.selected_position = id;
          state.selected_position = id;
          lastCrewSignature = '';
          renderCrewPositions(positions, state);
          renderControlPanels(id);
          setTestId('position-value', id);
        }
      });
    }
    node.appendChild(button);
  }
}

function systemList(systems) {
  if (systems && typeof systems === 'object' && !Array.isArray(systems)) {
    return Object.keys(systems);
  }
  return DEFAULT_SYSTEMS;
}

function renderSystems(systems) {
  const list = systemList(systems);
  const signature = list.join('|');
  const node = byTestId('system-power-list');
  if (!node) return;

  if (signature !== lastSystemsSignature) {
    lastSystemsSignature = signature;
    node.textContent = '';
    for (const id of list) {
      const row = document.createElement('div');
      row.className = 'power-row';
      row.dataset.testid = 'system-power-row';
      row.dataset.system = id;

      const name = document.createElement('span');
      name.className = 'power-name';
      name.textContent = id;

      const value = document.createElement('span');
      value.className = 'power-value';
      value.dataset.testid = 'system-power-value';
      value.dataset.system = id;

      const bar = document.createElement('div');
      bar.className = 'power-bar';
      const fill = document.createElement('div');
      bar.appendChild(fill);
      row.append(name, value, bar);
      node.appendChild(row);
    }

    const select = byTestId('power-system-select');
    if (select) {
      select.textContent = '';
      for (const id of list) {
        const option = document.createElement('option');
        option.value = id;
        option.textContent = id;
        select.appendChild(option);
      }
      syncPowerInput();
    }
  }

  for (const id of list) {
    const value = systems && typeof systems === 'object' ? systems[id] : undefined;
    const readout = node.querySelector(`[data-system="${id}"] .power-value`);
    const fill = node.querySelector(`[data-system="${id}"] .power-bar > div`);
    const ratio = clamp(typeof value === 'number' ? value / 3 : 0, 0, 1);
    if (readout) readout.textContent = `${Math.round(ratio * 100)}%`;
    if (fill) fill.style.width = `${Math.round(ratio * 100)}%`;
  }
}

let lastTubeSignature = '';
function renderTubes(tubes) {
  const list = Array.isArray(tubes) ? tubes : [];
  const signature = list.map((tube) => `${tube.index}:${tube.state}:${tube.type_loaded}`).join('|');
  if (signature === lastTubeSignature) return;
  lastTubeSignature = signature;

  const select = byTestId('fire-tube-select');
  const fire = byTestId('btn-fire');
  if (!select) return;
  const previous = select.value;
  select.textContent = '';
  if (list.length === 0) {
    const option = document.createElement('option');
    option.value = '';
    option.textContent = 'no tubes';
    select.appendChild(option);
    select.disabled = true;
    if (fire) fire.disabled = true;
    return;
  }
  for (const tube of list) {
    const option = document.createElement('option');
    option.value = String(tube.index);
    option.textContent = `Tube ${Number(tube.index) + 1} (${tube.state || 'unknown'})`;
    select.appendChild(option);
  }
  select.disabled = false;
  if (fire) fire.disabled = false;
  if (previous && list.some((tube) => String(tube.index) === previous)) select.value = previous;
}

function currentSystems() {
  const state = getState();
  return state.systems && typeof state.systems === 'object' ? state.systems : {};
}

function syncPowerInput() {
  const select = byTestId('power-system-select');
  if (!select) return;
  const systems = currentSystems();
  const value = systems[select.value];
  const input = byTestId('power-value-input');
  const readout = byTestId('power-value');
  if (typeof value === 'number' && input) input.value = String(clamp(value, 0, 3));
  if (readout && input) readout.textContent = `${Math.round(clamp(Number(input.value), 0, 3) / 3 * 100)}%`;
}

// ---------------------------------------------------------------------------
// Radar
// ---------------------------------------------------------------------------

function projectRadarPoint(x, y, headingDeg, mode) {
  // EmptyEpsilon world coordinates have +Y downward, matching screen space.
  // Heading-up mode rotates the world by -heading so the ship's bow points up.
  if (mode !== 'heading') return { x, y };
  const heading = (headingDeg || 0) * (Math.PI / 180);
  return {
    x: x * Math.cos(heading) + y * Math.sin(heading),
    y: -x * Math.sin(heading) + y * Math.cos(heading),
  };
}

function setRadarMode(mode) {
  radarMode = RADAR_MODES.includes(mode) ? mode : 'heading';
  try {
    window.localStorage.setItem(RADAR_MODE_KEY, radarMode);
  } catch (error) {
    // Ignore storage failures; the toggle still works for this page.
  }
  const button = byTestId('radar-mode-toggle');
  if (button) button.textContent = radarMode === 'heading' ? 'Heading up' : 'North up';
}

function drawRadar(state, frameSeconds = performance.now() / 1000) {
  const canvas = byTestId('radar-canvas');
  if (!canvas) return;

  const rect = canvas.getBoundingClientRect();
  const dpr = window.devicePixelRatio || 1;
  const width = Math.max(1, Math.round((rect.width || 360) * dpr));
  const height = Math.max(1, Math.round((rect.height || 360) * dpr));
  if (canvas.width !== width || canvas.height !== height) {
    canvas.width = width;
    canvas.height = height;
  }

  const ctx = canvas.getContext('2d');
  ctx.setTransform(1, 0, 0, 1, 0, 0);
  ctx.clearRect(0, 0, width, height);

  const cx = width / 2;
  const cy = height / 2;
  const radius = Math.min(width, height) / 2 - 3 * dpr;

  const bg = ctx.createRadialGradient(cx, cy, radius * 0.1, cx, cy, radius);
  bg.addColorStop(0, '#0a1a24');
  bg.addColorStop(1, '#040a10');
  ctx.fillStyle = bg;
  ctx.beginPath();
  ctx.arc(cx, cy, radius, 0, Math.PI * 2);
  ctx.fill();

  // Range rings.
  ctx.strokeStyle = 'rgba(53, 215, 192, 0.18)';
  ctx.lineWidth = Math.max(1, dpr);
  for (let ring = 1; ring <= 4; ring += 1) {
    ctx.beginPath();
    ctx.arc(cx, cy, (radius * ring) / 4, 0, Math.PI * 2);
    ctx.stroke();
  }

  // Cross hairs.
  ctx.beginPath();
  ctx.moveTo(cx - radius, cy);
  ctx.lineTo(cx + radius, cy);
  ctx.moveTo(cx, cy - radius);
  ctx.lineTo(cx, cy + radius);
  ctx.stroke();

  // Sweep line driven by the frame clock.
  const sweep = (frameSeconds * 0.6) % (Math.PI * 2);
  const sweepGradient = ctx.createLinearGradient(
    cx, cy,
    cx + Math.cos(sweep) * radius,
    cy + Math.sin(sweep) * radius,
  );
  sweepGradient.addColorStop(0, 'rgba(53, 215, 192, 0.55)');
  sweepGradient.addColorStop(1, 'rgba(53, 215, 192, 0)');
  ctx.strokeStyle = sweepGradient;
  ctx.lineWidth = 2 * dpr;
  ctx.beginPath();
  ctx.moveTo(cx, cy);
  ctx.lineTo(cx + Math.cos(sweep) * radius, cy + Math.sin(sweep) * radius);
  ctx.stroke();

  // Contacts. EmptyEpsilon world coordinates use +Y downward (screen space):
  // a positive y is below/behind a north-facing ship.
  const range = typeof state.radar_range === 'number' && state.radar_range > 0
    ? state.radar_range
    : 4000;
  const contacts = Array.isArray(state.radar) ? state.radar : [];
  const headingDeg = typeof state.heading === 'number' ? state.heading : 0;
  for (const contact of contacts) {
    if (!contact || typeof contact.x !== 'number' || typeof contact.y !== 'number') continue;
    const point = projectRadarPoint(contact.x, contact.y, headingDeg, radarMode);
    const px = cx + (point.x / range) * radius;
    const py = cy + (point.y / range) * radius;
    const distance = Math.hypot(px - cx, py - cy);
    if (distance > radius) continue;

    const color = FACTION_COLORS[contact.faction] || FACTION_COLORS.unknown;
    const size = clamp(
      typeof contact.size === 'number' ? contact.size : 10,
      4,
      40,
    ) * (radius / 180);

    ctx.fillStyle = color;
    ctx.shadowColor = color;
    ctx.shadowBlur = 10 * dpr;
    ctx.beginPath();
    ctx.arc(px, py, Math.max(2 * dpr, size * 0.35), 0, Math.PI * 2);
    ctx.fill();
    ctx.shadowBlur = 0;

    ctx.strokeStyle = color;
    ctx.lineWidth = Math.max(1, dpr);
    ctx.beginPath();
    ctx.arc(px, py, Math.max(3 * dpr, size * 0.55), 0, Math.PI * 2);
    ctx.stroke();
  }

  // Own ship. Heading-up mode keeps the icon pointing up; north-up mode
  // rotates it to the compass heading.
  const heading = (typeof state.heading === 'number' ? state.heading : 0) * (Math.PI / 180);
  ctx.save();
  ctx.translate(cx, cy);
  if (radarMode === 'north') ctx.rotate(heading);
  ctx.fillStyle = '#eaf5ff';
  ctx.shadowColor = '#35d7c0';
  ctx.shadowBlur = 12 * dpr;
  ctx.beginPath();
  ctx.moveTo(0, -8 * dpr);
  ctx.lineTo(6 * dpr, 7 * dpr);
  ctx.lineTo(0, 3.5 * dpr);
  ctx.lineTo(-6 * dpr, 7 * dpr);
  ctx.closePath();
  ctx.fill();
  ctx.restore();

  ctx.strokeStyle = 'rgba(53, 215, 192, 0.45)';
  ctx.lineWidth = 2 * dpr;
  ctx.beginPath();
  ctx.arc(cx, cy, radius, 0, Math.PI * 2);
  ctx.stroke();
}

// ---------------------------------------------------------------------------
// Controls
// ---------------------------------------------------------------------------

function showLastCommand(envelope, response) {
  const node = byTestId('last-command');
  if (node) node.textContent = JSON.stringify(envelope);
  const history = byTestId('command-history');
  if (!history) return;
  const li = document.createElement('li');
  const ok = response && response.ok !== false;
  li.textContent = `${ok ? 'ok ' : 'ERR'} ${JSON.stringify(envelope)}`;
  li.style.color = ok ? '#35d7c2' : '#ff4d5e';
  history.prepend(li);
  while (history.children.length > 20) history.lastChild.remove();
}

function wireControls() {
  const impulse = els['impulse-input'];
  if (impulse) {
    impulse.addEventListener('input', () => {
      setTestId('impulse-value', Number(impulse.value).toFixed(2));
    });
  }
  els['btn-impulse']?.addEventListener('click', () => {
    sendCommand({ cmd: 'impulse', value: Number(els['impulse-input']?.value || 0) });
  });

  const rotate = els['rotate-input'];
  const rotateBy = (delta) => {
    if (!rotate) return;
    const current = Number(rotate.value) || 0;
    const next = ((current + delta) % 360 + 360) % 360;
    rotate.value = String(next);
    sendCommand({ cmd: 'rotate', value: next });
  };
  els['btn-rotate-left']?.addEventListener('click', () => rotateBy(-15));
  els['btn-rotate-right']?.addEventListener('click', () => rotateBy(15));
  els['btn-rotate']?.addEventListener('click', () => {
    sendCommand({ cmd: 'rotate', value: Number(els['rotate-input']?.value || 0) });
  });

  els['btn-shields']?.addEventListener('click', () => {
    const state = getState();
    const current = typeof state.shields_enabled === 'boolean' ? state.shields_enabled : false;
    sendCommand({ cmd: 'shields', value: !current });
    const button = els['btn-shields'];
    if (button) button.setAttribute('aria-pressed', String(!current));
    setTestId('shields-state', !current ? 'up' : 'down');
  });

  const powerValue = els['power-value-input'];
  powerValue?.addEventListener('input', () => {
    const percent = Math.round(clamp(Number(powerValue.value), 0, 3) / 3 * 100);
    setTestId('power-value', `${percent}%`);
  });
  els['power-system-select']?.addEventListener('change', syncPowerInput);
  els['btn-power']?.addEventListener('click', () => {
    const system = els['power-system-select']?.value || DEFAULT_SYSTEMS[0];
    sendCommand({
      cmd: 'power',
      system,
      value: Number(els['power-value-input']?.value || 0),
    });
  });

  els['btn-fire']?.addEventListener('click', () => {
    const tube = Number(els['fire-tube-select']?.value);
    if (!Number.isFinite(tube)) return;
    sendCommand({
      cmd: 'fire',
      tube,
      target_angle: Number(els['fire-angle-input']?.value || 0),
    });
  });

  byTestId('radar-mode-toggle')?.addEventListener('click', () => {
    setRadarMode(radarMode === 'heading' ? 'north' : 'heading');
  });
  setRadarMode(radarMode);
}

// ---------------------------------------------------------------------------
// Main loop
// ---------------------------------------------------------------------------

function frame() {
  const now = performance.now();
  renderState(pollState(), now / 1000);
  window.requestAnimationFrame(frame);
}

renderStaticConfig();
wireControls();
renderState(getState());
window.requestAnimationFrame(frame);
