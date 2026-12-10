import { h, kv, percent } from '../ui.js';
import {
  radarPanel, propulsionControls, combatManeuverControl, dockingButton,
  tubeControls, beamInfoStrip, shieldsEnableButton, commsControls, customFunctions, send,
} from './controls.js';
import { closestContact } from './helm.js';

export function createSinglePilot(ctx) {
  let state = null;
  const radar = radarPanel(ctx, {
    bare: true,
    showAuto: true,
    showRange: false,
    title: 'Bridge radar',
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
  const shields = shieldsEnableButton(ctx);
  const comms = commsControls(ctx);
  const functions = customFunctions(ctx, 'singlepilot');

  const energy = h('span', { class: 'ee-kv-value', text: '--' });
  const heading = h('span', { class: 'ee-kv-value', text: '--' });
  const velocity = h('span', { class: 'ee-kv-value', text: '--' });
  const shieldValue = h('span', { class: 'ee-kv-value', text: '--' });
  const stats = h('div', { class: 'ee-native-info', style: { position: 'absolute', right: '20px', bottom: '20px' } },
    kv(ctx.theme, 'Energy', energy, { icon: 'gui/icons/energy.png' }),
    kv(ctx.theme, 'Heading', heading, { icon: 'gui/icons/heading.png' }),
    kv(ctx.theme, 'Velocity', velocity, { icon: 'gui/icons/speed.png' }),
    kv(ctx.theme, 'Shields', shieldValue, { icon: 'gui/icons/shields.png' }),
  );

  const node = h('div', { class: 'ee-station' },
    h('div', { class: 'ee-radar-stage radar-650' }, radar.node),
    h('div', { class: 'ee-abs-top-left', style: { width: '250px' } }, docking.node),
    h('div', { class: 'ee-abs-top-left', style: { left: '270px', width: '250px' } }, shields.node),
    h('div', { class: 'ee-abs', style: { left: '20px', top: '80px', width: '420px' } }, propulsion.node),
    h('div', { class: 'ee-abs-top-center', style: { top: '8px', zIndex: '6' } }, radar.controls),
    h('div', { class: 'ee-abs-bottom-left ee-native-tubes' }, tubes.node),
    h('div', { class: 'ee-abs-bottom-center', style: { width: '500px' } }, beams.node),
    h('div', { class: 'ee-abs-bottom-right', style: { bottom: '200px', right: '300px' } }, combat.node),
    stats,
    h('div', { class: 'ee-native-right', style: { top: '170px' } }, functions.node, comms.node),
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
      shields.update(next);
      comms.update(next);
      functions.update(next);
      energy.textContent = percent(next?.energy_max ? next.energy / next.energy_max : 0);
      heading.textContent = `${Math.round(next?.heading || 0)}°`;
      velocity.textContent = percent(0);
      shieldValue.textContent = percent(next?.shield_front ?? next?.shields?.entries?.[0]?.percentage ?? 0);
    },
  };
}
