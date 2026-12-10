import { h, panel, clear, kv, scroll } from '../ui.js';

export function createDatabase(ctx) {
  const tree = h('div', { class: 'ee-database-tree' });
  const details = h('div', { class: 'ee-col' });
  const node = h('div', { class: 'ee-grid ee-grid-sidebar-left' },
    panel(ctx.theme, { title: 'Database', children: [scroll(tree, { class: 'ee-fill' })] }),
    panel(ctx.theme, { title: 'Entry', children: [details] }),
  );
  let selected = '';
  let signature = '';
  let byId = new Map();
  let entries = [];
  let loading = false;

  function loadEntries() {
    if (loading) return;
    loading = true;
    try {
      const next = ctx.bridge.getDatabase();
      if (Array.isArray(next) && next.length) {
        entries = next;
        signature = '';
        byId = new Map(entries.map((entry) => [entry.id, entry]));
        renderTree(entries);
        renderDetails();
      }
    } catch (error) {
      console.warn('[plan-a] database unavailable', error);
    } finally {
      loading = false;
    }
  }

  function renderDetails() {
    const entry = byId.get(selected);
    clear(details);
    if (!entry) {
      details.append(h('div', { class: 'ee-muted', text: 'Select a database entry.' }));
      return;
    }
    details.append(h('div', { class: 'ee-title', style: { fontSize: '24px' }, text: entry.name || 'Unnamed' }));
    if (entry.image) {
      details.append(h('img', {
        class: 'ee-briefing-image',
        style: { maxHeight: '260px' },
        src: ctx.theme.assetUrl(entry.image),
        alt: entry.name || '',
      }));
    }
    if (entry.description) details.append(h('div', { class: 'ee-small', style: { whiteSpace: 'pre-wrap' }, text: entry.description }));
    for (const pair of entry.key_values || []) details.append(kv(ctx.theme, pair.key, pair.value));
  }

  function renderTree(entries) {
    clear(tree);
    const children = new Map();
    for (const entry of entries) {
      const parent = entry.parent || '';
      if (!children.has(parent)) children.set(parent, []);
      children.get(parent).push(entry);
    }
    const addLevel = (parent, depth) => {
      for (const entry of children.get(parent) || []) {
        tree.append(h('button', {
          type: 'button',
          class: 'ee-database-entry',
          dataset: { selected: String(entry.id === selected) },
          style: { paddingLeft: `${8 + depth * 16}px` },
          text: entry.name || 'Unnamed',
          onclick: () => { selected = entry.id; renderTree(entries); renderDetails(); },
        }));
        addLevel(entry.id, depth + 1);
      }
    };
    addLevel('', 0);
    if (!entries.length) tree.append(h('div', { class: 'ee-muted', text: 'No database entries.' }));
  }

  return {
    node,
    update(state) {
      if (!entries.length) loadEntries();
      if (!entries.length) return;
      const nextSignature = entries.map((entry) => `${entry.id}:${entry.name}:${entry.parent}:${entry.key_values?.length}:${entry.description?.length}`).join('|');
      if (nextSignature !== signature) {
        signature = nextSignature;
        renderTree(entries);
        renderDetails();
      }
    },
  };
}
