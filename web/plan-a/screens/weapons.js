import { h, kv, percent } from '../ui.js';
import {
  radarPanel, tubeControls, beamInfoStrip, shieldsEnableButton, customFunctions, send,
} from './controls.js';
import { closestContact } from './helm.js';

export function createWeapons(ctx) {
  let state = null;
  const radar = radarPanel(ctx, {
    bare: true,
    showAuto: true,
    showRange: false,
    showMissileTubes: true,
    title: 'Weapons radar',
    onClick: (world) => {
      const contact = closestContact(state, world);
      if (!contact) return;
      ctx.setSelectedTarget(contact.id);
      radar.radar.setSelected(contact.id);
      send(ctx, { cmd: 'target', value: contact.id });
    },
  });
  const tubes = tubeControls(ctx);
  const beams = beamInfoStrip(ctx);
  const shields = shieldsEnableButton(ctx);
  const functions = customFunctions(ctx, 'weapons');

  const energy = h('span', { class: 'ee-kv-value', text: '--' });
  const front = h('span', { class: 'ee-kv-value', text: '--' });
  const rear = h('span', { class: 'ee-kv-value', text: '--' });
  const stats = h('div', { class: 'ee-native-info ee-abs-top-left' },
    kv(ctx.theme, 'Energy', energy, { icon: 'gui/icons/energy.png' }),
    kv(ctx.theme, 'Shields', front, { icon: 'gui/icons/shields-fore.png' }),
    kv(ctx.theme, 'Shields', rear, { icon: 'gui/icons/shields-aft.png' }),
  );

  const node = h('div', { class: 'ee-station' },
    h('div', { class: 'ee-radar-stage radar-750' }, radar.node),
    stats,
    h('div', { class: 'ee-abs-top-center', style: { top: '8px', zIndex: '6' } }, radar.controls),
    h('div', { class: 'ee-abs-bottom-left ee-native-tubes' }, tubes.node),
    h('div', { class: 'ee-abs-bottom-center', style: { width: '620px' } }, beams.node),
    h('div', { class: 'ee-abs-bottom-right' }, shields.node),
    h('div', { class: 'ee-native-right', style: { top: '170px' } }, functions.node),
  );

  return {
    node,
    update(next) {
      state = next;
      radar.update(next);
      radar.radar.setSelected(ctx.selectedTargetId);
      tubes.update(next);
      beams.update(next);
      shields.update(next);
      functions.update(next);
      energy.textContent = percent(next?.energy_max ? next.energy / next.energy_max : 0);
      front.textContent = percent(next?.shield_front ?? next?.shields?.entries?.[0]?.percentage ?? 0);
      rear.textContent = percent(next?.shield_rear ?? next?.shields?.entries?.[1]?.percentage ?? 0);
    },
  };
}
