import { createStrategicMap } from './strategicmap.js';

export function createSpectatorMap(ctx) {
  return createStrategicMap(ctx, { title: 'Spectator map' });
}
