import { h, kv } from '../ui.js';
import { radarPanel, send } from './controls.js';
import { closestContact } from './helm.js';

export function createStrategicMap(ctx, opts = {}) {
  let state = null;
  const callsign = h('span', { class: 'ee-kv-value', text: '--' });
  const faction = h('span', { class: 'ee-kv-value', text: '--' });
  const distance = h('span', { class: 'ee-kv-value', text: '--' });
  const info = h('div', { class: 'ee-native-info', style: { position: 'absolute', right: '20px', top: '150px', width: '250px' } },
    kv(ctx.theme, 'Callsign', callsign),
    kv(ctx.theme, 'Faction', faction),
    kv(ctx.theme, 'Distance', distance),
  );
  const radar = radarPanel(ctx, {
    bare: true,
    title: opts.title || 'Strategic map',
    mode: 'rectangular',
    rectangular: true,
    rangeMode: 'strategic',
    blocking: false,
    onClick: (world) => {
      if (opts.onClick) return opts.onClick(world);
      const contact = closestContact(state, world);
      if (contact) {
        ctx.setSelectedTarget(contact.id);
        send(ctx, { cmd: 'target', value: contact.id });
      }
    },
  });
  const node = h('div', { class: 'ee-station' },
    radar.node,
    h('div', { class: 'ee-abs-bottom-right' }, radar.controls),
    info,
  );
  return {
    node,
    update(next) {
      state = next;
      radar.update(next);
      const contact = (next?.radar || []).find((entry) => entry.id === ctx.selectedTargetId);
      callsign.textContent = contact?.callsign || '--';
      faction.textContent = contact?.faction_name || contact?.faction || '--';
      distance.textContent = contact?.distance != null ? `${Math.round(contact.distance)}` : '--';
    },
  };
}
