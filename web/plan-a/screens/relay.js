import { h, panel, button, kv } from '../ui.js';
import { radarPanel, waypointControls, commsControls, send, customFunctions, alertControls } from './controls.js';
import { closestContact } from './helm.js';

export function createRelay(ctx) {
  let state = null;
  let waypointMode = false;
  let probeMode = false;
  let selectedWaypoint = 0;
  const alert = alertControls(ctx);
  const comms = commsControls(ctx);
  const functions = customFunctions(ctx, 'relay');
  const callsign = h('span', { class: 'ee-kv-value', text: '--' });
  const faction = h('span', { class: 'ee-kv-value', text: '--' });
  const reputation = h('span', { class: 'ee-kv-value', text: '--' });
  const info = panel(ctx.theme, {
    title: 'Relay',
    children: [kv(ctx.theme, 'Callsign', callsign), kv(ctx.theme, 'Faction', faction), kv(ctx.theme, 'Reputation', reputation)],
  });
  const waypointCtx = {
    ...ctx,
    setWaypointMode: (value) => { waypointMode = value; },
  };
  const waypoints = waypointControls(waypointCtx, {
    title: 'Operations',
    getSelectedWaypoint: () => selectedWaypoint,
    onSelectWaypoint: (point) => { selectedWaypoint = point.id; },
    extra: button(ctx.theme, 'Launch probe', {
      onClick: () => { probeMode = true; ctx.toast?.('Click the radar to launch a probe'); },
    }),
  });
  const radar = radarPanel(ctx, {
    bare: true,
    zoom: true,
    zoomMin: 6250,
    zoomMax: 50000,
    rangeMode: 'long',
    title: 'Relay radar',
    mode: 'rectangular',
    rectangular: true,
    onClick: (world) => {
      const points = state?.waypoints?.points || [];
      const waypoint = points
        .map((point) => ({ point, distance: Math.hypot(world.x - point.x, world.y - point.y) }))
        .filter((entry) => entry.distance < 1000)
        .sort((a, b) => a.distance - b.distance)[0];
      if (waypoint) {
        selectedWaypoint = waypoint.point.id;
        return;
      }
      if (waypointMode) {
        send(ctx, { cmd: 'waypoint_add', x: world.x, y: world.y, set_id: 1 });
        return;
      }
      if (probeMode) {
        send(ctx, { cmd: 'launch_probe', x: world.x, y: world.y });
        probeMode = false;
        return;
      }
      const contact = closestContact(state, world);
      if (!contact) return;
      ctx.setSelectedTarget(contact.id);
      radar.radar.setSelected(contact.id);
      send(ctx, { cmd: 'comms_target', value: contact.id });
      send(ctx, { cmd: 'hacking_target', value: contact.id });
    },
  });
  const node = h('div', { class: 'ee-station' },
    radar.node,
    h('div', { class: 'ee-abs-top-left', style: { top: '50px', width: '250px', maxHeight: '48%', overflow: 'auto' } }, waypoints.node),
    h('div', { class: 'ee-abs-top-right', style: { top: '150px', bottom: '96px', width: '250px', overflow: 'auto' } },
      info,
      comms.node,
      functions.node,
    ),
    h('div', { class: 'ee-abs-bottom-left', style: { width: '280px' } }, radar.controls),
    h('div', { class: 'ee-abs-bottom-right' }, alert.node),
  );
  return {
    node,
    update(next) {
      state = next;
      radar.update(next);
      radar.radar.setSelected(ctx.selectedTargetId);
      alert.update(next);
      waypoints.update(next);
      comms.update(next);
      functions.update(next);
      const contact = (next?.radar || []).find((entry) => entry.id === ctx.selectedTargetId);
      callsign.textContent = contact?.callsign || '--';
      faction.textContent = contact?.faction_name || contact?.faction || '--';
      reputation.textContent = String(Math.round(next?.reputation ?? 0));
    },
  };
}
