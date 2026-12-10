import { h, panel, kv, percent } from '../ui.js';

export function createTargetAnalysis(ctx) {
  const info = h('div', { class: 'ee-col' });
  const systems = h('div', { class: 'ee-list' });
  const description = h('div', { class: 'ee-scroll ee-small', style: { whiteSpace: 'pre-wrap' } });
  const frequencies = h('div', { class: 'ee-col' });
  const signatures = h('div', { class: 'ee-col' });
  const basic = panel(ctx.theme, { title: 'Analysis', children: [info] });
  const systemPanel = panel(ctx.theme, { title: 'Systems status', children: [h('div', { class: 'ee-scroll' }, systems)] });
  const descriptionPanel = panel(ctx.theme, { title: 'Description', children: [description] });
  const frequencyPanel = panel(ctx.theme, { title: 'Frequencies', children: [frequencies] });
  const signaturePanel = panel(ctx.theme, { title: 'Radar signatures', children: [signatures] });
  const empty = h('div', { class: 'ee-empty-station', text: 'No target selected for analysis.' });
  const columns = h('div', { class: 'ee-station ee-native-targetanalysis' },
    h('div', { class: 'ee-native-ta-left' }, descriptionPanel),
    h('div', { class: 'ee-native-ta-center' }, basic, systemPanel),
    h('div', { class: 'ee-native-ta-right' }, frequencyPanel, signaturePanel),
  );
  const node = h('div', { class: 'ee-station' }, empty, columns);
  let signature = '';
  return {
    node,
    update(state) {
      const target = state?.science?.analysis;
      if (!target || !target.id) {
        empty.hidden = false;
        columns.hidden = true;
        info.replaceChildren(h('div', { class: 'ee-muted', text: 'No analysis target linked.' }));
        systems.replaceChildren();
        description.textContent = '';
        frequencies.replaceChildren();
        signatures.replaceChildren();
        return;
      }
      empty.hidden = true;
      columns.hidden = false;
      const sig = JSON.stringify(target);
      if (sig === signature) return;
      signature = sig;
      info.replaceChildren(
        h('div', { class: 'ee-title', style: { fontSize: '24px' }, text: target.callsign || target.id }),
        kv(ctx.theme, 'Type', target.type_name || target.type || '--'),
        kv(ctx.theme, 'Faction', target.faction_name || target.faction || '--'),
        kv(ctx.theme, 'Relation', target.relation || '--'),
        kv(ctx.theme, 'Distance', target.distance != null ? `${Math.round(target.distance)}` : '--'),
        kv(ctx.theme, 'Hull', percent(target.hull)),
        kv(ctx.theme, 'Shields', percent(target.shields?.[0] ?? 0)),
        kv(ctx.theme, 'Scan', target.scan_state || '--'),
      );
      description.textContent = target.description?.[target.scan_state] || target.description?.full || '';
      const targetSystems = target.systems || {};
      systems.replaceChildren();
      for (const [id, system] of Object.entries(targetSystems)) {
        systems.append(h('div', { class: 'ee-row' }, h('span', { class: 'ee-grow', text: system.name || id }), h('span', { class: 'ee-mono', text: percent(system.health) })));
      }
      if (!Object.keys(targetSystems).length) systems.append(h('div', { class: 'ee-muted', text: 'No system data available.' }));
      frequencies.replaceChildren(
        kv(ctx.theme, 'Shield', target.shield_frequency != null ? `${target.shield_frequency} THz` : '--'),
        kv(ctx.theme, 'Beam', target.beam_frequency != null ? `${target.beam_frequency} THz` : '--'),
      );
      signatures.replaceChildren(
        kv(ctx.theme, 'Electrical', target.signature_electrical || '--'),
        kv(ctx.theme, 'Gravitational', target.signature_gravitational || '--'),
        kv(ctx.theme, 'Thermal', target.signature_thermal || '--'),
      );
    },
  };
}
