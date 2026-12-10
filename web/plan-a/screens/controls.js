import {
  h, panel, heading, label, button, toggleButton, icon, kv, meter, bar, selector,
  setOptions, slider, textEntry, spinner, scroll, format, percent, distance, color,
  clear, setText, NativeSlider, ProgressSlider, SnapJoystick2D,
} from '../ui.js';
import { RadarView } from '../radar.js';
import {
  kvList, valueText, systemIcon, commandButton, crewTabs, contactList,
  positionLabel, relationColor, POSITION_LABELS,
} from './common.js';

export function send(ctx, command, onResponse) {
  const response = ctx.bridge.sendCommand(command);
  if (response && response.ok === false) {
    ctx.toast?.(`${command.cmd}: ${response.error || 'failed'}`, true);
  }
  onResponse?.(response);
  return response;
}

export function radarPanel(ctx, opts = {}) {
  const radar = new RadarView(ctx.theme, {
    mode: opts.mode || 'circular',
    class: [opts.rectangular ? 'ee-radar-rect' : '', opts.bare ? 'ee-radar-bare' : '', opts.class || ''].filter(Boolean).join(' '),
    showCallsigns: opts.showCallsigns !== false,
    showMissileTubes: opts.showMissileTubes !== false,
    blocking: opts.blocking === true,
    autoRotate: opts.autoRotate,
    onClick: opts.onClick,
    onDrag: opts.onDrag,
    ringStep: opts.ringStep,
  });
  const showAuto = opts.showAuto === true;
  const auto = showAuto ? toggleButton(ctx.theme, 'Auto rotate', opts.autoRotate !== false, {
    onClick: (event) => {
      const value = event.currentTarget.getAttribute('aria-pressed') !== 'true';
      event.currentTarget.setAttribute('aria-pressed', String(value));
      event.currentTarget.dataset.pressed = String(value);
      radar.setAutoRotate(value);
    },
  }) : null;
  const showRange = opts.showRange !== false && !opts.zoom;
  const range = showRange ? selector(ctx.theme, [
    { value: 'short', label: 'Short' },
    { value: 'long', label: 'Long' },
    { value: 'strategic', label: 'Strategic' },
  ], {
    value: opts.rangeMode || 'short',
    onChange: () => applyRange(),
  }) : null;
  const zoomValue = h('span', { class: 'ee-readout', text: '--' });
  const zoom = opts.zoom ? new NativeSlider(ctx.theme, {
    min: 5000, max: 50000, value: 30000, step: 100, vertical: false,
    onChange: (value) => {
      radar.setRange(value);
      zoomValue.textContent = `${(value / 1000).toFixed(3).replace(/\.?0+$/, '')}U`;
    },
  }) : null;
  let zoomInitialized = false;
  const title = opts.title || 'Radar';
  const controls = h('div', { class: opts.bare ? 'ee-row ee-radar-controls-bare' : 'ee-row ee-radar-controls' },
    auto, range, zoom ? h('div', { class: 'ee-row ee-grow' }, label('Zoom'), zoom.node, zoomValue) : null, opts.extra || null);
  const node = opts.bare
    ? radar.node
    : panel(ctx.theme, { title, class: opts.class, children: [controls, radar.node] });
  let state = null;
  function applyRange() {
    if (!state) return;
    if (zoom) {
      const min = opts.zoomMin || state.radar_range || 5000;
      const max = opts.zoomMax || state.long_radar_range || 30000;
      zoom.setRange(min, max);
      if (!zoomInitialized) {
        zoom.setValue(opts.rangeMode === 'short' ? min : max);
        zoomValue.textContent = `${(zoom.getValue() / 1000).toFixed(3).replace(/\.?0+$/, '')}U`;
        zoomInitialized = true;
      }
      radar.setRange(zoom.getValue());
      return;
    }
    if (!range) {
      radar.setRange(opts.range || state.radar_range || 5000);
      return;
    }
    const mode = range.value;
    radar.setRange(mode === 'strategic'
      ? (state.strategic_range || 50000)
      : mode === 'long' ? (state.long_radar_range || 30000) : (state.radar_range || 5000));
  }
  return {
    node,
    radar,
    controls,
    update(next) {
      state = next;
      radar.setState(next);
      if (opts.onUpdate) opts.onUpdate(next, radar);
      applyRange();
    },
  };
}

export function alertControls(ctx) {
  const badge = h('span', { class: 'ee-alert', text: 'normal' });
  const node = h('div', { class: 'ee-row ee-alert-controls' },
    label('Alert'),
    badge,
    h('button', { type: 'button', class: 'ee-button', text: 'Normal', onclick: () => send(ctx, { cmd: 'alert', value: 'normal' }) }),
    h('button', { type: 'button', class: 'ee-button', text: 'Yellow', onclick: () => send(ctx, { cmd: 'alert', value: 'yellow' }) }),
    h('button', { type: 'button', class: 'ee-button', text: 'Red', onclick: () => send(ctx, { cmd: 'alert', value: 'red' }) }),
  );
  return {
    node,
    update(state) {
      badge.dataset.alert = state?.alert || 'normal';
      badge.textContent = state?.alert || 'normal';
    },
  };
}

export function selfDestructControls(ctx) {
  const status = h('span', { class: 'ee-kv-value', text: 'inactive' });
  const countdown = h('span', { class: 'ee-kv-value', text: '--' });
  const code = spinner(ctx.theme, { testid: 'destruct-code', min: 0, step: 1 });
  const index = spinner(ctx.theme, { testid: 'destruct-index', min: 0, max: 2, step: 1 });
  const details = h('div', { class: 'ee-self-destruct-details', hidden: true },
    kv(ctx.theme, 'Status', status),
    kv(ctx.theme, 'Countdown', countdown),
    h('div', { class: 'ee-row' },
      button(ctx.theme, 'Activate', { onClick: () => send(ctx, { cmd: 'self_destruct' }) }),
      button(ctx.theme, 'Cancel', { onClick: () => send(ctx, { cmd: 'cancel_self_destruct' }) }),
    ),
    h('div', { class: 'ee-row' },
      label('Code slot'), index,
      label('Code'), code,
      button(ctx.theme, 'Confirm', {
        onClick: () => send(ctx, { cmd: 'confirm_destruct', index: Number(index.value), code: Number(code.value) }),
      }),
    ),
  );
  const trigger = button(ctx.theme, 'Self destruct', {
    class: 'ee-self-destruct',
    onClick: () => { details.hidden = !details.hidden; },
  });
  const node = h('div', { class: 'ee-native-self-destruct' }, trigger, details);
  return {
    node,
    update(state) {
      const sd = state?.self_destruct || {};
      node.hidden = !sd.present;
      status.textContent = sd.active ? 'armed' : 'ready';
      countdown.textContent = sd.active ? format(sd.countdown, 1) : '--';
      trigger.dataset.active = String(Boolean(sd.active));
      if (sd.active) details.hidden = false;
    },
  };
}

export function helmControls(ctx, opts = {}) {
  const impulse = new NativeSlider(ctx.theme, {
    min: -1, max: 1, value: 0, step: 0.01, snaps: [0], snapDistance: 0.05,
    testid: 'impulse', onChange: (value) => send(ctx, { cmd: 'impulse', value }),
  });
  const impulseValue = h('span', { class: 'ee-kv-value', text: '0%' });
  const headingValue = h('span', { class: 'ee-kv-value', text: '0°' });
  const warp = new NativeSlider(ctx.theme, {
    min: 0, max: 4, value: 0, step: 1, snaps: [0, 1, 2, 3, 4], snapDistance: 0.125,
    testid: 'warp', onChange: (value) => send(ctx, { cmd: 'warp', value: Math.round(value) }),
  });
  const warpValue = h('span', { class: 'ee-kv-value', text: '0.0' });
  const warpBox = h('div', { class: 'ee-col', style: { minWidth: '90px' } }, label('Warp'), warp.node, warpValue);
  const jump = new NativeSlider(ctx.theme, {
    min: 5000, max: 50000, value: 10000, step: 1000,
    testid: 'jump-distance', onChange: () => updateJumpLabel(),
  });
  const jumpValue = h('span', { class: 'ee-kv-value', text: '10.0k' });
  const jumpButton = button(ctx.theme, 'Jump', {
    onClick: () => {
      if (current?.jump?.delay > 0) send(ctx, { cmd: 'abort_jump' });
      else send(ctx, { cmd: 'jump', value: jump.getValue() });
    },
  });
  const jumpBox = h('div', { class: 'ee-col', style: { minWidth: '90px' } }, label('Jump'), jump.node, jumpValue, jumpButton);
  const combat = new SnapJoystick2D(ctx.theme, {
    onChange: ({ x, y }) => {
      send(ctx, { cmd: 'combat_strafe', value: x });
      send(ctx, { cmd: 'combat_boost', value: y });
    },
  });
  const combatCharge = h('span', { class: 'ee-kv-value', text: '0%' });
  const combatBox = h('div', { class: 'ee-col' }, label('Combat maneuver'), combat.node, combatCharge);
  const impulseBox = h('div', { class: 'ee-col', style: { minWidth: '80px' } }, label('Impulse'), impulse.node, impulseValue);
  const node = panel(ctx.theme, {
    title: opts.title || 'Helm controls',
    children: [
      kv(ctx.theme, 'Heading', headingValue),
      h('div', { class: 'ee-row ee-wrap' }, impulseBox, warpBox, jumpBox, combatBox),
    ],
  });
  let current = null;
  let jumpInitialized = false;

  function updateJumpLabel() {
    jumpValue.textContent = `${(jump.getValue() / 1000).toFixed(3).replace(/\.?0+$/, '')}U`;
  }

  return {
    node,
    update(state) {
      current = state;
      const presence = state?.presence || {};
      const imp = Number(state?.impulse_request ?? state?.impulse ?? 0);
      if (!impulse.isDragging()) impulse.setValue(imp);
      impulseValue.textContent = `${Math.round(imp * 100)}%`;
      headingValue.textContent = `${Math.round(state?.heading || 0)}°`;
      impulseBox.hidden = !presence.impulse;
      const warpDrive = state?.warp || {};
      warpBox.hidden = !presence.warp;
      if (presence.warp) {
        warp.setRange(0, warpDrive.max_level || 4);
        warp.setSnaps(Array.from({ length: (warpDrive.max_level || 4) + 1 }, (_, i) => i));
        if (!warp.isDragging()) warp.setValue(warpDrive.request || 0);
        warpValue.textContent = format(warpDrive.current ?? 0, 1);
      }
      const jumpDrive = state?.jump || {};
      jumpBox.hidden = !presence.jump;
      if (presence.jump) {
        jump.setRange(jumpDrive.min_distance || 5000, jumpDrive.max_distance || 50000);
        if (!jumpInitialized) {
          jump.setValue(Math.max(jumpDrive.min_distance || 5000, Math.min(jumpDrive.max_distance || 50000, jump.getValue())));
          jumpInitialized = true;
        }
        updateJumpLabel();
        jumpButton.textContent = jumpDrive.delay > 0 ? 'Abort' : 'Jump';
        jumpButton.disabled = jumpDrive.delay > 0 ? false : jumpDrive.charge < jumpDrive.max_distance;
        jumpButton.style.opacity = jumpButton.disabled ? '0.45' : '';
      }
      combatBox.hidden = !presence.combat;
      if (presence.combat) {
        combatCharge.textContent = percent(state?.combat_maneuver?.charge || 0);
        combat.setEnabled(!presence.docking_port || state?.docking?.port?.state === 0);
      }
      impulse.setEnabled(!presence.docking_port || state?.docking?.port?.state === 0);
    },
  };
}

export function propulsionControls(ctx) {
  const impulse = new NativeSlider(ctx.theme, {
    min: -1, max: 1, value: 0, step: 0.01, snaps: [0], snapDistance: 0.05,
    testid: 'impulse', onChange: (value) => send(ctx, { cmd: 'impulse', value }),
  });
  const warp = new NativeSlider(ctx.theme, {
    min: 0, max: 4, value: 0, step: 1, snaps: [0, 1, 2, 3, 4], snapDistance: 0.125,
    testid: 'warp', onChange: (value) => send(ctx, { cmd: 'warp', value: Math.round(value) }),
  });
  const jump = new NativeSlider(ctx.theme, {
    min: 5000, max: 50000, value: 10000, step: 1000,
    testid: 'jump-distance', onChange: () => updateJumpLabel(),
  });
  const jumpValue = h('span', { class: 'ee-native-engine-value', text: '10.0U' });
  const impulseValue = h('span', { class: 'ee-native-engine-value', text: '0%' });
  const warpValue = h('span', { class: 'ee-native-engine-value', text: '0.0' });
  const jumpButton = button(ctx.theme, 'Jump', {
    onClick: () => {
      if (current?.jump?.delay > 0) send(ctx, { cmd: 'abort_jump' });
      else send(ctx, { cmd: 'jump', value: jump.getValue() });
    },
  });
  const col = (name, slider, valueNode, extra = null) => h('div', { class: 'ee-native-engine-col' },
    label(name),
    h('div', { class: 'ee-native-engine-slider-row' }, slider.node, valueNode),
    extra,
  );
  const impulseBox = col('Impulse', impulse, impulseValue);
  const warpBox = col('Warp', warp, warpValue);
  const jumpBox = col('Jump', jump, jumpValue, jumpButton);
  const node = h('div', { class: 'ee-native-engine' }, impulseBox, warpBox, jumpBox);
  let current = null;
  let jumpInitialized = false;
  function updateJumpLabel() {
    jumpValue.textContent = `${(jump.getValue() / 1000).toFixed(3).replace(/\.?0+$/, '')}U`;
  }
  return {
    node,
    update(state) {
      current = state;
      const presence = state?.presence || {};
      const imp = Number(state?.impulse_request ?? state?.impulse ?? 0);
      if (!impulse.isDragging()) impulse.setValue(imp);
      impulseValue.textContent = `${Math.round(imp * 100)}%`;
      impulseBox.hidden = !presence.impulse;
      const warpDrive = state?.warp || {};
      warpBox.hidden = !presence.warp;
      if (presence.warp) {
        warp.setRange(0, warpDrive.max_level || 4);
        warp.setSnaps(Array.from({ length: (warpDrive.max_level || 4) + 1 }, (_, i) => i));
        if (!warp.isDragging()) warp.setValue(warpDrive.request || 0);
        warpValue.textContent = format(warpDrive.current ?? 0, 1);
      }
      const jumpDrive = state?.jump || {};
      jumpBox.hidden = !presence.jump;
      if (presence.jump) {
        jump.setRange(jumpDrive.min_distance || 5000, jumpDrive.max_distance || 50000);
        if (!jumpInitialized) {
          jump.setValue(Math.max(jumpDrive.min_distance || 5000, Math.min(jumpDrive.max_distance || 50000, jump.getValue())));
          jumpInitialized = true;
        }
        updateJumpLabel();
        jumpButton.textContent = jumpDrive.delay > 0 ? 'Abort' : 'Jump';
        jumpButton.class = jumpDrive.delay > 0 ? 'ee-button' : 'ee-button ee-button-abort';
        jumpButton.disabled = jumpDrive.delay > 0 ? false : jumpDrive.charge < jumpDrive.max_distance;
        jumpButton.style.opacity = jumpButton.disabled ? '0.45' : '';
      }
      const docking = state?.docking?.port;
      impulse.setEnabled(!presence.docking_port || docking?.state === 0);
    },
  };
}

export function combatManeuverControl(ctx) {
  const charge = h('span', { class: 'ee-kv-value', text: '0%' });
  const joystick = new SnapJoystick2D(ctx.theme, {
    onChange: ({ x, y }) => {
      send(ctx, { cmd: 'combat_strafe', value: x });
      send(ctx, { cmd: 'combat_boost', value: y });
    },
  });
  const node = h('div', { class: 'ee-native-combat' },
    label('Combat maneuver'), joystick.node, charge);
  return {
    node,
    update(state) {
      node.hidden = !state?.presence?.combat;
      charge.textContent = percent(state?.combat_maneuver?.charge || 0);
      joystick.setEnabled(!state?.presence?.docking_port || state?.docking?.port?.state === 0);
    },
  };
}

export function dockingControls(ctx) {
  let expanded = false;
  let targets = [];
  const targetList = h('div', { class: 'ee-list', hidden: true });
  const action = button(ctx.theme, 'Request docking', {
    onClick: () => {
      const state = current?.docking?.port?.state ?? 0;
      if (state === 0) {
        if (targets.length === 1) send(ctx, { cmd: 'dock', value: targets[0].id });
        else if (targets.length > 1) {
          expanded = !expanded;
          targetList.hidden = !expanded;
        }
      } else if (state === 1) send(ctx, { cmd: 'abort_dock' });
      else send(ctx, { cmd: 'undock' });
    },
  });
  const node = panel(ctx.theme, { title: 'Docking', children: [action, targetList] });
  let current = null;
  let signature = '';
  return {
    node,
    update(state) {
      current = state;
      const present = Boolean(state?.presence?.docking_port);
      node.hidden = !present;
      if (!present) return;
      const dockState = state?.docking?.port?.state ?? 0;
      action.textContent = dockState === 0 ? 'Request dock' : (dockState === 1 ? 'Cancel docking' : 'Undock');
      action.disabled = dockState === 0 && !(state?.docking_targets || []).length;
      if (dockState !== 0) expanded = false;
      targetList.hidden = !expanded || dockState !== 0;
      const next = JSON.stringify(state?.docking_targets || []);
      if (next !== signature) {
        signature = next;
        targets = state?.docking_targets || [];
        targetList.replaceChildren();
        for (const target of targets) {
          targetList.append(button(ctx.theme, target.callsign || target.id, {
            onClick: () => {
              send(ctx, { cmd: 'dock', value: target.id });
              expanded = false;
              targetList.hidden = true;
            },
          }));
        }
        if (targets.length > 1) {
          targetList.append(button(ctx.theme, 'Cancel', {
            onClick: () => { expanded = false; targetList.hidden = true; },
          }));
        }
      }
    },
  };
}

export function dockingButton(ctx) {
  let expanded = false;
  let targets = [];
  const targetList = h('div', { class: 'ee-native-docking-list', hidden: true });
  const action = button(ctx.theme, 'Request docking', {
    onClick: () => {
      const state = current?.docking?.port?.state ?? 0;
      if (state === 0) {
        if (targets.length === 1) send(ctx, { cmd: 'dock', value: targets[0].id });
        else if (targets.length > 1) {
          expanded = !expanded;
          targetList.hidden = !expanded;
        }
      } else if (state === 1) send(ctx, { cmd: 'abort_dock' });
      else send(ctx, { cmd: 'undock' });
    },
  });
  const node = h('div', { class: 'ee-native-docking' }, targetList, action);
  let current = null;
  let signature = '';
  return {
    node,
    update(state) {
      current = state;
      const present = Boolean(state?.presence?.docking_port);
      node.hidden = !present;
      if (!present) return;
      const dockState = state?.docking?.port?.state ?? 0;
      action.textContent = dockState === 0 ? 'Request docking' : (dockState === 1 ? 'Cancel docking' : 'Undock');
      action.disabled = dockState === 0 && !(state?.docking_targets || []).length;
      if (dockState !== 0) expanded = false;
      targetList.hidden = !expanded || dockState !== 0;
      const next = JSON.stringify(state?.docking_targets || []);
      if (next !== signature) {
        signature = next;
        targets = state?.docking_targets || [];
        targetList.replaceChildren();
        for (const target of targets) {
          targetList.append(button(ctx.theme, target.callsign || target.id, {
            onClick: () => {
              send(ctx, { cmd: 'dock', value: target.id });
              expanded = false;
              targetList.hidden = true;
            },
          }));
        }
      }
    },
  };
}

export function beamControls(ctx) {
  const frequencies = Array.from({ length: 21 }, (_, i) => ({ value: String(i), label: `${400 + i * 20} THz` }));
  const frequency = selector(ctx.theme, frequencies, {
    testid: 'beam-frequency',
    onChange: () => send(ctx, { cmd: 'beam_frequency', value: Number(frequency.value) }),
  });
  const system = selector(ctx.theme, [], { testid: 'beam-system', onChange: () => send(ctx, { cmd: 'beam_system', value: system.value }) });
  const autofire = toggleButton(ctx.theme, 'Autofire', true, {
    onClick: (event) => {
      const value = event.currentTarget.getAttribute('aria-pressed') !== 'true';
      event.currentTarget.setAttribute('aria-pressed', String(value));
      event.currentTarget.dataset.pressed = String(value);
      send(ctx, { cmd: 'beam_firing', value });
    },
  });
  const node = panel(ctx.theme, {
    title: 'Beams',
    children: [
      h('div', { class: 'ee-row' }, label('Frequency'), frequency),
      h('div', { class: 'ee-row' }, label('Target system'), system, autofire),
    ],
  });
  let systemsSet = false;
  return {
    node,
    update(state) {
      node.hidden = !state?.presence?.beam_weapons;
      const beam = state?.beam_system || {};
      if (document.activeElement !== frequency) frequency.value = String(beam.frequency || 0);
      if (!systemsSet) {
        const systems = [{ value: '', label: 'Hull' }, ...Object.keys(state?.systems || {}).map((id) => ({ value: id, label: state.systems[id].name || id }))];
        setOptions(system, systems, beam.system_target || '');
        systemsSet = true;
      }
      const enabled = beam.firing_enabled !== false;
      autofire.setAttribute('aria-pressed', String(enabled));
      autofire.dataset.pressed = String(enabled);
    },
  };
}

export function beamInfoStrip(ctx) {
  const frequencies = Array.from({ length: 21 }, (_, i) => ({ value: String(i), label: `${400 + i * 20} THz` }));
  const frequency = selector(ctx.theme, frequencies, {
    testid: 'beam-frequency',
    onChange: () => send(ctx, { cmd: 'beam_frequency', value: Number(frequency.value) }),
  });
  const system = selector(ctx.theme, [], { testid: 'beam-system', onChange: () => send(ctx, { cmd: 'beam_system', value: system.value }) });
  const autofire = toggleButton(ctx.theme, 'Autofire', true, {
    onClick: (event) => {
      const value = event.currentTarget.getAttribute('aria-pressed') !== 'true';
      event.currentTarget.setAttribute('aria-pressed', String(value));
      event.currentTarget.dataset.pressed = String(value);
      send(ctx, { cmd: 'beam_firing', value });
    },
  });
  const node = h('div', { class: 'ee-native-beam-strip' },
    h('span', { class: 'ee-native-beam-label', text: 'Beams' }),
    frequency,
    system,
    autofire,
  );
  let systemsSet = false;
  return {
    node,
    update(state) {
      node.hidden = !state?.presence?.beam_weapons;
      const beam = state?.beam_system || {};
      if (document.activeElement !== frequency) frequency.value = String(beam.frequency || 0);
      if (!systemsSet) {
        const systems = [{ value: '', label: 'Hull' }, ...Object.keys(state?.systems || {}).map((id) => ({ value: id, label: state.systems[id].name || id }))];
        setOptions(system, systems, beam.system_target || '');
        systemsSet = true;
      }
      const enabled = beam.firing_enabled !== false;
      autofire.setAttribute('aria-pressed', String(enabled));
      autofire.dataset.pressed = String(enabled);
    },
  };
}

export function shieldsEnableButton(ctx) {
  const toggle = toggleButton(ctx.theme, 'Shields', false, {
    onClick: () => send(ctx, { cmd: 'shields', value: !Boolean(current?.shields?.active) }),
  });
  const node = h('div', { class: 'ee-native-shield-toggle' }, toggle);
  let current = null;
  return {
    node,
    update(state) {
      current = state;
      node.hidden = !state?.presence?.shields;
      const active = Boolean(state?.shields?.active);
      toggle.setAttribute('aria-pressed', String(active));
      toggle.dataset.pressed = String(active);
    },
  };
}

export function tubeControls(ctx) {
  const types = h('div', { class: 'ee-list' });
  const rows = h('div', { class: 'ee-list' });
  const node = panel(ctx.theme, {
    title: 'Missile tubes',
    children: [types, rows],
  });
  let selectedType = 0;
  let typeSignature = '';
  const typeButtons = new Map();
  const tubeWidgets = new Map();

  function tubeDirectionName(direction) {
    const d = ((direction % 360) + 360) % 360;
    if (d <= 45 || d >= 315) return 'Front';
    if (d < 135) return 'Right';
    if (d < 225) return 'Rear';
    return 'Left';
  }

  function stateLabel(tube) {
    if (tube.state === 'loaded') return `${tubeDirectionName(tube.direction)}: ${tube.type_loaded_name || 'Loaded'}`;
    if (tube.state === 'loading') return 'Loading';
    if (tube.state === 'unloading') return 'Unloading';
    if (tube.state === 'firing') return 'Firing';
    return `${tubeDirectionName(tube.direction)}: Empty`;
  }

  function ensureTypes(state) {
    const list = (state?.missile_types || []).filter((type) => type.storage_max > 0 && type.player_weapon !== false);
    const signature = list.map((type) => `${type.index}:${type.storage}:${type.storage_max}`).join('|');
    if (signature === typeSignature) return;
    typeSignature = signature;
    typeButtons.clear();
    types.replaceChildren();
    for (const type of list) {
      const btn = toggleButton(ctx.theme, `${type.name || type.index} [${type.storage}/${type.storage_max}]`, false, {
        icon: type.icon,
        onClick: () => {
          selectedType = type.index;
          for (const [index, button] of typeButtons) {
            button.setAttribute('aria-pressed', String(index === selectedType));
            button.dataset.pressed = String(index === selectedType);
          }
        },
      });
      typeButtons.set(type.index, btn);
      types.append(btn);
    }
    if (!typeButtons.has(selectedType) && typeButtons.size) {
      selectedType = typeButtons.keys().next().value;
    }
    for (const [index, button] of typeButtons) {
      button.setAttribute('aria-pressed', String(index === selectedType));
      button.dataset.pressed = String(index === selectedType);
    }
  }

  function ensureTube(tube) {
    const key = tube.tube_index;
    if (tubeWidgets.has(key)) return tubeWidgets.get(key);
    const load = button(ctx.theme, 'Load', {});
    const fire = button(ctx.theme, 'Fire', {});
    const progress = bar(ctx.theme);
    const progressBox = h('div', { class: 'ee-col' }, progress.node, h('span', { class: 'ee-small ee-muted', text: '' }));
    const card = h('div', { class: 'ee-tube', dataset: { tube: String(key) } },
      h('div', { class: 'ee-row' }, load, h('div', { class: 'ee-grow' }, fire)),
      progressBox,
    );
    rows.append(card);
    const widget = { card, load, fire, progress, progressLabel: progressBox.querySelector('span') };
    load.addEventListener('click', () => {
      const current = stateTubes.get(key);
      if (!current) return;
      if (current.state === 'empty') send(ctx, { cmd: 'load_tube', tube: key, missile_type: selectedType });
      else if (current.state === 'loaded') send(ctx, { cmd: 'unload_tube', tube: key });
    });
    fire.addEventListener('click', () => {
      const current = stateTubes.get(key);
      if (!current || current.state !== 'loaded') return;
      send(ctx, { cmd: 'fire_tube', tube: key, target: ctx.selectedTargetId || '' });
    });
    tubeWidgets.set(key, widget);
    return widget;
  }

  let stateTubes = new Map();
  return {
    node,
    update(state) {
      ensureTypes(state);
      const tubes = state?.tubes || [];
      stateTubes = new Map(tubes.map((tube) => [tube.tube_index, tube]));
      const active = new Set(tubes.map((tube) => tube.tube_index));
      for (const [key, widget] of tubeWidgets) {
        if (!active.has(key)) widget.card.hidden = true;
      }
      for (const tube of tubes) {
        const widget = ensureTube(tube);
        widget.card.hidden = false;
        widget.load.textContent = tube.state === 'loaded' ? 'Unload' : 'Load';
        widget.load.disabled = !['empty', 'loaded'].includes(tube.state) || (tube.state === 'empty' && !typeButtons.size);
        widget.fire.textContent = stateLabel(tube);
        widget.fire.disabled = tube.state !== 'loaded';
        const progress = tube.state === 'loading' || tube.state === 'unloading';
        widget.progress.node.hidden = !progress;
        if (progress) {
          const value = tube.state === 'loading' ? 1 - (tube.delay / Math.max(tube.load_time || 1, 1)) : tube.delay / Math.max(tube.load_time || 1, 1);
          widget.progress.set(Math.max(0, Math.min(1, value)));
          widget.progressLabel.textContent = tube.state === 'loading' ? 'Loading' : 'Unloading';
        }
      }
    },
  };
}

export function shieldControls(ctx) {
  const frequencies = Array.from({ length: 21 }, (_, i) => ({ value: String(i), label: `${400 + i * 20} THz` }));
  const frequency = selector(ctx.theme, frequencies, { testid: 'shield-frequency' });
  const status = h('span', { class: 'ee-kv-value', text: '--' });
  const toggle = toggleButton(ctx.theme, 'Shields', false, {
    onClick: () => send(ctx, { cmd: 'shields', value: !Boolean(current?.shields?.active) }),
  });
  const calibrate = button(ctx.theme, 'Calibrate', {
    onClick: () => send(ctx, { cmd: 'shield_frequency', value: Number(frequency.value) }),
  });
  const node = panel(ctx.theme, {
    title: 'Shields',
    children: [
      kv(ctx.theme, 'Status', status),
      h('div', { class: 'ee-row' }, toggle),
      h('div', { class: 'ee-row' }, label('Frequency'), frequency, calibrate),
    ],
  });
  let current = null;
  return {
    node,
    update(state) {
      current = state;
      node.hidden = !state?.presence?.shields;
      const calibration = Number(state?.shields?.calibration_delay || 0);
      const frequencyValue = Number(state?.shields?.frequency ?? 0);
      if (document.activeElement !== frequency) frequency.value = String(Math.max(0, frequencyValue));
      const active = Boolean(state?.shields?.active);
      toggle.setAttribute('aria-pressed', String(active));
      toggle.dataset.pressed = String(active);
      calibrate.disabled = calibration > 0;
      frequency.disabled = calibration > 0;
      status.textContent = calibration > 0 ? `Calibrating ${format(calibration, 1)}s` : (active ? 'Up' : 'Down');
    },
  };
}

export function targetControls(ctx, contacts, selectedId, onSelect) {
  const list = contactList(ctx.theme, contacts, selectedId, (contact) => {
    onSelect?.(contact);
    send(ctx, { cmd: 'target', value: contact.id });
  });
  const node = panel(ctx.theme, { title: 'Targets', children: [h('div', { class: 'ee-scroll', style: { maxHeight: '260px' } }, list.node)] });
  return {
    node,
    update(state, nextContacts, nextSelected) {
      list.update(nextContacts, nextSelected);
    },
  };
}

export function engineeringStats(ctx) {
  const energy = h('span', { class: 'ee-kv-value', text: '--' });
  const hull = h('span', { class: 'ee-kv-value', text: '--' });
  const front = h('span', { class: 'ee-kv-value', text: '--' });
  const rear = h('span', { class: 'ee-kv-value', text: '--' });
  const coolant = h('span', { class: 'ee-kv-value', text: '--' });
  const node = h('div', { class: 'ee-native-eng-stats' },
    kv(ctx.theme, 'Energy', energy, { icon: 'gui/icons/energy.png' }),
    kv(ctx.theme, 'Hull', hull, { icon: 'gui/icons/hull.png' }),
    kv(ctx.theme, 'Shields', front, { icon: 'gui/icons/shields-fore.png' }),
    kv(ctx.theme, 'Shields', rear, { icon: 'gui/icons/shields-aft.png' }),
    kv(ctx.theme, 'Coolant', coolant, { icon: 'gui/icons/coolant.png' }),
  );
  return {
    node,
    update(state) {
      energy.textContent = `${format(state?.energy ?? 0, 0)} (${format(state?.energy_rate ?? 0, 0)}/min)`;
      hull.textContent = percent(state?.hull ?? 0);
      front.textContent = percent(state?.shield_front ?? state?.shields?.entries?.[0]?.percentage ?? 0);
      rear.textContent = percent(state?.shield_rear ?? state?.shields?.entries?.[1]?.percentage ?? 0);
      let used = 0;
      for (const system of Object.values(state?.systems || {})) used += system.coolant || 0;
      const max = state?.coolant?.max || 0;
      coolant.textContent = max > 0 ? `${format(Math.max(0, max - used), 1)} / ${format(max, 1)}` : '--';
    },
  };
}

export function engineeringControls(ctx, opts = {}) {
  const systemOrder = ['reactor', 'beamweapons', 'missilesystem', 'maneuvering', 'impulse', 'warpdrive', 'jumpdrive', 'frontshield', 'rearshield', 'utilitybeam', 'dockingbay', 'sensors'];
  const orderedSystems = (state) => {
    const systems = state?.systems || {};
    const ids = systemOrder.filter((id) => systems[id]);
    for (const id of Object.keys(systems)) if (!ids.includes(id)) ids.push(id);
    return ids.map((id) => [id, systems[id]]);
  };
  const rows = h('div', { class: 'ee-native-system-rows' });
  const cards = new Map();
  const coolantMax = h('span', { class: 'ee-native-coolant-value', text: '10.0' });
  let selected = null;
  let currentState = null;

  const coolantRemaining = new ProgressSlider(ctx.theme, {
    min: 0, max: 10, value: 10, color: 'rgba(32,128,128,0.5)',
    onChange: (value) => distributeCoolant(value),
  });
  const powerSlider = new NativeSlider(ctx.theme, {
    min: 0, max: 3, value: 1, vertical: true, step: 0.5, snaps: [0, 0.5, 1, 1.5, 2, 2.5, 3],
    snapDistance: 0.01, fillColor: 'rgba(192,192,32,0.5)',
    onChange: (value) => { if (selected) send(ctx, { cmd: 'power', system: selected, value }); },
  });
  const coolantSlider = new NativeSlider(ctx.theme, {
    min: 0, max: 10, value: 0, vertical: true, step: 0.1, snaps: [0, 2.5, 5, 7.5, 10],
    snapDistance: 0.01, fillColor: 'rgba(32,128,128,0.5)',
    onChange: (value) => { if (selected) send(ctx, { cmd: 'coolant', system: selected, value }); },
  });
  powerSlider.setEnabled(false);
  coolantSlider.setEnabled(false);

  const header = h('div', { class: 'ee-native-system-header' },
    h('div', { class: 'ee-native-system-head-name' }),
    icon(ctx.theme, 'gui/icons/system_health.png'),
    icon(ctx.theme, 'gui/icons/status_overheat.png'),
    icon(ctx.theme, 'gui/icons/energy.png'),
    h('div', { class: 'ee-native-coolant-head' },
      icon(ctx.theme, 'gui/icons/coolant.png'),
      coolantRemaining.node,
      coolantMax,
    ),
  );

  const table = h('div', { class: 'ee-native-system-table' }, header, rows);
  const pcBox = h('div', { class: 'ee-native-pc-box' },
    h('div', { class: 'ee-native-pc-col' },
      h('span', { class: 'ee-native-pc-label', text: 'Power' }),
      powerSlider.node,
    ),
    h('div', { class: 'ee-native-pc-col' },
      h('span', { class: 'ee-native-pc-label', text: 'Coolant' }),
      coolantSlider.node,
    ),
  );
  const node = h('div', { class: 'ee-native-engineering-controls' }, table, pcBox);

  function selectedInfo() {
    return selected ? currentState?.systems?.[selected] : null;
  }

  function distributeCoolant(unused) {
    const systems = Object.values(currentState?.systems || {});
    if (!systems.length) return;
    const coolant = currentState?.coolant || {};
    const newMax = Math.max(0, (coolant.max || 0) - unused);
    const totalRequested = systems.reduce((sum, system) => sum + (system.coolant_request || 0), 0);
    if (newMax < totalRequested && totalRequested > 0) {
      for (const system of systems) {
        const next = (system.coolant_request || 0) * newMax / totalRequested;
        send(ctx, { cmd: 'coolant', system: system.id, value: next });
      }
    } else {
      const add = (newMax - totalRequested) / systems.length;
      for (const system of systems) {
        const next = Math.max(0, Math.min(10, (system.coolant_request || 0) + add));
        send(ctx, { cmd: 'coolant', system: system.id, value: next });
      }
    }
  }

  function ensureRows(state) {
    for (const [id, system] of orderedSystems(state)) {
      if (cards.has(id)) continue;
      const healthFill = h('div', { class: 'ee-native-bar-fill' });
      const healthBar = h('div', { class: 'ee-native-bar' }, healthFill,
        h('span', { class: 'ee-native-bar-label', text: '100%' }));
      const heatFill = h('div', { class: 'ee-native-bar-fill' });
      const heatBar = h('div', { class: 'ee-native-bar' }, heatFill);
      const power = new ProgressSlider(ctx.theme, {
        min: 0, max: 3, value: system.power ?? 1, color: 'rgba(192,192,32,0.5)',
        onChange: (value) => send(ctx, { cmd: 'power', system: id, value }),
      });
      const coolant = new ProgressSlider(ctx.theme, {
        min: 0, max: 10, value: system.coolant ?? 0, color: 'rgba(32,128,128,0.5)',
        onChange: (value) => send(ctx, { cmd: 'coolant', system: id, value }),
      });
      const name = toggleButton(ctx.theme, system.name || id, false, {
        icon: systemIcon(id),
        class: 'ee-native-system-name',
        onClick: () => {
          selected = id;
          for (const [otherId, card] of cards) {
            card.name.setAttribute('aria-pressed', String(otherId === selected));
            card.name.dataset.pressed = String(otherId === selected);
          }
          syncSliders();
        },
      });
      const row = h('div', { class: 'ee-native-system-row', dataset: { system: id } },
        name, healthBar, heatBar, power.node, coolant.node);
      cards.set(id, { row, name, healthFill, healthBar, heatFill, heatBar, power, coolant });
      rows.append(row);
    }
  }

  function syncSliders() {
    const info = selectedInfo();
    if (!info) {
      powerSlider.setEnabled(false);
      coolantSlider.setEnabled(false);
      return;
    }
    powerSlider.setEnabled(true);
    coolantSlider.setEnabled(true);
    if (!powerSlider.isDragging()) powerSlider.setValue(info.power_request ?? info.power ?? 0);
    if (!coolantSlider.isDragging()) coolantSlider.setValue(info.coolant_request ?? info.coolant ?? 0);
    powerSlider.setActual(info.power ?? 0);
    coolantSlider.setActual(info.coolant ?? 0);
  }

  return {
    node,
    update(state) {
      currentState = state;
      ensureRows(state);
      const powerMax = state?.coolant?.present || state?.reactor?.present === true ? 3 : (state?.presence?.reactor ? 3 : 1);
      for (const [id, system] of orderedSystems(state)) {
        const card = cards.get(id);
        if (!card) continue;
        if (!card.power.isDragging()) card.power.setValue(system.power ?? 0);
        if (!card.coolant.isDragging()) card.coolant.setValue(system.coolant ?? 0);
        card.power.setRange(0, powerMax);
        card.power.setMarker(system.power_request || null);
        card.coolant.setMarker(system.coolant_request || null);
        const health = Number(system.health ?? 1);
        const f = Math.max(0, Math.min(1, health));
        card.healthFill.style.width = `${Math.round(Math.max(0, Math.min(1, Math.abs(health))) * 100)}%`;
        card.healthFill.style.backgroundColor = health < 0 ? 'rgba(128,32,32,0.75)' : `rgba(64, ${Math.round(128 * f)}, ${Math.round(64 * f)}, 0.75)`;
        card.healthBar.querySelector('.ee-native-bar-label').textContent = `${Math.round(health * 100)}%`;
        const heat = Number(system.heat || 0);
        card.heatFill.style.width = `${Math.round(Math.max(0, Math.min(1, heat)) * 100)}%`;
        card.heatFill.style.backgroundColor = `rgba(128, ${Math.round(32 + 96 * (1 - Math.max(0, Math.min(1, heat))))}, 32, 0.75)`;
      }
      const coolant = state?.coolant || {};
      let used = 0;
      for (const system of Object.values(state?.systems || {})) used += system.coolant || 0;
      const remaining = Math.max(0, (coolant.max || 0) - used);
      coolantRemaining.setRange(0, coolant.max || 10);
      if (!coolantRemaining.isDragging()) coolantRemaining.setValue(remaining);
      coolantMax.textContent = `${format(remaining, 1)}`;
      // Keep the power/coolant sliders in sync with the selected system.
      syncSliders();
    },
  };
}

export function scienceInfo(ctx) {
  const callsign = valueText('--', 'science-callsign');
  const distanceValue = valueText('--', 'science-distance');
  const bearing = valueText('--', 'science-bearing');
  const type = valueText('--', 'science-type');
  const faction = valueText('--', 'science-faction');
  const hull = valueText('--', 'science-hull');
  const shields = valueText('--', 'science-shields');
  const scanState = valueText('--', 'science-scan-state');
  const description = h('div', { class: 'ee-scroll ee-small', style: { maxHeight: '260px', whiteSpace: 'pre-wrap' } });
  const node = panel(ctx.theme, {
    title: 'Scan data',
    children: [
      kv(ctx.theme, 'Callsign', callsign),
      kv(ctx.theme, 'Distance', distanceValue),
      kv(ctx.theme, 'Bearing', bearing),
      kv(ctx.theme, 'Type', type),
      kv(ctx.theme, 'Faction', faction),
      kv(ctx.theme, 'Hull', hull),
      kv(ctx.theme, 'Shields', shields),
      kv(ctx.theme, 'Scan', scanState),
      description,
    ],
  });
  return {
    node,
    update(state) {
      const target = state?.target?.details || state?.science?.target || {};
      const scanned = target.scan_state === 'simple' || target.scan_state === 'full';
      callsign.textContent = target.callsign || '--';
      distanceValue.textContent = target.id ? `${format(target.distance || 0, 0)}u` : '--';
      bearing.textContent = target.id ? `${format(target.bearing || 0, 0)}°` : '--';
      type.textContent = scanned ? (target.type_name || target.type || '--') : 'Unknown';
      faction.textContent = scanned ? (target.faction_name || target.faction || '--') : 'Unknown';
      hull.textContent = scanned && target.id ? percent(target.hull) : '--';
      const shieldEntries = scanned ? (target.shields?.entries || []) : [];
      shields.textContent = scanned && target.id
        ? shieldEntries.map((entry) => percent(entry.percentage)).join(' / ') || '--'
        : '--';
      scanState.textContent = target.scan_state || '--';
      const scan = state?.science || {};
      const text = scanned && target.description
        ? (target.description[target.scan_state] || target.description.full || '')
        : '';
      if (scan.delay > 0) description.textContent = `Scanning... ${format(scan.delay, 1)}s remaining.`;
      else description.textContent = scanned ? (text || 'No scan data.') : 'Scan required.';
    },
  };
}

export function commsControls(ctx) {
  const stateNode = valueText('inactive', 'comms-state');
  const targetNode = valueText('--', 'comms-target');
  const status = h('div', { class: 'ee-small ee-muted', text: 'No active communications.' });
  const message = h('div', { class: 'ee-small', style: { whiteSpace: 'pre-wrap', minHeight: '40px' } });
  const replies = h('div', { class: 'ee-list' });
  const text = textEntry(ctx.theme, { placeholder: 'Message to player', testid: 'comms-text' });
  const open = button(ctx.theme, 'Open comms', { onClick: () => send(ctx, { cmd: 'comms_open', value: ctx.selectedTargetId || '' }) });
  const close = button(ctx.theme, 'Close', { onClick: () => send(ctx, { cmd: 'comms_close' }) });
  const answer = button(ctx.theme, 'Answer', { onClick: () => send(ctx, { cmd: 'comms_answer', value: true }) });
  const ignore = button(ctx.theme, 'Ignore', { onClick: () => send(ctx, { cmd: 'comms_answer', value: false }) });
  const sendButton = button(ctx.theme, 'Send', { onClick: () => { send(ctx, { cmd: 'comms_send_player', value: text.value }); text.value = ''; } });
  const node = panel(ctx.theme, {
    title: 'Communications',
    children: [
      kv(ctx.theme, 'State', stateNode),
      kv(ctx.theme, 'Target', targetNode),
      status,
      h('div', { class: 'ee-row' }, open, close, answer, ignore),
      message,
      scroll(replies, { class: 'ee-fill' }),
      h('div', { class: 'ee-row' }, text, sendButton),
    ],
  });
  let builtReplies = '';
  return {
    node,
    update(state) {
      const comms = state?.comms || {};
      const available = Boolean(state?.presence?.comms) && comms.available !== false;
      node.hidden = !available;
      if (!available) return;
      const commsState = comms.state || 'inactive';
      stateNode.textContent = commsState;
      targetNode.textContent = comms.target_name || comms.target || '--';
      message.textContent = comms.incoming_message || '';
      open.hidden = commsState !== 'inactive';
      close.hidden = commsState === 'inactive';
      answer.hidden = commsState !== 'being_hailed' && commsState !== 'being_hailed_gm';
      ignore.hidden = answer.hidden;
      if (commsState === 'opening') status.textContent = 'Opening communications...';
      else if (answer.hidden === false) status.textContent = 'Incoming hail.';
      else if (commsState === 'failed') status.textContent = 'No reply.';
      else if (commsState === 'broken') status.textContent = 'Communications were suddenly cut.';
      else if (commsState === 'closed') status.textContent = 'Channel closed.';
      else if (commsState === 'inactive') status.textContent = 'No active communications.';
      else status.textContent = '';
      const signature = JSON.stringify(comms.replies || []);
      if (signature !== builtReplies) {
        builtReplies = signature;
        clear(replies);
        for (const reply of comms.replies || []) {
          replies.append(button(ctx.theme, reply.message || `Reply ${reply.index + 1}`, {
            onClick: () => send(ctx, { cmd: 'comms_send', value: reply.index }),
          }));
        }
      }
    },
  };
}

export function waypointControls(ctx, opts = {}) {
  const setSelect = selector(ctx.theme, [{ value: '1', label: 'Set 1' }, { value: '2', label: 'Set 2' }, { value: '3', label: 'Set 3' }, { value: '4', label: 'Set 4' }], { testid: 'waypoint-set' });
  const route = toggleButton(ctx.theme, 'Show as route', false, {
    onClick: (event) => {
      const value = event.currentTarget.getAttribute('aria-pressed') !== 'true';
      event.currentTarget.setAttribute('aria-pressed', String(value));
      event.currentTarget.dataset.pressed = String(value);
      send(ctx, { cmd: 'waypoint_route', value, set_id: Number(setSelect.value) });
    },
  });
  const place = toggleButton(ctx.theme, opts.placeLabel || 'Place waypoint', false, {
    onClick: (event) => {
      const value = event.currentTarget.getAttribute('aria-pressed') !== 'true';
      event.currentTarget.setAttribute('aria-pressed', String(value));
      event.currentTarget.dataset.pressed = String(value);
      ctx.setWaypointMode?.(value);
    },
  });
  const node = panel(ctx.theme, {
    title: opts.title || 'Waypoints',
    children: [
      h('div', { class: 'ee-row' }, setSelect, place, route),
      h('div', { class: 'ee-row' },
        button(ctx.theme, 'Delete selected', { onClick: () => send(ctx, { cmd: 'waypoint_remove', index: Number(opts.getSelectedWaypoint?.() || 0), set_id: Number(setSelect.value) }) }),
        opts.extra || null),
      h('div', { class: 'ee-list', 'data-role': 'waypoint-list' }),
    ],
  });
  const list = node.querySelector('[data-role="waypoint-list"]');
  let signature = '';
  return {
    node,
    update(state) {
      const settings = state?.settings || {};
      setSelect.disabled = !settings.enable_multiple_waypoint_sets;
      route.disabled = !settings.enable_waypoint_routes;
      const routes = state?.waypoints?.routes || [];
      const active = routes[Number(setSelect.value) - 1] === true;
      route.setAttribute('aria-pressed', String(active));
      route.dataset.pressed = String(active);
      const points = state?.waypoints?.points || [];
      const next = `${opts.getSelectedWaypoint?.() || 0}|` + points.map((point) => `${point.id}:${point.set_id}:${point.x.toFixed(0)}:${point.y.toFixed(0)}`).join('|');
      if (next !== signature) {
        signature = next;
        list.replaceChildren();
        for (const point of points) {
          const selected = Number(opts.getSelectedWaypoint?.()) === point.id;
          list.append(h('button', {
            type: 'button',
            class: 'ee-list-item',
            dataset: { selected: String(selected) },
            text: `Waypoint ${point.set_id}-${point.id}  (${Math.round(point.x)}, ${Math.round(point.y)})`,
            onclick: () => {
              opts.onSelectWaypoint?.(point);
              signature = '';
            },
          }));
        }
        if (!points.length) list.append(h('div', { class: 'ee-muted ee-small', text: 'No waypoints.' }));
      }
    },
  };
}

export function customFunctions(ctx, position) {
  const node = panel(ctx.theme, { title: 'Ship functions', children: [] });
  let signature = '';
  return {
    node,
    update(state) {
      const functions = (state?.custom_functions || []).filter((fn) => !position || !fn.positions?.length || fn.positions.includes(position));
      node.hidden = !functions.length;
      const next = functions.map((fn) => `${fn.name}:${fn.caption}:${fn.type}`).join('|');
      if (next === signature) return;
      signature = next;
      clear(node);
      node.append(h('h2', { class: 'ee-heading', text: 'Ship functions' }));
      if (!functions.length) node.append(h('div', { class: 'ee-muted ee-small', text: 'No custom functions.' }));
      for (const fn of functions) {
        if (fn.type === 'button') {
          node.append(button(ctx.theme, fn.caption || fn.name, { onClick: () => send(ctx, { cmd: 'custom_function', name: fn.name }) }));
        } else {
          node.append(h('div', { class: 'ee-small' }, h('strong', { text: fn.caption || fn.name })));
        }
      }
    },
  };
}

export function droneControls(ctx) {
  const available = h('div', { class: 'ee-list' });
  const linked = valueText('--', 'drone-linked');
  const impulse = slider(ctx.theme, { min: -1, max: 1, step: 0.05, value: 0 });
  const heading = spinner(ctx.theme, { min: 0, max: 360, step: 1, value: 0 });
  const tubeSelect = selector(ctx.theme, [], { testid: 'drone-tube' });
  const angle = spinner(ctx.theme, { min: 0, max: 360, step: 1, value: 0 });
  const node = panel(ctx.theme, {
    title: 'Drone control',
    children: [
      kv(ctx.theme, 'Linked', linked),
      scroll(available, { class: 'ee-scroll', style: { maxHeight: '180px' } }),
      h('div', { class: 'ee-row' }, label('Heading'), heading,
        button(ctx.theme, 'Set', { onClick: () => send(ctx, { cmd: 'drone_rotate', value: Number(heading.value) }) })),
      h('div', { class: 'ee-row' }, label('Impulse'), impulse,
        button(ctx.theme, 'Set', { onClick: () => send(ctx, { cmd: 'drone_impulse', value: Number(impulse.value) }) })),
      h('div', { class: 'ee-row' }, label('Tube'), tubeSelect, label('Angle'), angle,
        button(ctx.theme, 'Fire', { onClick: () => send(ctx, { cmd: 'drone_fire_tube', tube: Number(tubeSelect.value), target_angle: Number(angle.value) }) })),
      h('div', { class: 'ee-row' },
        button(ctx.theme, 'Shields', { onClick: () => send(ctx, { cmd: 'drone_shields', value: true }) }),
        button(ctx.theme, 'Undock', { onClick: () => send(ctx, { cmd: 'drone_undock' }) }),
        button(ctx.theme, 'Abort dock', { onClick: () => send(ctx, { cmd: 'drone_abort_dock' }) })),
    ],
  });
  let signature = '';
  return {
    node,
    update(state) {
      const drones = state?.drones || {};
      linked.textContent = drones.linked || 'none';
      const sig = JSON.stringify((drones.available || []).map((d) => [d.id, d.callsign, d.hull]));
      if (sig !== signature) {
        signature = sig;
        clear(available);
        for (const drone of drones.available || []) {
          available.append(button(ctx.theme, drone.callsign || drone.id, {
            onClick: () => send(ctx, { cmd: 'drone_link', value: drone.id }),
          }));
        }
      }
      const tubes = state?.tubes || [];
      setOptions(tubeSelect, tubes.map((tube) => ({ value: String(tube.tube_index), label: `Tube ${tube.tube_index + 1}` })), tubeSelect.value);
    },
  };
}

export function briefingPanel(ctx) {
  const image = h('img', { class: 'ee-briefing-image', alt: 'Briefing page' });
  const mapCanvas = h('canvas', { class: 'ee-briefing-image', width: 900, height: 500, style: { display: 'none' } });
  const caption = h('div', { class: 'ee-title', style: { fontSize: '22px' } });
  const pageLabel = h('span', { class: 'ee-mono', text: '1 / 1' });
  const prev = button(ctx.theme, 'Previous', { onClick: () => { page = Math.max(0, page - 1); render(); } });
  const next = button(ctx.theme, 'Next', { onClick: () => { page = Math.min((state?.briefing?.pages || []).length - 1, page + 1); render(); } });
  let page = 0;
  let state = null;
  const navigation = h('div', { class: 'ee-row' }, prev, pageLabel, next);
  const node = panel(ctx.theme, { title: 'Briefing', children: [caption, image, mapCanvas, navigation] });

  function drawMap(map) {
    const keyframes = map?.keyframes || [];
    const keyframe = keyframes[Math.max(0, keyframes.length - 1)];
    if (!keyframe || !keyframe.entities?.length) return false;
    const ctx2d = mapCanvas.getContext('2d');
    const width = mapCanvas.width;
    const height = mapCanvas.height;
    ctx2d.clearRect(0, 0, width, height);
    ctx2d.fillStyle = 'rgba(4, 8, 12, 0.8)';
    ctx2d.fillRect(0, 0, width, height);
    const x = keyframe.camera_x || 0;
    const y = keyframe.camera_y || 0;
    const zoom = keyframe.zoom || 5000;
    const scale = Math.min(width, height) / (zoom * 2);
    ctx2d.strokeStyle = 'rgba(64, 64, 128, 0.35)';
    for (let i = 1; i < 8; i += 1) {
      ctx2d.beginPath();
      ctx2d.moveTo((width * i) / 8, 0); ctx2d.lineTo((width * i) / 8, height);
      ctx2d.moveTo(0, (height * i) / 8); ctx2d.lineTo(width, (height * i) / 8);
      ctx2d.stroke();
    }
    for (const entity of keyframe.entities) {
      if (!entity.visible) continue;
      const px = width / 2 + (entity.x - x) * scale;
      const py = height / 2 - (entity.y - y) * scale;
      const color = entity.color || '#ffffff';
      ctx2d.fillStyle = color;
      ctx2d.beginPath();
      ctx2d.arc(px, py, Math.max(3, (entity.size || 100) * scale * 0.5), 0, Math.PI * 2);
      ctx2d.fill();
      if (entity.label) {
        ctx2d.fillStyle = '#ffffff';
        ctx2d.font = '14px sans-serif';
        ctx2d.fillText(entity.label, px + 7, py - 5);
      }
    }
    return true;
  }

  function render() {
    const pages = state?.briefing?.pages || [];
    if (!pages.length) {
      caption.textContent = 'No briefing available.';
      image.removeAttribute('src');
      image.style.display = 'none';
      mapCanvas.style.display = 'none';
      pageLabel.textContent = '0 / 0';
      navigation.hidden = true;
      return;
    }
    navigation.hidden = false;
    page = Math.max(0, Math.min(page, pages.length - 1));
    const entry = pages[page];
    caption.textContent = entry.caption || `Page ${page + 1}`;
    pageLabel.textContent = `${page + 1} / ${pages.length}`;
    const hasMap = drawMap(entry.map);
    mapCanvas.style.display = hasMap ? 'block' : 'none';
    if (!hasMap && entry.image) {
      image.src = ctx.theme.assetUrl(entry.image);
      image.style.display = 'block';
    } else {
      image.removeAttribute('src');
      image.style.display = 'none';
    }
  }
  return {
    node,
    update(next) {
      state = next;
      render();
    },
  };
}

export function spectatorPanel(ctx) {
  const radar = radarPanel(ctx, { title: 'Strategic view', mode: 'rectangular', rangeMode: 'strategic', rectangular: true });
  return radar;
}

export function internalDamageView(ctx, opts = {}) {
  const grid = h('div', { class: 'ee-room-grid' });
  const node = opts.bare ? grid : panel(ctx.theme, { title: opts.title || 'Internal damage', children: [grid] });
  if (opts.bare) node.classList.add('ee-room-grid-bare');
  let signature = '';
  const roomNodes = new Map();
  return {
    node,
    update(state) {
      const rooms = state?.internal_rooms || {};
      const sig = JSON.stringify([rooms.rooms, rooms.doors, (rooms.crew || []).map((crew) => [crew.id, crew.x, crew.y, crew.direction, crew.action])]);
      if (sig === signature) { updateRoomColors(state); return; }
      signature = sig;
      grid.replaceChildren();
      roomNodes.clear();
      const list = rooms.rooms || [];
      if (!list.length) {
        grid.append(h('div', { class: 'ee-muted', text: 'No internal rooms.' }));
        return;
      }
      const minX = Math.min(...list.map((room) => room.x));
      const minY = Math.min(...list.map((room) => room.y));
      const maxX = Math.max(...list.map((room) => room.x + room.w));
      const maxY = Math.max(...list.map((room) => room.y + room.h));
      const parent = grid.parentElement;
      const availW = Math.max(120, (parent?.clientWidth || 560) - 12);
      const availH = Math.max(120, (parent?.clientHeight || 420) - 12);
      const cell = Math.max(10, Math.min(52, availW / Math.max(1, maxX - minX), availH / Math.max(1, maxY - minY)));
      grid.style.width = `${(maxX - minX) * cell + 12}px`;
      grid.style.height = `${(maxY - minY) * cell + 12}px`;
      for (const room of list) {
        const roomNode = h('div', {
          class: 'ee-room',
          dataset: { system: room.system || '' },
          style: {
            left: `${(room.x - minX) * cell + 6}px`,
            top: `${(room.y - minY) * cell + 6}px`,
            width: `${Math.max(1, room.w) * cell}px`,
            height: `${Math.max(1, room.h) * cell}px`,
          },
          title: room.system || '',
        });
        roomNode.style.backgroundImage = ctx.theme.image('ship_room') ? `url("${ctx.theme.image('ship_room')}")` : 'none';
        roomNode.style.backgroundSize = '100% 100%';
        roomNode.style.backgroundBlendMode = 'multiply';
        if (room.system) {
          roomNode.append(h('img', {
            class: 'ee-room-icon',
            draggable: 'false',
            src: ctx.theme.assetUrl(systemIcon(room.system)),
            alt: room.system,
          }));
          roomNodes.set(room.system, roomNode);
        }
        grid.append(roomNode);
      }
      const doorImage = ctx.theme.image('ship_door');
      for (const door of rooms.doors || []) {
        grid.append(h('div', {
          class: 'ee-door',
          dataset: { horizontal: String(Boolean(door.horizontal)) },
          style: {
            left: `${(door.x - minX) * cell + 6 + (door.horizontal ? 0 : -cell / 2)}px`,
            top: `${(door.y - minY) * cell + 6 + (door.horizontal ? -cell / 2 : 0)}px`,
            width: `${cell}px`,
            height: `${cell}px`,
            backgroundImage: doorImage ? `url("${doorImage}")` : 'none',
            backgroundSize: '100% 100%',
            transform: door.horizontal ? 'none' : 'rotate(90deg)',
          },
        }));
      }
      for (const crew of rooms.crew || []) {
        const prefix = ctx.theme.image('ship_crew') || 'topdownCrew';
        const frame = crew.action === 1 ? Math.floor((crew.action_delay || 0) * 12) % 6 : 0;
        const direction = Number(crew.direction || 0);
        const rotation = direction === 3 ? 180 : direction === 4 ? 0 : direction === 2 ? 90 : -90;
        const sprite = h('img', {
          class: 'ee-crew-sprite',
          draggable: 'false',
          alt: '',
          src: ctx.theme.assetUrl(`${prefix}${frame}.png`),
          style: {
            left: `${(crew.x - minX) * cell + 6}px`,
            top: `${(crew.y - minY) * cell + 6}px`,
            width: `${cell}px`,
            height: `${cell}px`,
            transform: `rotate(${rotation}deg)`,
          },
        });
        const selection = h('div', {
          class: 'ee-crew-selection',
          hidden: true,
          style: {
            left: `${(crew.x - minX) * cell + 6}px`,
            top: `${(crew.y - minY) * cell + 6}px`,
            width: `${cell}px`,
            height: `${cell}px`,
            backgroundImage: ctx.theme.image('ship_crew.selected') ? `url("${ctx.theme.image('ship_crew.selected')}")` : 'none',
          },
        });
        const select = () => {
          ctx.selectedCrewId = crew.id;
          for (const other of grid.querySelectorAll('.ee-crew-selection')) other.hidden = true;
          selection.hidden = false;
          for (const other of grid.querySelectorAll('.ee-crew-sprite')) other.dataset.selected = 'false';
          sprite.dataset.selected = 'true';
        };
        sprite.addEventListener('click', (event) => {
          event.stopPropagation();
          select();
        });
        selection.addEventListener('click', (event) => {
          event.stopPropagation();
          select();
        });
        grid.append(sprite, selection);
      }
      grid.addEventListener('click', (event) => {
        if (!ctx.selectedCrewId) return;
        const rect = grid.getBoundingClientRect();
        const x = Math.floor((event.clientX - rect.left - 6) / cell) + minX;
        const y = Math.floor((event.clientY - rect.top - 6) / cell) + minY;
        send(ctx, { cmd: 'crew_move', value: ctx.selectedCrewId, x, y });
      });
      updateRoomColors(state);
    },
  };

  function updateRoomColors(state) {
    for (const [system, roomNode] of roomNodes) {
      const info = state?.systems?.[system];
      const health = info ? Number(info.health ?? 1) : 1;
      const f = Math.max(0, Math.min(1, health));
      roomNode.style.backgroundColor = `rgba(255, ${Math.round(255 * f)}, ${Math.round(255 * f)}, 1)`;
      roomNode.dataset.health = String(health);
    }
  }
}
