import { h } from '../ui.js';
import { briefingPanel } from './controls.js';

export function createBriefing(ctx) {
  const briefing = briefingPanel(ctx);
  const node = h('div', { class: 'ee-grid' }, briefing.node);
  return {
    node,
    update(state) {
      briefing.update(state);
    },
  };
}
