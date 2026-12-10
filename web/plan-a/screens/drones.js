import { h, kv } from '../ui.js';
import { radarPanel, droneControls, customFunctions, send } from './controls.js';
import { closestContact } from './helm.js';

export function createDroneOperations(ctx) {
  let state = null;
  const drones = droneControls(ctx);
  const functions = customFunctions(ctx, 'droneoperations');
  const radar = radarPanel(ctx, {
    bare: true,
    showAuto: true,
    zoom: true,
    title: 'Drone radar',
    onClick: (world) => {
      const contact = closestContact(state, world);
      if (!contact) return;
      ctx.setSelectedTarget(contact.id);
      send(ctx, { cmd: 'drone_target', value: contact.id });
    },
  });
  const distance = h('span', { class: 'ee-kv-value', text: '--' });
  const heat = h('span', { class: 'ee-kv-value', text: '--' });
  const shields = h('span', { class: 'ee-kv-value', text: '--' });
  const energy = h('span', { class: 'ee-kv-value', text: '--' });
  const stats = h('div', { class: 'ee-native-info', style: { position: 'absolute', right: '20px', bottom: '20px' } },
    kv(ctx.theme, 'Distance', distance),
    kv(ctx.theme, 'Heat', heat),
    kv(ctx.theme, 'Shields', shields),
    kv(ctx.theme, 'Energy', energy),
  );
  const empty = h('div', { class: 'ee-empty-station', text: 'No drone controller available.' });
  const node = h('div', { class: 'ee-station' },
    empty,
    h('div', { class: 'ee-radar-stage radar-650' }, radar.node),
    h('div', { class: 'ee-abs-top-left', style: { top: '20px', width: '300px', maxHeight: '55%', overflow: 'auto' } }, drones.node),
    h('div', { class: 'ee-abs-bottom-left', style: { width: '280px' } }, radar.controls),
    stats,
    h('div', { class: 'ee-abs-top-right', style: { top: '120px', width: '250px' } }, functions.node),
  );
  return {
    node,
    update(next) {
      state = next;
      const present = Boolean(next?.presence?.drone_controller);
      empty.hidden = present;
      if (!present) return;
      radar.update(next);
      drones.update(next);
      functions.update(next);
      const linked = next?.drones?.linked_info || {};
      distance.textContent = linked.distance != null ? `${Math.round(linked.distance)}` : '--';
      heat.textContent = linked.heat != null ? `${Math.round(linked.heat * 100)}%` : '--';
      shields.textContent = linked.shields != null ? `${Math.round(linked.shields * 100)}%` : '--';
      energy.textContent = linked.energy != null ? String(Math.round(linked.energy)) : '--';
    },
  };
}
