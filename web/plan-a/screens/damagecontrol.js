import { h, kv, percent, format } from '../ui.js';
import { internalDamageView, customFunctions } from './controls.js';

export function createDamageControl(ctx) {
  const internal = internalDamageView(ctx, { bare: true });
  const functions = customFunctions(ctx, 'damagecontrol');
  const hull = h('span', { class: 'ee-kv-value', text: '--' });
  const shield = h('span', { class: 'ee-kv-value', text: '--' });
  const energy = h('span', { class: 'ee-kv-value', text: '--' });
  const rows = h('div', { class: 'ee-native-damcon-rows' });
  const cards = new Map();

  const left = h('div', { class: 'ee-abs-top-left', style: { width: '300px', top: '50px', bottom: '20px', overflow: 'auto' } },
    h('div', { class: 'ee-native-info', style: { width: '100%' } },
      kv(ctx.theme, 'Hull', hull),
      kv(ctx.theme, 'Shields', shield),
      kv(ctx.theme, 'Energy', energy),
    ),
    rows,
  );

  function ensureRows(state) {
    for (const [id, system] of Object.entries(state?.systems || {})) {
      if (cards.has(id)) continue;
      const healthFill = h('div', { class: 'ee-native-bar-fill' });
      const health = h('div', { class: 'ee-native-bar', style: { flex: '1 1 0' } }, healthFill,
        h('span', { class: 'ee-native-bar-label', text: '100%' }));
      const heatFill = h('div', { class: 'ee-native-bar-fill' });
      const heat = h('div', { class: 'ee-native-bar', style: { flex: '1 1 0' } }, heatFill);
      const powerFill = h('div', { class: 'ee-native-bar-fill' });
      const power = h('div', { class: 'ee-native-bar', style: { flex: '1 1 0' } }, powerFill);
      const coolantFill = h('div', { class: 'ee-native-bar-fill' });
      const coolant = h('div', { class: 'ee-native-bar', style: { flex: '1 1 0' } }, coolantFill);
      const row = h('div', { class: 'ee-native-damcon-group' },
        h('div', { class: 'ee-native-damcon-name', text: system.name || id }),
        h('div', { class: 'ee-native-damcon-bars' }, health, heat, power, coolant),
      );
      cards.set(id, { row, healthFill, health, heatFill, powerFill, coolantFill });
      rows.append(row);
    }
  }

  const node = h('div', { class: 'ee-station' },
    h('div', { class: 'ee-abs', style: { left: '300px', right: '0', top: '20px', bottom: '20px' } }, internal.node),
    left,
    h('div', { class: 'ee-abs-top-right', style: { width: '250px' } }, functions.node),
  );

  return {
    node,
    update(state) {
      internal.update(state);
      functions.update(state);
      ensureRows(state);
      for (const [id, system] of Object.entries(state?.systems || {})) {
        const card = cards.get(id);
        if (!card) continue;
        const healthValue = Number(system.health ?? 1);
        const f = Math.max(0, Math.min(1, healthValue));
        card.healthFill.style.width = `${Math.round(Math.max(0, Math.min(1, Math.abs(healthValue))) * 100)}%`;
        card.healthFill.style.backgroundColor = healthValue < 0 ? 'rgba(128,32,32,0.75)' : `rgba(64, ${Math.round(128 * f)}, 64, 0.75)`;
        card.heatFill.style.width = `${Math.round(Math.max(0, Math.min(1, system.heat || 0)) * 100)}%`;
        card.heatFill.style.backgroundColor = 'rgba(192,160,32,0.75)';
        card.powerFill.style.width = `${Math.round(Math.max(0, Math.min(1, (system.power || 0) / 3)) * 100)}%`;
        card.powerFill.style.backgroundColor = 'rgba(192,192,32,0.75)';
        card.coolantFill.style.width = `${Math.round(Math.max(0, Math.min(1, (system.coolant || 0) / 10)) * 100)}%`;
        card.coolantFill.style.backgroundColor = 'rgba(32,128,128,0.75)';
      }
      hull.textContent = percent(state?.hull ?? 0);
      shield.textContent = percent(state?.shields?.entries?.[0]?.percentage ?? 0);
      energy.textContent = format(state?.energy ?? 0, 0);
    },
  };
}
