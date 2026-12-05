import { h, label, button, toggleButton, icon, meter, kv, percent, format, color } from '../ui.js';

export const POSITION_LABELS = {
  helms: 'Helm',
  weapons: 'Weapons',
  science: 'Science',
  engineering: 'Engineering',
  'engineering+': 'Engineering+',
  relay: 'Relay',
  tactical: 'Tactical',
  operations: 'Operations',
  singlepilot: 'Single Pilot',
  beamweapons: 'Beam Weapons',
  missileweapons: 'Missile Weapons',
  damagecontrol: 'Damage Control',
  powermanagement: 'Power Management',
  database: 'Database',
  dockingbay: 'Docking Bay',
  strategicmap: 'Strategic Map',
  commsonly: 'Comms',
  shiplog: "Ship's Log",
  radarofficer: 'Radar',
  targetanalysis: 'Target Analysis',
  briefingofficer: 'Briefing',
  droneoperations: 'Drone Operations',
};

export const POSITION_ICONS = {
  helms: 'gui/icons/station-helm.png',
  weapons: 'gui/icons/station-weapons.png',
  science: 'gui/icons/station-science.png',
  engineering: 'gui/icons/station-engineering.png',
  'engineering+': 'gui/icons/station-engineering.png',
  relay: 'gui/icons/station-relay.png',
  tactical: 'gui/icons/station-tactical.png',
  operations: 'gui/icons/station-operations.png',
  singlepilot: 'gui/icons/station-helm.png',
  beamweapons: 'gui/icons/station-weapons.png',
  missileweapons: 'gui/icons/station-weapons.png',
  damagecontrol: 'gui/icons/station-engineering.png',
  powermanagement: 'gui/icons/station-engineering.png',
  database: 'gui/icons/station-database.png',
  dockingbay: 'gui/icons/station-operations.png',
  strategicmap: 'gui/icons/station-strategic-map.png',
  commsonly: 'gui/icons/station-relay.png',
  shiplog: 'gui/icons/station-ship-log.png',
  radarofficer: 'gui/icons/station-tactical.png',
  targetanalysis: 'gui/icons/station-science.png',
  briefingofficer: 'gui/icons/station-briefing.png',
  droneoperations: 'gui/icons/station-operations.png',
};

export const SCREEN_POSITIONS = Object.keys(POSITION_LABELS);

export function positionLabel(position) {
  return POSITION_LABELS[position] || position || 'Station';
}

export function positionIcon(theme, position) {
  const path = POSITION_ICONS[position];
  return path ? theme.assetUrl(path) : '';
}

export function topbar(theme, state, actions) {
  const status = state?.status || 'connecting';
  const statusText = h('span', { class: 'ee-status-text', text: status });
  const dot = h('span', { class: 'ee-status-dot', dataset: { status } });
  const ship = h('strong', { class: 'ee-mono', text: state?.ship || 'No ship' });
  const hull = h('span', { class: 'ee-mono', text: percent(state?.hull) });
  const energy = h('span', { class: 'ee-mono', text: format(state?.energy, 0) });
  const clock = h('span', { class: 'ee-mono', text: state?.mission_time || '--:--' });
  const alert = h('span', { class: 'ee-alert', dataset: { alert: state?.alert || 'normal' }, text: state?.alert || 'normal' });

  const node = h('header', { class: 'ee-topbar' },
    h('span', { class: 'ee-brand', text: 'EmptyEpsilon' }),
    ship,
    h('span', { class: 'ee-spacer' }),
    h('span', { class: 'ee-status' }, dot, statusText),
    h('span', { class: 'ee-label', text: 'Hull' }), hull,
    h('span', { class: 'ee-label', text: 'Energy' }), energy,
    h('span', { class: 'ee-label', text: 'Clock' }), clock,
    alert,
  );

  return {
    node,
    update(next) {
      const statusValue = next?.status || 'connecting';
      dot.dataset.status = statusValue;
      statusText.textContent = statusValue;
      ship.textContent = next?.ship || 'No ship';
      hull.textContent = percent(next?.hull);
      energy.textContent = format(next?.energy, 0);
      clock.textContent = next?.mission_time || '--:--';
      alert.dataset.alert = next?.alert || 'normal';
      alert.textContent = next?.alert || 'normal';
    },
  };
}

export function stationTabs(theme, state, actions) {
  const positions = state?.available_positions || [];
  const active = state?.selected_position || state?.position || '';
  const node = h('div', { class: 'ee-station-tabs' });
  const buttons = new Map();
  for (const position of positions) {
    if (!POSITION_LABELS[position]) continue;
    const tab = h('button', {
      type: 'button',
      class: 'ee-station-tab',
      dataset: { position, selected: String(position === active) },
      onclick: () => actions.changePosition(position),
    }, positionIcon(theme, position) ? icon(theme, positionIcon(theme, position)) : null, positionLabel(position));
    buttons.set(position, tab);
    node.append(tab);
  }
  return {
    node,
    update(next) {
      const current = next?.selected_position || next?.position || '';
      for (const [position, tab] of buttons) tab.dataset.selected = String(position === current);
    },
  };
}

export function statsPanel(theme, state) {
  const hull = meter(theme, 'Hull', { class: 'hull', valueTestid: 'hull-value' });
  const shields = meter(theme, 'Shields', { class: 'shield', valueTestid: 'shield-value' });
  const energy = meter(theme, 'Energy', { class: 'energy', valueTestid: 'energy-value' });
  const node = h('section', { class: 'ee-panel' },
    h('h2', { class: 'ee-heading', text: 'Ship status' }),
    hull.node, shields.node, energy.node,
    kv(theme, 'Alert', state?.alert || 'normal', { testid: 'alert-value' }),
    kv(theme, 'Clock', state?.mission_time || '--', { testid: 'clock-value' }),
  );
  const shieldValue = node.querySelector('[data-testid="shield-value"]');
  return {
    node,
    update(next) {
      hull.set(next?.hull, percent(next?.hull));
      const front = next?.shield_front ?? next?.shields?.entries?.[0]?.percentage ?? 0;
      const rear = next?.shield_rear ?? next?.shields?.entries?.[1]?.percentage ?? 0;
      shields.set((front + rear) / 2, `${percent(front)} / ${percent(rear)}`);
      if (shieldValue) shieldValue.textContent = `${percent(front)} / ${percent(rear)}`;
      energy.set(next?.energy_max ? next.energy / next.energy_max : 0, `${format(next?.energy, 0)} / ${format(next?.energy_max, 0)}`);
      const alert = node.querySelector('[data-testid="alert-value"]');
      if (alert) alert.textContent = next?.alert || 'normal';
      const clock = node.querySelector('[data-testid="clock-value"]');
      if (clock) clock.textContent = next?.mission_time || '--';
    },
  };
}

export function crewTabs(theme, positions, selected, onSelect) {
  const node = h('div', { class: 'ee-chips' });
  for (const position of positions || []) {
    const chip = h('button', {
      type: 'button',
      class: 'ee-chip',
      dataset: { selected: String(position === selected) },
      text: positionLabel(position),
      onclick: () => onSelect(position),
    });
    node.append(chip);
  }
  return node;
}

export function kvList(theme, entries) {
  return h('div', {}, ...entries.map(([key, value, opts]) => kv(theme, key, value, opts)));
}

export function commandButton(theme, bridge, text, command, opts = {}) {
  return button(theme, text, {
    ...opts,
    onClick: () => {
      const response = bridge.sendCommand(command);
      if (opts.onResponse) opts.onResponse(response);
      return response;
    },
  });
}

export function toastHost() {
  return h('div', { class: 'ee-toast-host' });
}

export function showToast(host, message, isError = false) {
  if (!host) return;
  const node = h('div', { class: 'ee-toast', style: { color: isError ? '#ff8b96' : '' }, text: message });
  host.append(node);
  setTimeout(() => node.remove(), 3500);
}

export function reading(theme, labelText, valueNode, opts = {}) {
  return h('div', { class: 'ee-kv' }, label(labelText), valueNode);
}

export function valueText(initial = '--', testid = '') {
  return h('span', { class: 'ee-kv-value', text: initial, dataset: testid ? { testid } : {} });
}

export function relationColor(relation) {
  return { friendly: '#35c66b', hostile: '#ff4d5e', neutral: '#ffd166', unknown: '#9aa5b1' }[relation] || '#9aa5b1';
}

export function systemIcon(name) {
  return {
    reactor: 'gui/icons/system_reactor.png',
    beamweapons: 'gui/icons/system_beam.png',
    missilesystem: 'gui/icons/system_missile.png',
    maneuvering: 'gui/icons/system_maneuver.png',
    impulse: 'gui/icons/system_impulse.png',
    warpdrive: 'gui/icons/system_warpdrive.png',
    jumpdrive: 'gui/icons/system_jumpdrive.png',
    frontshield: 'gui/icons/shields-fore.png',
    rearshield: 'gui/icons/shields-aft.png',
    utilitybeam: 'gui/icons/system_utilitybeam.png',
    dockingbay: 'gui/icons/station-operations.png',
    sensors: 'gui/icons/station-science.png',
  }[name] || '';
}

export function contactList(theme, contacts, selectedId, onSelect) {
  const node = h('div', { class: 'ee-list' });
  const rows = new Map();
  let signature = '';
  function rebuild(list) {
    signature = JSON.stringify((list || []).map((contact) => [contact.id, contact.callsign, contact.relation, contact.faction]));
    rows.clear();
    node.replaceChildren();
    for (const contact of list || []) {
      const row = h('button', {
        type: 'button',
        class: 'ee-list-item',
        dataset: { relation: contact.relation || contact.faction || 'unknown', selected: String(contact.id === selectedId) },
        onclick: () => onSelect?.(contact),
      },
        h('span', { class: 'ee-grow', text: contact.callsign || contact.type_name || contact.id }),
        h('span', { class: 'ee-mono ee-small', text: `${format(contact.distance, 0)}u` }),
      );
      rows.set(contact.id, row);
      node.append(row);
    }
  }
  rebuild(contacts);
  return {
    node,
    update(nextContacts, nextSelected) {
      const list = nextContacts || [];
      const nextSignature = JSON.stringify(list.map((contact) => [contact.id, contact.callsign, contact.relation, contact.faction]));
      if (nextSignature !== signature) rebuild(list);
      for (const contact of list) {
        const row = rows.get(contact.id);
        if (!row) continue;
        row.dataset.selected = String(contact.id === nextSelected);
        row.dataset.relation = contact.relation || contact.faction || 'unknown';
        const distanceNode = row.querySelector('.ee-small');
        if (distanceNode) distanceNode.textContent = `${format(contact.distance, 0)}u`;
      }
    },
  };
}
