import { h, kv, format, ProgressSlider } from '../ui.js';
import { engineeringControls, customFunctions, send } from './controls.js';

export function createPowerManagement(ctx) {
  const engineering = engineeringControls(ctx, { title: 'Power management' });
  const functions = customFunctions(ctx, 'powermanagement');
  const energyValue = h('span', { class: 'ee-kv-value', text: '--' });
  const coolantValue = h('span', { class: 'ee-kv-value', text: '--' });
  const energyBar = new ProgressSlider(ctx.theme, { min: 0, max: 1, value: 0, color: 'rgba(192,192,32,0.55)' });
  const coolantBar = new ProgressSlider(ctx.theme, { min: 0, max: 1, value: 0, color: 'rgba(32,128,128,0.55)' });
  const status = h('div', { class: 'ee-native-power-status' },
    h('div', { class: 'ee-native-power-gauge' }, energyBar.node, kv(ctx.theme, 'Energy', energyValue, { icon: 'gui/icons/energy.png' })),
    h('div', { class: 'ee-native-power-gauge' }, coolantBar.node, kv(ctx.theme, 'Coolant', coolantValue, { icon: 'gui/icons/coolant.png' })),
  );
  const node = h('div', { class: 'ee-station ee-native-power' },
    status,
    h('div', { class: 'ee-native-power-body' }, engineering.node),
    h('div', { class: 'ee-abs-top-right', style: { top: '150px', width: '250px' } }, functions.node),
  );
  return {
    node,
    update(state) {
      engineering.update(state);
      functions.update(state);
      const max = state?.energy_max || 1;
      energyBar.setValue((state?.energy || 0) / max);
      energyValue.textContent = `${format(state?.energy ?? 0, 0)} / ${format(max, 0)}`;
      let used = 0;
      for (const system of Object.values(state?.systems || {})) used += system.coolant || 0;
      const coolantMax = state?.coolant?.max || 1;
      coolantBar.setValue(Math.max(0, coolantMax - used) / coolantMax);
      coolantValue.textContent = `${format(Math.max(0, coolantMax - used), 1)} / ${format(coolantMax, 1)}`;
    },
  };
}
