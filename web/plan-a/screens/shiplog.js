import { h, panel, clear } from '../ui.js';
import { customFunctions } from './controls.js';

export function createShipLog(ctx) {
  const list = h('div', { class: 'ee-log' });
  const logPanel = panel(ctx.theme, { title: "Ship's log", children: [list] });
  const functions = customFunctions(ctx, 'shiplog');
  const node = h('div', { class: 'ee-station' },
    h('div', { class: 'ee-abs', style: { left: '50px', right: '300px', top: '60px', bottom: '20px' } }, logPanel),
    h('div', { class: 'ee-abs-top-right', style: { top: '120px', width: '250px' } }, functions.node),
  );
  let signature = '';
  return {
    node,
    update(state) {
      functions.update(state);
      const entries = state?.ship_log || [];
      const nextSignature = JSON.stringify(entries);
      if (nextSignature === signature) return;
      signature = nextSignature;
      clear(list);
      if (!entries.length) list.append(h('div', { class: 'ee-muted', text: 'No log entries yet.' }));
      for (const entry of entries) {
        list.append(h('div', { class: 'ee-log-entry', style: { color: entry.color || '' } },
          entry.prefix ? h('span', { class: 'prefix', text: entry.prefix }) : null,
          h('span', { text: entry.text }),
        ));
      }
    },
  };
}
