import { h, kv, percent } from '../ui.js';
import {
  radarPanel, propulsionControls, combatManeuverControl, dockingButton,
  tubeControls, beamInfoStrip, customFunctions, send,
} from './controls.js';
import { closestContact } from './helm.js';

export function createTactical(ctx) {
  let state = null;
  const radar = radarPanel(ctx, {
    bare: true,
    showAuto: true,
    showRange: false,
    showMissileTubes: true,
    title: 'Tactical radar',
    onClick: (world) => {
      const contact = closestContact(state, world);
      if (contact) {
        ctx.setSelectedTarget(contact.id);
        radar.radar.setSelected(contact.id);
        send(ctx, { cmd: 'target', value: contact.id });
      } else if (state?.radar_origin) {
        const bearing = (Math.atan2(world.x - state.radar_origin.x, -(world.y - state.radar_origin.y)) * 180 / Math.PI + 360) % 360;
        send(ctx, { cmd: 'rotate', value: bearing });
      }
    },
  });
  const propulsion = propulsionControls(ctx);
  const combat = combatManeuverControl(ctx);
  const docking = dockingButton(ctx);
  const tubes = tubeControls(ctx);
  const beams = beamInfoStrip(ctx);
  const functions = customFunctions(ctx, 'tactical');

  const energy = h('span', { class: 'ee-kv-value', text: '--' });
  const heading = h('span', { class: 'ee-kv-value', text: '--' });
  const velocity = h('span', { class: 'ee-kv-value', text: '--' });
  const shields = h('span', { class: 'ee-kv-value', text: '--' });
  const stats = h('div', { class: 'ee-native-info ee-abs-top-left' },
    kv(ctx.theme, 'Energy', energy, { icon: 'gui/icons/energy.png' }),
    kv(ctx.theme, 'Heading', heading, { icon: 'gui/icons/heading.png' }),
    kv(ctx.theme, 'Velocity', velocity, { icon: 'gui/icons/speed.png' }),
    kv(ctx.theme, 'Shields', shields, { icon: 'gui/icons/shields.png' }),
  );

  const node = h('div', { class: 'ee-station' },
    h('div', { class: 'ee-radar-stage radar-750' }, radar.node),
    stats,
    h('div', { class: 'ee-abs-top-center', style: { top: '8px', zIndex: '6' } }, radar.controls),
    h('div', { class: 'ee-abs-bottom-left ee-native-tubes' }, tubes.node),
    h('div', { class: 'ee-abs-bottom-center', style: { width: '620px' } }, beams.node),
    h('div', { class: 'ee-abs-bottom-right', style: { bottom: '390px' } }, combat.node),
    h('div', { class: 'ee-abs-bottom-right', style: { bottom: '80px', width: '300px' } }, propulsion.node),
    h('div', { class: 'ee-abs-bottom-right', style: { width: '280px' } }, docking.node),
    h('div', { class: 'ee-native-right', style: { top: '170px' } }, functions.node),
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
      tubes.update(next);
      beams.update(next);
      functions.update(next);
      energy.textContent = percent(next?.energy_max ? next.energy / next.energy_max : 0);
      heading.textContent = `${Math.round(next?.heading || 0)}°`;
      velocity.textContent = percent(0);
      shields.textContent = percent(next?.shields?.entries?.[0]?.percentage ?? 0);
    },
  };
}
