// Plan A: headless wasm + HTML/CSS station client.
//
// The renderer is deliberately not part of this page. The wasm module runs in
// client_only mode and exposes the JSON bridge; every visible control is DOM or
// Canvas2D. Native and WebGPU clients remain untouched.

import { Theme } from './theme.js';
import { Bridge, BRIDGE_VERSION } from './bridge.js';
import { defaultAssets } from './assets.js';
import { h, clear, stageLayer } from './ui.js';
import { topbar, stationTabs, positionLabel, POSITION_LABELS, showToast } from './screens/common.js';
import { createMenu } from './screens/menu.js';
import { createHelm } from './screens/helm.js';
import { createWeapons } from './screens/weapons.js';
import { createScience } from './screens/science.js';
import { createEngineering } from './screens/engineering.js';
import { createPowerManagement } from './screens/powermanagement.js';
import { createRelay } from './screens/relay.js';
import { createTactical } from './screens/tactical.js';
import { createOperations } from './screens/operations.js';
import { createSinglePilot } from './screens/singlepilot.js';
import { createBeamWeapons, createMissileWeapons } from './screens/weapon-stations.js';
import { createDamageControl } from './screens/damagecontrol.js';
import { createDatabase } from './screens/database.js';
import { createDockingBay } from './screens/dockingbay.js';
import { createStrategicMap } from './screens/strategicmap.js';
import { createComms } from './screens/comms.js';
import { createShipLog } from './screens/shiplog.js';
import { createRadarScreen } from './screens/radar.js';
import { createTargetAnalysis } from './screens/targetanalysis.js';
import { createBriefing } from './screens/briefing.js';
import { createDroneOperations } from './screens/drones.js';
import { createSpectatorMap } from './screens/spectator.js';

const params = new URLSearchParams(window.location.search);
const config = {
  server: params.get('server') || '',
  port: params.get('port') || '',
  position: params.get('position') || '',
  ship: params.get('ship') || '',
  autoconnect: params.get('autoconnect') === '1',
  language: params.get('lang') || '',
  theme: params.get('theme') || 'default',
  mock: params.get('mock') === '1',
};

function createUnsupportedScreen(ctx) {
  return {
    node: h('div', { class: 'ee-panel' },
      h('h2', { class: 'ee-heading', text: 'Station unavailable' }),
      h('div', { class: 'ee-muted', text: 'This station is not available in the Plan A client.' })),
    update() {},
  };
}

const SCREENS = {
  helms: createHelm,
  weapons: createWeapons,
  science: createScience,
  engineering: createEngineering,
  'engineering+': (ctx) => createEngineering(ctx, { plus: true }),
  relay: createRelay,
  tactical: createTactical,
  operations: createOperations,
  singlepilot: createSinglePilot,
  beamweapons: createBeamWeapons,
  missileweapons: createMissileWeapons,
  damagecontrol: createDamageControl,
  powermanagement: createPowerManagement,
  database: createDatabase,
  dockingbay: createDockingBay,
  strategicmap: createStrategicMap,
  commsonly: createComms,
  shiplog: createShipLog,
  radarofficer: createRadarScreen,
  targetanalysis: createTargetAnalysis,
  briefingofficer: createBriefing,
  droneoperations: createDroneOperations,
  probecamera: createUnsupportedScreen,
  spectator: createSpectatorMap,
};

const app = h('div', { class: 'ee-app' });
const viewport = h('div', { class: 'ee-viewport' });
const stage = h('div', { class: 'ee-stage' });
const loading = h('div', { class: 'ee-loading' }, h('div', { text: 'Starting EmptyEpsilon…' }));
const toastHost = h('div');
const overlayHost = h('div', { class: 'ee-overlay-host' });
app.append(viewport, loading, overlayHost, toastHost);
viewport.append(stage);
document.body.append(app);

const bridge = new Bridge({
  onError: (message) => showToast(toastHost, message, true),
});
bridge.attachGlobal();

let theme = new Theme(config.theme, 'resources/');
let currentScreen = null;
let currentPosition = '';
let currentShell = null;
let lastState = null;
let selectedTargetId = '';
let selectedWaypoint = 0;
let spectatorMode = false;

const context = {
  theme,
  bridge,
  params: config,
  get state() { return lastState; },
  toast: (message, isError) => showToast(toastHost, message, isError),
  get selectedTargetId() { return selectedTargetId; },
  setSelectedTarget(id) { selectedTargetId = id || ''; },
  setWaypointMode() {},
  get selectedWaypoint() { return selectedWaypoint; },
  openSpectator() { spectatorMode = true; showScreen(lastState); },
};

function argsForWasm() {
  const args = ['client_only=1', 'fullscreen=0'];
  if (config.server) args.push(`server_url=${config.server}`);
  if (config.port) args.push(`server_port=${config.port}`);
  if (config.position) args.push(`crew_position=${config.position}`);
  if (config.ship) args.push(`ship=${config.ship}`);
  if (config.language) args.push(`language=${config.language}`);
  if (config.autoconnect) args.push('autoconnect=1');
  else args.push('manual_ship_selection=1');
  return args;
}

function fitStage() {
  // The layout is fluid and responsive. There is deliberately no fixed
  // virtual stage or transform scaling that can clip controls.
}

async function loadThemeAndAssets() {
  try {
    await theme.load();
    theme.applyToDocument();
  } catch (error) {
    console.warn('[plan-a] theme unavailable; using fallback styling', error);
    // Keep the CSS fallback palette. The UI remains fully usable.
  }
  try {
    for (const group of ['core', 'gui']) {
      try {
        await defaultAssets.ensureGroup(group);
      } catch (error) {
        console.warn(`[plan-a] asset group ${group} unavailable`, error);
      }
    }
  } catch (error) {
    console.warn('[plan-a] asset groups unavailable', error);
  }
}

function loadWasm() {
  return new Promise((resolve, reject) => {
    const args = argsForWasm();
    const Module = {
      noInitialRun: true,
      arguments: args,
      print: (text) => console.log(text),
      printErr: (text) => console.error(text),
      onAbort: (what) => {
        console.error('wasm aborted:', what);
        showToast(toastHost, `wasm aborted: ${what}`, true);
      },
      onRuntimeInitialized: async () => {
        try {
          // Assets were downloaded before the module was ready. Install them
          // now that Module.FS exists, then let the headless client connect.
          for (const group of ['core', 'gui']) {
            try {
              await defaultAssets.ensureGroup(group);
            } catch (error) {
              console.warn(`[plan-a] asset group ${group} unavailable at startup`, error);
            }
          }
          window.__assetsInstalledBeforeMain = true;
          // Exports are safe to call once the runtime has initialized. Mark
          // readiness before callMain because the main loop does not return.
          Module.__eeReady = true;
          if (typeof Module.callMain !== 'function') {
            throw new Error('wasm build does not export Module.callMain (stale build?): rebuild/repackage with current CMake EXPORTED_RUNTIME_METHODS');
          }
          Module.callMain(args);
          resolve(Module);
        } catch (error) {
          console.error('[plan-a] wasm startup failed', error);
          showToast(toastHost, `startup failed: ${error.message || error}`, true);
          reject(error);
        }
      },
    };
    Module.__eeReady = false;
    window.Module = Module;
    const script = document.createElement('script');
    script.src = 'EmptyEpsilon.js';
    script.async = true;
    script.onerror = () => reject(new Error('failed to load EmptyEpsilon.js'));
    document.body.append(script);
  });
}

function makeContext() {
  return context;
}

function renderShell(state) {
  const top = topbar(theme, state, {});
  const tabs = stationTabs(theme, state, {
    changePosition: (position) => {
      spectatorMode = false;
      menu.classList.remove('open');
      backdrop.hidden = true;
      bridge.sendCommand({ cmd: 'position', value: position });
      showScreen(lastState);
    },
  });
  const menu = h('div', { class: 'ee-station-menu' }, tabs.node);
  const backdrop = h('div', { class: 'ee-station-backdrop', hidden: true, onclick: () => {
    menu.classList.remove('open');
    backdrop.hidden = true;
  } });
  const stationsButton = h('button', {
    type: 'button',
    class: 'ee-button ee-stations-button',
    text: 'Stations',
    onclick: (event) => {
      event.stopPropagation();
      const open = menu.classList.toggle('open');
      backdrop.hidden = !open;
    },
  });
  top.node.insertBefore(stationsButton, top.node.children[1] || null);
  top.node.append(menu);
  const content = h('div', { class: 'ee-content' });
  const shell = h('div', { class: 'ee-screen' }, top.node, backdrop, content);
  return {
    node: shell,
    content,
    update(next) {
      top.update(next);
      tabs.update(next);
    },
  };
}

function showScreen(state) {
  if (!state) return;
  const connected = state.status === 'connected';
  const position = state.selected_position || state.position || '';
  const canUseCrew = connected && state.ship && position && SCREENS[position];
  const key = spectatorMode ? 'spectator' : (canUseCrew ? position : 'menu');
  const keyChanged = key !== currentPosition || !currentScreen;
  if (!keyChanged) {
    currentScreen.update(state);
    currentShell?.update(state);
    return;
  }

  currentShell?.node.remove();
  currentScreen?.destroy?.();
  currentPosition = key;
  clear(stage);

  currentShell = renderShell(state);
  stage.append(currentShell.node);
  if (spectatorMode) {
    currentScreen = createSpectatorMap(makeContext());
    currentShell.content.append(currentScreen.node);
    currentScreen.update(state);
  } else if (canUseCrew) {
    currentScreen = SCREENS[position](makeContext());
    currentShell.content.append(currentScreen.node);
    currentScreen.update(state);
  } else {
    currentScreen = createMenu(makeContext());
    currentShell.content.append(currentScreen.node);
    currentScreen.update(state);
  }
  currentShell.update(state);
}

function showUnsupported(position) {
  return {
    node: h('div', { class: 'ee-panel' }, h('h2', { class: 'ee-heading', text: positionLabel(position) }), h('div', { class: 'ee-muted', text: 'This station is not available in the Plan A client.' })),
  };
}

const globalMessage = h('div', { class: 'ee-global-message', hidden: true });
const pauseOverlay = h('div', { class: 'ee-modal', hidden: true }, h('div', { class: 'ee-modal-box ee-center' }, h('div', { class: 'ee-title', text: 'Game Paused' })));
const victoryOverlay = h('div', { class: 'ee-modal', hidden: true }, h('div', { class: 'ee-modal-box ee-center' }, h('div', { class: 'ee-title', text: '' })));
overlayHost.append(globalMessage, pauseOverlay, victoryOverlay);

function updateOverlays(state) {
  const messageActive = Number(state?.global_message_timeout || 0) > 0 && state?.global_message;
  globalMessage.hidden = !messageActive;
  if (messageActive) globalMessage.textContent = state.global_message;
  const victory = state?.victory || {};
  pauseOverlay.hidden = !state?.paused || victory.active;
  victoryOverlay.hidden = !victory.active;
  if (victory.active) {
    const text = victoryRelationText(victory);
    const node = victoryOverlay.querySelector('.ee-title');
    if (node) node.textContent = text;
  }
}

function victoryRelationText(victory) {
  if (victory.relation === 'friendly') return 'Victory!';
  if (victory.relation === 'enemy') return 'Defeat!';
  return `${victory.faction || 'Unknown'} wins`;
}

function frame() {
  const state = bridge.poll();
  if (state) {
    lastState = state;
    if (!loading.hidden) loading.hidden = true;
    updateOverlays(state);
    const position = state.selected_position || state.position || '';
    if (position && !SCREENS[position] && position !== 'probecamera') {
      // Keep unsupported stations visible but harmless. The bridge only offers
      // positions the ship actually allows.
      showScreen({ ...state, selected_position: '', position: '' });
    } else {
      showScreen(state);
    }
  }
  window.requestAnimationFrame(frame);
}

window.addEventListener('resize', fitStage);
fitStage();
loading.hidden = false;

(async () => {
  await loadThemeAndAssets();
  loadWasm().catch((error) => {
    loading.replaceChildren(h('div', { text: `Failed to start: ${error.message || error}` }));
  });
  window.requestAnimationFrame(frame);
})();
