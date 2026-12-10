import { h, panel, heading, label, button, kv, clear, percent, textEntry } from '../ui.js';
import { positionLabel, positionIcon, crewTabs, POSITION_LABELS } from './common.js';
import { send } from './controls.js';

export function createMenu(ctx) {
  let selectedShipId = ctx.state?.ship_id || '';
  let selectedPosition = ctx.state?.selected_position || ctx.state?.position || '';
  let pendingShip = null;
  const status = h('div', { class: 'ee-title', text: 'Connecting…' });
  const detail = h('div', { class: 'ee-subtitle' });
  const shipList = h('div', { class: 'ee-menu-list' });
  const positionArea = h('div', { class: 'ee-chips' });
  const playerList = h('div', { class: 'ee-list' });
  const codeInput = textEntry(ctx.theme, { password: true, placeholder: 'Control code', testid: 'control-code' });
  const codeModal = h('div', { class: 'ee-modal', hidden: true },
    h('div', { class: 'ee-modal-box' },
      h('h2', { class: 'ee-heading', text: 'Enter control code' }),
      h('div', { class: 'ee-muted ee-small', text: 'This ship is protected by a control code.' }),
      codeInput,
      h('div', { class: 'ee-row', style: { marginTop: '12px' } },
        button(ctx.theme, 'Cancel', { onClick: () => { codeModal.hidden = true; pendingShip = null; } }),
        button(ctx.theme, 'Join', {
          onClick: () => {
            if (!pendingShip) return;
            const response = send(ctx, { cmd: 'ship', value: pendingShip.id, code: codeInput.value });
            if (response?.ok) {
              selectedShipId = pendingShip.id;
              selectedPosition = '';
              codeModal.hidden = true;
              pendingShip = null;
            } else {
              codeInput.value = '';
              codeInput.placeholder = 'Incorrect code — try again';
            }
          },
        }),
      ),
    ),
  );
  const content = h('div', { class: 'ee-menu' },
    panel(ctx.theme, {
      title: 'Ships',
      children: [shipList],
    }),
    h('div', { class: 'ee-col' },
      panel(ctx.theme, { title: 'Crew position', children: [positionArea] }),
      panel(ctx.theme, { title: 'Players', children: [playerList] }),
      panel(ctx.theme, {
        title: 'Views',
        children: [
          button(ctx.theme, 'Spectator map', { onClick: () => ctx.openSpectator?.() }),
        ],
      }),
    ),
  );
  const node = h('div', { class: 'ee-col', style: { height: '100%' } },
    h('div', { class: 'ee-panel' }, status, detail),
    content,
    codeModal,
  );

  let shipSignature = '';
  let playerSignature = '';
  let positionSignature = '';

  function selectShip(ship) {
    if (ship.control_code_required) {
      pendingShip = ship;
      codeInput.value = '';
      codeInput.placeholder = 'Control code';
      codeModal.hidden = false;
      codeInput.focus();
      return;
    }
    selectedShipId = ship.id;
    selectedPosition = '';
    const response = send(ctx, { cmd: 'ship', value: ship.id });
    if (response?.ok) status.textContent = `Selected ${ship.callsign || ship.id}`;
  }

  function selectPosition(position) {
    selectedPosition = position;
    send(ctx, { cmd: 'position', value: position });
  }

  return {
    node,
    update(state) {
      const ship = state?.ships?.find((entry) => entry.id === selectedShipId)
        || state?.ships?.find((entry) => entry.id === state?.ship_id);
      if (ship) selectedShipId = ship.id;
      const connected = state?.status === 'connected';
      status.textContent = connected ? (state?.ship || 'Select a ship') : (state?.status || 'connecting');
      detail.textContent = state?.error
        ? `Error: ${state.error}`
        : connected
          ? (state?.client_id >= 0 ? `Client ${state.client_id} connected` : 'Connected')
          : 'Waiting for the server to replicate the game state.';

      const ships = state?.ships || [];
      const nextShipSignature = JSON.stringify(ships.map((entry) => [entry.id, entry.callsign, entry.hull, entry.control_code_required]));
      if (nextShipSignature !== shipSignature) {
        shipSignature = nextShipSignature;
        clear(shipList);
        if (!ships.length) shipList.append(h('div', { class: 'ee-muted', text: 'No player ships are available yet.' }));
        for (const entry of ships) {
          shipList.append(h('button', {
            type: 'button',
            class: 'ee-menu-ship',
            dataset: { selected: String(entry.id === selectedShipId) },
            onclick: () => selectShip(entry),
          },
            h('strong', { class: 'ee-mono', text: entry.callsign || entry.id }),
            h('span', { class: 'ee-small ee-muted', text: `${entry.positions?.length || 0} positions · hull ${percent(entry.hull)}${entry.control_code_required ? ' · code required' : ''}` }),
          ));
        }
      } else {
        for (const child of shipList.children) {
          const entry = ships.find((item) => item.id === child.dataset.id);
          if (entry) child.dataset.selected = String(entry.id === selectedShipId);
        }
      }
      // Add ids to list items so the lightweight update above can find them.
      Array.from(shipList.children).forEach((child, index) => {
        if (ships[index]) {
          child.dataset.id = ships[index].id;
          child.dataset.selected = String(ships[index].id === selectedShipId);
        }
      });

      const positions = (ship?.positions || state?.available_positions || []).filter((position) => POSITION_LABELS[position]);
      const nextPositionSignature = `${ship?.id || ''}:${positions.join('|')}:${selectedPosition}`;
      if (nextPositionSignature !== positionSignature) {
        positionSignature = nextPositionSignature;
        clear(positionArea);
        if (!positions.length) positionArea.append(h('span', { class: 'ee-muted', text: 'Select a ship first.' }));
        for (const position of positions) {
          positionArea.append(h('button', {
            type: 'button',
            class: 'ee-chip',
            dataset: { position, selected: String(position === selectedPosition) },
            onclick: () => selectPosition(position),
          }, positionIcon(ctx.theme, position) ? h('img', { class: 'ee-icon', src: positionIcon(ctx.theme, position), alt: '' }) : null, positionLabel(position)));
        }
      }
      for (const chip of positionArea.children) {
        if (chip.dataset.position) chip.dataset.selected = String(chip.dataset.position === selectedPosition);
      }

      const players = state?.players || [];
      const nextPlayerSignature = JSON.stringify(players.map((player) => [player.client_id, player.name, player.position]));
      if (nextPlayerSignature !== playerSignature) {
        playerSignature = nextPlayerSignature;
        clear(playerList);
        for (const player of players) {
          playerList.append(h('div', { class: 'ee-list-item', dataset: { selected: String(player.is_self) } },
            h('span', { class: 'ee-grow', text: player.name || `Client ${player.client_id}` }),
            h('span', { class: 'ee-small ee-muted', text: player.position || 'idle' }),
          ));
        }
      }
    },
  };
}
