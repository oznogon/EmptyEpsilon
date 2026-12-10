import { h } from '../ui.js';
import { radarPanel, customFunctions } from './controls.js';
import { closestContact } from './helm.js';

export function createRadarScreen(ctx) {
  let state = null;
  const radar = radarPanel(ctx, {
    bare: true,
    showAuto: true,
    showRange: true,
    title: 'Radar',
    onClick: (world) => {
      const contact = closestContact(state, world);
      if (contact) ctx.setSelectedTarget(contact.id);
    },
  });
  const functions = customFunctions(ctx, 'radarofficer');
  const node = h('div', { class: 'ee-station' },
    radar.node,
    h('div', { class: 'ee-abs-bottom-right' }, radar.controls),
    h('div', { class: 'ee-abs-top-right', style: { top: '120px', width: '250px' } }, functions.node),
  );
  return {
    node,
    update(next) {
      state = next;
      radar.update(next);
      functions.update(next);
    },
  };
}
