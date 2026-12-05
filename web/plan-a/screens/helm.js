import { h, kv, format } from '../ui.js';
import {
  radarPanel, propulsionControls, combatManeuverControl, dockingButton,
  customFunctions, send,
} from './controls.js';

export function createHelm(ctx) {
  let state = null;
  const radar = radarPanel(ctx, {
    bare: true,
    showAuto: true,
    showRange: false,
    title: 'Helm radar',
    onClick: (world) => {
      const contact = closestContact(state, world);
      if (contact) {
        ctx.setSelectedTarget(contact.id);
        radar.radar.setSelected(contact.id);
        send(ctx, { cmd: 'target', value: contact.id });
        return;
      }
      if (state?.radar_origin) {
        const dx = world.x - state.radar_origin.x;
        const dy = world.y - state.radar_origin.y;
        const bearing = (Math.atan2(dx, -dy) * 180 / Math.PI + 360) % 360;
        send(ctx, { cmd: 'rotate', value: bearing });
      }
    },
  });
  const propulsion = propulsionControls(ctx);
  const combat = combatManeuverControl(ctx);
  const docking = dockingButton(ctx);
  const functions = customFunctions(ctx, 'helms');

  const energy = h('span', { class: 'ee-kv-value', text: '--' });
  const heading = h('span', { class: 'ee-kv-value', text: '--' });
  const velocity = h('span', { class: 'ee-kv-value', text: '--' });
  const stats = h('div', { class: 'ee-native-info ee-abs-top-left', style: { top: '20px' } },
    kv(ctx.theme, 'Energy', energy, { icon: 'gui/icons/energy.png' }),
    kv(ctx.theme, 'Heading', heading, { icon: 'gui/icons/heading.png' }),
    kv(ctx.theme, 'Velocity', velocity, { icon: 'gui/icons/speed.png' }),
  );

  const node = h('div', { class: 'ee-station' },
    h('div', { class: 'ee-radar-stage' }, radar.node),
    stats,
    h('div', { class: 'ee-abs-top-center', style: { top: '8px', zIndex: '6' } }, radar.controls),
    h('div', { class: 'ee-abs', style: { left: '20px', bottom: '76px' } }, propulsion.node),
    h('div', { class: 'ee-abs-bottom-left', style: { width: '300px' } }, docking.node),
    h('div', { class: 'ee-abs-bottom-right' }, combat.node),
    h('div', { class: 'ee-native-right', style: { top: '150px' } }, functions.node),
  );

  return {
    node,
    update(next) {
      state = next;
      radar.update(next);
      radar.radar.setSelected(ctx.selectedTargetId);
      propulsion.update(next);
      combat.update(next);
      docking.update(next);
      functions.update(next);
      energy.textContent = format(next?.energy ?? 0, 0);
      heading.textContent = `${Math.round(next?.heading || 0)}°`;
      velocity.textContent = format(next?.velocity ?? 0, 0);
    },
  };
}

export function closestContact(state, world) {
  const contacts = state?.radar || [];
  const threshold = (state?.radar_range || 5000) * 0.03;
  let best = null;
  let bestDistance = Infinity;
  for (const contact of contacts) {
    const x = contact.world_x ?? ((state?.radar_origin?.x || 0) + (contact.x || 0));
    const y = contact.world_y ?? ((state?.radar_origin?.y || 0) + (contact.y || 0));
    const distance = Math.hypot(world.x - x, world.y - y);
    if (distance < bestDistance) {
      bestDistance = distance;
      best = contact;
    }
  }
  return bestDistance <= threshold ? best : null;
}
