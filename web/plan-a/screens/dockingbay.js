import { h, panel, icon, label, percent, clear, button, selector, setOptions, bar, format, kv } from '../ui.js';
import { send } from './controls.js';

export function createDockingBay(ctx) {
  let selectedIndex = -1;
  const berthList = h('div', { class: 'ee-list' });
  const details = h('div', { class: 'ee-col' });
  const moveTarget = selector(ctx.theme, [], { testid: 'move-target' });
  const progress = bar(ctx.theme);
  const progressLabel = h('span', { class: 'ee-small', text: '' });
  const operations = panel(ctx.theme, {
    title: 'Berth operations',
    children: [
      h('div', { class: 'ee-row' }, label('Move to'), moveTarget,
        button(ctx.theme, 'Move', { onClick: () => send(ctx, { cmd: 'move_internal', value: selectedBerth?.docked || '', berth: Number(moveTarget.value) }) }),
      ),
      h('div', { class: 'ee-row' },
        button(ctx.theme, 'Launch', { onClick: () => send(ctx, { cmd: 'launch_internal', value: selectedBerth?.docked || '' }) }),
        button(ctx.theme, 'Scramble hangars', { onClick: () => {
          for (const berth of current?.docking?.berths || []) {
            if (berth.type === 0 && berth.docked) send(ctx, { cmd: 'launch_internal', value: berth.docked });
          }
        } }),
      ),
      h('div', { class: 'ee-row' },
        button(ctx.theme, 'To berth', { onClick: () => send(ctx, { cmd: 'berth_transfer', berth: selectedIndex, direction: 1 }) }),
        button(ctx.theme, 'None', { onClick: () => send(ctx, { cmd: 'berth_transfer', berth: selectedIndex, direction: 0 }) }),
        button(ctx.theme, 'To carrier', { onClick: () => send(ctx, { cmd: 'berth_transfer', berth: selectedIndex, direction: -1 }) }),
      ),
      h('div', { class: 'ee-row' }, progress.node, progressLabel),
    ],
  });
  const unavailable = panel(ctx.theme, { title: 'Docking Bay', children: [h('div', { class: 'ee-muted', text: 'No docking bay on this ship.' })] });
  const available = h('div', { class: 'ee-grid ee-grid-sidebar-left' },
    panel(ctx.theme, { title: 'Berths', children: [h('div', { class: 'ee-scroll', children: [berthList] })] }),
    h('div', { class: 'ee-col' }, details, operations),
  );
  const node = h('div', { class: 'ee-col', style: { height: '100%' } }, unavailable, available);
  let current = null;
  let selectedBerth = null;
  let signature = '';

  function selectBerth(berth) {
    selectedIndex = berth?.index ?? -1;
    selectedBerth = berth;
    renderDetails();
  }

  function renderDetails() {
    clear(details);
    if (!selectedBerth) {
      details.append(h('div', { class: 'ee-muted', text: 'Select a berth.' }));
      return;
    }
    const berth = selectedBerth;
    details.append(h('div', { class: 'ee-row' },
      berth.icon ? icon(ctx.theme, ctx.theme.assetUrl(`${berth.icon}.png`)) : null,
      h('strong', { text: `Berth ${berth.index + 1}` }),
      h('span', { class: 'ee-small ee-muted', text: berth.type_name || '' }),
    ));
    if (!berth.docked) {
      details.append(h('div', { class: 'ee-muted', text: 'Empty berth.' }));
      details.append(button(ctx.theme, 'Generate supply drop', { onClick: () => send(ctx, { cmd: 'generate_supply', berth: berth.index }) }));
      return;
    }
    const entity = berth.details || {};
    const trace = berth.trace || {};
    details.append(h('div', { class: 'ee-row' },
      trace.icon ? icon(ctx.theme, ctx.theme.assetUrl(trace.icon)) : null,
      h('strong', { text: entity.callsign || trace.callsign || berth.docked }),
    ));
    details.append(kv(ctx.theme, 'Type', entity.type_name || entity.type || '--'));
    details.append(kv(ctx.theme, 'Hull', percent(entity.hull)));
    const shields = entity.shields?.entries || [];
    details.append(kv(ctx.theme, 'Shields', shields.map((entry) => percent(entry.percentage)).join(' / ') || '--'));
    if (Number.isFinite(berth.energy)) details.append(kv(ctx.theme, 'Energy', `${format(berth.energy, 0)} / ${format(berth.energy_max, 0)}`));
    if (Number.isFinite(berth.probes)) details.append(kv(ctx.theme, 'Probes', `${berth.probes} / ${berth.probes_max}`));
    for (const missile of berth.missiles || []) {
      if (missile.max > 0) details.append(kv(ctx.theme, `Missile ${missile.type}`, `${missile.amount} / ${missile.max}`));
    }
  }

  return {
    node,
    update(state) {
      current = state;
      const present = Boolean(state?.presence?.docking_bay);
      unavailable.hidden = present;
      available.hidden = !present;
      if (!present) return;
      const berths = state?.docking?.berths || [];
      const next = JSON.stringify(berths.map((berth) => [berth.index, berth.docked, berth.type_name, berth.move_progress]));
      if (next !== signature) {
        signature = next;
        berthList.replaceChildren();
        for (const berth of berths) {
          berthList.append(h('button', {
            type: 'button',
            class: 'ee-list-item',
            dataset: { selected: String(berth.index === selectedIndex), relation: berth.docked ? 'friendly' : 'unknown' },
            onclick: () => selectBerth(berth),
          },
            h('span', { class: 'ee-grow', text: `Berth ${berth.index + 1} · ${berth.type_name || ''}` }),
            h('span', { class: 'ee-small ee-muted', text: berth.docked ? 'occupied' : 'empty' }),
          ));
        }
        if (!berths.length) berthList.append(h('div', { class: 'ee-muted', text: 'No docking bay on this ship.' }));
        if (selectedIndex >= 0) selectedBerth = berths.find((berth) => berth.index === selectedIndex) || null;
        renderDetails();
        setOptions(moveTarget, berths.map((berth) => ({ value: String(berth.index), label: `Berth ${berth.index + 1}` })), String(Math.max(0, selectedIndex)));
      }
      const moving = (berths || []).find((berth) => berth.move_progress > 0);
      progress.node.hidden = !moving;
      if (moving) {
        progress.set(moving.move_progress);
        progressLabel.textContent = `Moving ${percent(moving.move_progress)}`;
      }
    },
  };
}
