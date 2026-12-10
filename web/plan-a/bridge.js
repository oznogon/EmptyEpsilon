// Adapter for the Plan A wasm bridge.
//
// The bridge is intentionally a small set of exported C functions. This module
// discovers the exports (direct JS glue or ccall), polls state, and validates
// command envelopes before they cross into wasm.

export const BRIDGE_VERSION = 2;
export const GET_STATE_EXPORTS = ['ee_bridge_get_state', 'ee_get_state_json'];
export const GET_DATABASE_EXPORTS = ['ee_bridge_get_database'];
export const SEND_COMMAND_EXPORTS = ['ee_bridge_send_command', 'ee_send_command'];

export const COMMANDS = new Set([
  'get_state',
  'impulse', 'rotate', 'target_rotation', 'turn_speed',
  'warp', 'jump', 'abort_jump',
  'combat_boost', 'combat_strafe',
  'shields', 'power', 'coolant', 'auto_repair',
  'fire', 'fire_tube', 'load_tube', 'unload_tube',
  'beam_frequency', 'beam_system', 'beam_firing', 'shield_frequency',
  'target', 'beam_target', 'missile_target',
  'scan_target', 'analysis_target', 'comms_target', 'hacking_target', 'utility_beam_target',
  'scan', 'scan_done', 'scan_cancel',
  'science_link', 'clear_science_link', 'launch_probe',
  'comms_open', 'comms_close', 'comms_answer', 'comms_send', 'comms_send_player',
  'waypoint_add', 'waypoint_remove', 'waypoint_move', 'waypoint_route',
  'dock', 'undock', 'abort_dock',
  'self_destruct', 'cancel_self_destruct', 'confirm_destruct',
  'alert', 'custom_function', 'crew_move',
  'drone_link', 'drone_target', 'drone_rotate', 'drone_impulse', 'drone_warp', 'drone_jump',
  'drone_abort_jump', 'drone_shields', 'drone_load_tube', 'drone_unload_tube',
  'drone_fire_tube', 'drone_combat_boost', 'drone_combat_strafe',
  'drone_dock', 'drone_undock', 'drone_abort_dock',
  'launch_internal', 'move_internal', 'cancel_internal_move', 'berth_transfer', 'generate_supply',
  'position', 'ship',
]);

function detectModule() {
  const Module = globalThis.Module;
  if (!Module) return null;
  // Emscripten can expose Module before the wasm runtime is initialized.
  // Calling exports at that point aborts the runtime.
  if (Module.__eeReady !== true && Module.calledRun !== true) return null;
  if (Module.eeBridge && typeof Module.eeBridge.getState === 'function') return Module;
  if (typeof Module.ccall === 'function' || typeof Module.cwrap === 'function') return Module;
  return null;
}

function callExport(Module, names, args, returnType) {
  let lastError = null;
  for (const name of names) {
    try {
      if (typeof Module.ccall === 'function') {
        return Module.ccall(name, returnType, ['string'], args);
      }
      if (typeof Module.cwrap === 'function') {
        const fn = Module.cwrap(name, returnType, ['string']);
        return fn(...args);
      }
    } catch (error) {
      lastError = error;
    }
  }
  if (lastError) throw lastError;
  throw new Error('bridge export not found');
}

export class Bridge {
  constructor(options = {}) {
    this.onError = options.onError || (() => {});
    this.onState = options.onState || (() => {});
    this.history = [];
    this.listeners = new Set();
    this.lastState = null;
    this.lastStateAt = -Infinity;
    this.pollInterval = options.pollInterval ?? 100;
    this.module = null;
    this.mode = 'offline';
  }

  get ready() {
    return Boolean(this.detect()?.ready);
  }

  detect() {
    const Module = detectModule();
    if (!Module) return null;
    if (Module.eeBridge && typeof Module.eeBridge.getState === 'function') {
      this.module = Module;
      this.mode = 'native';
      return {
        ready: true,
        getState() {
          const raw = Module.eeBridge.getState();
          return typeof raw === 'string' ? JSON.parse(raw) : raw;
        },
        sendCommand(json) {
          const raw = Module.eeBridge.sendCommand(json);
          return typeof raw === 'string' ? (raw ? JSON.parse(raw) : { ok: true }) : (raw || { ok: true });
        },
      };
    }
    // Probe the C export once. A missing export throws in ccall.
    try {
      const raw = callExport(Module, GET_STATE_EXPORTS, [], 'string');
      if (typeof raw !== 'string') return null;
      this.module = Module;
      this.mode = 'native';
      return {
        ready: true,
        getState() {
          return JSON.parse(callExport(Module, GET_STATE_EXPORTS, [], 'string') || '{}');
        },
        sendCommand(json) {
          const response = callExport(Module, SEND_COMMAND_EXPORTS, [json], 'string');
          return response ? JSON.parse(response) : { ok: true };
        },
      };
    } catch (error) {
      return null;
    }
  }

  getState() {
    const native = this.detect();
    if (!native) return this.lastState;
    try {
      this.lastState = native.getState();
      this.lastStateAt = performance.now();
      this.onState(this.lastState);
      return this.lastState;
    } catch (error) {
      this.onError(String(error));
      return this.lastState;
    }
  }

  getDatabase() {
    const Module = this.detect();
    if (!Module) return [];
    try {
      if (this.module?.eeBridge?.getDatabase) {
        const raw = this.module.eeBridge.getDatabase();
        return typeof raw === 'string' ? JSON.parse(raw) : (raw || []);
      }
      const raw = callExport(this.module, GET_DATABASE_EXPORTS, [], 'string');
      return raw ? JSON.parse(raw) : [];
    } catch (error) {
      this.onError(String(error));
      return [];
    }
  }

  poll() {
    const native = this.detect();
    if (!native) return this.lastState;
    if (this.lastState && performance.now() - this.lastStateAt < this.pollInterval) return this.lastState;
    return this.getState();
  }

  sendCommand(command) {
    let envelope = command;
    if (typeof command === 'string') {
      try {
        envelope = JSON.parse(command);
      } catch (error) {
        return { ok: false, error: 'invalid-json' };
      }
    }
    if (!envelope || typeof envelope !== 'object' || Array.isArray(envelope)) {
      return { ok: false, error: 'unsupported' };
    }
    if (!COMMANDS.has(envelope.cmd)) {
      return { ok: false, error: 'unsupported' };
    }
    const native = this.detect();
    if (!native) return { ok: false, error: 'not-connected' };

    let response;
    try {
      response = native.sendCommand(JSON.stringify(envelope));
    } catch (error) {
      response = { ok: false, error: 'bridge-error', detail: String(error) };
    }
    const record = { envelope, response, at: new Date().toISOString() };
    this.history.push(record);
    if (this.history.length > 100) this.history.shift();
    for (const listener of this.listeners) {
      try {
        listener(record.envelope, record.response);
      } catch (error) {
        // A listener must not break command dispatch.
      }
    }
    this.lastStateAt = -Infinity;
    return response;
  }

  onCommand(listener) {
    this.listeners.add(listener);
    return () => this.listeners.delete(listener);
  }

  attachGlobal() {
    const bridge = this;
    globalThis.EE = {
      bridgeVersion: BRIDGE_VERSION,
      get mode() { return bridge.mode; },
      getState: () => this.getState(),
      getDatabase: () => this.getDatabase(),
      sendCommand: (command) => this.sendCommand(command),
      onCommand: (listener) => this.onCommand(listener),
      get history() {
        return bridge.history.map((entry) => ({ envelope: entry.envelope, response: entry.response }));
      },
    };
  }
}
