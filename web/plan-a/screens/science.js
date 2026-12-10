import { h, panel, button } from '../ui.js';
import { radarPanel, scienceInfo, customFunctions, send } from './controls.js';
import { closestContact } from './helm.js';

export function createScience(ctx) {
  let state = null;
  const info = scienceInfo(ctx);
  const functions = customFunctions(ctx, 'science');
  const controls = panel(ctx.theme, {
    title: 'Science',
    children: [
      button(ctx.theme, 'Scan selected', {
        onClick: () => {
          if (!ctx.selectedTargetId) return;
          send(ctx, { cmd: 'target', value: ctx.selectedTargetId });
          send(ctx, { cmd: 'scan_target', value: ctx.selectedTargetId });
          send(ctx, { cmd: 'scan', value: ctx.selectedTargetId });
        },
      }),
      button(ctx.theme, 'Stop scan', { onClick: () => send(ctx, { cmd: 'scan_cancel' }) }),
      button(ctx.theme, 'Link to analysis', { onClick: () => send(ctx, { cmd: 'analysis_target', value: ctx.selectedTargetId || '' }) }),
    ],
  });
  const radar = radarPanel(ctx, {
    bare: true,
    showAuto: true,
    zoom: true,
    ringStep: 5000,
    blocking: true,
    rangeMode: 'long',
    title: 'Science radar',
    onClick: (world) => {
      const contact = closestContact(state, world);
      if (!contact) return;
      ctx.setSelectedTarget(contact.id);
      radar.radar.setSelected(contact.id);
      send(ctx, { cmd: 'target', value: contact.id });
      send(ctx, { cmd: 'scan_target', value: contact.id });
    },
  });
  const node = h('div', { class: 'ee-station' },
    h('div', { class: 'ee-radar-stage ee-radar-science' }, radar.node),
    h('div', { class: 'ee-abs-top-right', style: { top: '120px', bottom: '96px', width: '260px', overflow: 'auto' } },
      controls,
      info.node,
      functions.node,
    ),
    h('div', { class: 'ee-abs-bottom-right' }, radar.controls),
  );
  return {
    node,
    update(next) {
      state = next;
      radar.update(next);
      radar.radar.setSelected(ctx.selectedTargetId);
      info.update(next);
      functions.update(next);
    },
  };
}
