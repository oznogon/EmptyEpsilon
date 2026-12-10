import { h } from '../ui.js';
import {
  engineeringControls, engineeringStats, selfDestructControls, customFunctions,
  shieldControls, internalDamageView,
} from './controls.js';

export function createEngineering(ctx, opts = {}) {
  const engineering = engineeringControls(ctx, { title: opts.plus ? 'Engineering+' : 'Engineering' });
  const stats = engineeringStats(ctx);
  const selfDestruct = selfDestructControls(ctx);
  const functions = customFunctions(ctx, opts.plus ? 'engineering+' : 'engineering');
  const shields = opts.plus ? shieldControls(ctx) : null;
  const internal = internalDamageView(ctx, { bare: true });

  const node = h('div', { class: 'ee-native-engineering' },
    h('div', { class: 'ee-native-eng-top' },
      h('div', { class: 'ee-native-eng-left' },
        selfDestruct.node,
        stats.node,
        shields?.node,
      ),
      h('div', { class: 'ee-native-eng-center' }, internal.node),
      h('div', { class: 'ee-native-eng-right' }, functions.node),
    ),
    h('div', { class: 'ee-native-eng-bottom' }, engineering.node),
  );

  return {
    node,
    update(state) {
      engineering.update(state);
      stats.update(state);
      selfDestruct.update(state);
      functions.update(state);
      internal.update(state);
      shields?.update(state);
    },
  };
}
