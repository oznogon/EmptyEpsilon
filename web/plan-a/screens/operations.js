import { h, kv } from '../ui.js';
import { radarPanel, scienceInfo, commsControls, waypointControls, send } from './controls.js';
import { closestContact } from './helm.js';

export function createOperations(ctx) {
  let state = null;
  let waypointMode = false;
  const info = scienceInfo(ctx);
  const comms = commsControls(ctx);
  const waypointCtx = { ...ctx, setWaypointMode: (value) => { waypointMode = value; } };
  const waypoints = waypointControls(waypointCtx, { title: 'Waypoints' });
  const reputation = h('span', { class: 'ee-kv-value', text: '--' });
  const clock = h('span', { class: 'ee-kv-value', text: '--' });
  const stats = h('div', { class: 'ee-native-info ee-abs-top-left', style: { top: '20px' } },
    kv(ctx.theme, 'Reputation', reputation),
    kv(ctx.theme, 'Clock', clock),
  );
  const radar = radarPanel(ctx, {
    bare: true,
    showAuto: true,
    zoom: true,
    ringStep: 5000,
    blocking: true,
    rangeMode: 'long',
    title: 'Operations radar',
    onClick: (world) => {
      if (waypointMode) {
        send(ctx, { cmd: 'waypoint_add', x: world.x, y: world.y, set_id: 1 });
        return;
      }
      const contact = closestContact(state, world);
      if (!contact) return;
      ctx.setSelectedTarget(contact.id);
      radar.radar.setSelected(contact.id);
      send(ctx, { cmd: 'target', value: contact.id });
      send(ctx, { cmd: 'scan_target', value: contact.id });
      send(ctx, { cmd: 'comms_target', value: contact.id });
    },
  });
  const node = h('div', { class: 'ee-station' },
    h('div', { class: 'ee-radar-stage ee-radar-science' }, radar.node),
    stats,
    h('div', { class: 'ee-abs-top-right', style: { top: '120px', bottom: '96px', width: '260px', overflow: 'auto' } },
      info.node,
      comms.node,
    ),
    h('div', { class: 'ee-abs-bottom-right', style: { right: '290px', bottom: '20px', width: '210px' } }, waypoints.node),
    h('div', { class: 'ee-abs-bottom-right' }, radar.controls),
  );
  return {
    node,
    update(next) {
      state = next;
      radar.update(next);
      radar.radar.setSelected(ctx.selectedTargetId);
      info.update(next);
      waypoints.update(next);
      comms.update(next);
      reputation.textContent = String(Math.round(next?.reputation ?? 0));
      clock.textContent = next?.mission_time || '--';
    },
  };
}
