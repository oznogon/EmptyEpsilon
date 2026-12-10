import { h, panel, clear } from '../ui.js';
import { commsControls, customFunctions } from './controls.js';

export function createComms(ctx) {
  const comms = commsControls(ctx);
  const functions = customFunctions(ctx, 'commsonly');
  const log = h('div', { class: 'ee-log' });
  const logPanel = panel(ctx.theme, { title: "Ship's log", children: [log] });
  const node = h('div', { class: 'ee-station' },
    h('div', { class: 'ee-abs', style: { left: '20px', right: '290px', top: '20px', bottom: '80px', overflow: 'auto' } }, comms.node),
    h('div', { class: 'ee-abs-bottom-center', style: { width: '50%', height: '96px', overflow: 'hidden' } }, logPanel),
    h('div', { class: 'ee-abs-top-right', style: { top: '140px', width: '250px' } }, functions.node),
  );
  let signature = '';
  return {
    node,
    update(state) {
      comms.update(state);
      functions.update(state);
      const entries = state?.ship_log || [];
      const next = JSON.stringify(entries);
      if (next === signature) return;
      signature = next;
      clear(log);
      if (!entries.length) log.append(h('div', { class: 'ee-muted', text: 'No log entries.' }));
      for (const entry of entries) {
        log.append(h('div', { class: 'ee-log-entry', style: { color: entry.color || '' } },
          entry.prefix ? h('span', { class: 'prefix', text: entry.prefix }) : null,
          h('span', { text: entry.text }),
        ));
      }
    },
  };
}
