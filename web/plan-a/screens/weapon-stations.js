import { h, kv, percent } from '../ui.js';
import { radarPanel, beamControls, tubeControls, customFunctions, send } from './controls.js';
import { closestContact } from './helm.js';

function weaponsStats(ctx) {
  const energy = h('span', { class: 'ee-kv-value', text: '--' });
  const front = h('span', { class: 'ee-kv-value', text: '--' });
  const rear = h('span', { class: 'ee-kv-value', text: '--' });
  return {
    node: h('div', { class: 'ee-native-info ee-abs-top-left' },
      kv(ctx.theme, 'Energy', energy, { icon: 'gui/icons/energy.png' }),
      kv(ctx.theme, 'Shields', front, { icon: 'gui/icons/shields-fore.png' }),
      kv(ctx.theme, 'Shields', rear, { icon: 'gui/icons/shields-aft.png' }),
    ),
    update(state) {
      energy.textContent = percent(state?.energy_max ? state.energy / state.energy_max : 0);
      front.textContent = percent(state?.shield_front ?? state?.shields?.entries?.[0]?.percentage ?? 0);
      rear.textContent = percent(state?.shield_rear ?? state?.shields?.entries?.[1]?.percentage ?? 0);
    },
  };
}

export function createBeamWeapons(ctx) {
  let state = null;
  const radar = radarPanel(ctx, {
    bare: true,
    showAuto: true,
    showRange: false,
    title: 'Beam radar',
    onClick: (world) => {
      const contact = closestContact(state, world);
      if (!contact) return;
      ctx.setSelectedTarget(contact.id);
      radar.radar.setSelected(contact.id);
      send(ctx, { cmd: 'beam_target', value: contact.id });
      send(ctx, { cmd: 'target', value: contact.id });
    },
  });
  const beams = beamControls(ctx);
  const stats = weaponsStats(ctx);
  const functions = customFunctions(ctx, 'weapons');
  const node = h('div', { class: 'ee-station' },
    h('div', { class: 'ee-radar-stage' }, radar.node),
    stats.node,
    h('div', { class: 'ee-abs-top-center', style: { top: '8px', zIndex: '6' } }, radar.controls),
    h('div', { class: 'ee-abs-bottom-left', style: { width: '300px' } }, beams.node),
    h('div', { class: 'ee-native-right', style: { top: '170px' } }, functions.node),
  );
  return {
    node,
    update(next) {
      state = next;
      radar.update(next);
      radar.radar.setSelected(ctx.selectedTargetId);
      beams.update(next);
      stats.update(next);
      functions.update(next);
    },
  };
}

export function createMissileWeapons(ctx) {
  let state = null;
  const radar = radarPanel(ctx, {
    bare: true,
    showAuto: true,
    showRange: false,
    showMissileTubes: true,
    title: 'Missile radar',
    onClick: (world) => {
      const contact = closestContact(state, world);
      if (!contact) return;
      ctx.setSelectedTarget(contact.id);
      radar.radar.setSelected(contact.id);
      send(ctx, { cmd: 'missile_target', value: contact.id });
      send(ctx, { cmd: 'target', value: contact.id });
    },
  });
  const tubes = tubeControls(ctx);
  const stats = weaponsStats(ctx);
  const functions = customFunctions(ctx, 'weapons');
  const node = h('div', { class: 'ee-station' },
    h('div', { class: 'ee-radar-stage' }, radar.node),
    stats.node,
    h('div', { class: 'ee-abs-top-center', style: { top: '8px', zIndex: '6' } }, radar.controls),
    h('div', { class: 'ee-abs-bottom-left ee-native-tubes' }, tubes.node),
    h('div', { class: 'ee-native-right', style: { top: '170px' } }, functions.node),
  );
  return {
    node,
    update(next) {
      state = next;
      radar.update(next);
      radar.radar.setSelected(ctx.selectedTargetId);
      tubes.update(next);
      stats.update(next);
      functions.update(next);
    },
  };
}
