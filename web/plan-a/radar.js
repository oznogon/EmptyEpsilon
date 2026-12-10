// Canvas2D radar. Visual rules mirror EmptyEpsilon's RadarRenderSystem:
// world-space radius scaling, trace rotation, faction colors, and callsigns.

import { h, color } from './ui.js';

const NATIVE_FACTION_COLORS = {
  self: '#C0C0FF',
  unscanned: '#C0C0C0',
  hostile: '#FF0000',
  friendly: '#80FF80',
  neutral: '#8080FF',
  unknown: '#8080FF',
};

export class RadarView {
  constructor(theme, opts = {}) {
    this.theme = theme;
    this.opts = opts;
    this.canvas = h('canvas', { class: 'ee-radar-canvas', tabindex: '0' });
    this.node = h('div', { class: ['ee-radar', opts.class].filter(Boolean).join(' ') }, this.canvas);
    this.ctx = this.canvas.getContext('2d');
    this.state = null;
    this.mode = opts.mode || 'circular';
    this.autoRotate = opts.autoRotate !== false;
    this.range = opts.range || 5000;
    this.origin = { x: 0, y: 0 };
    this.selectedId = '';
    this.imageCache = new Map();
    this.ringStep = opts.ringStep || 1000;
    this.tintCache = new Map();
    this.transform = null;
    this.pointerDown = null;

    this.canvas.addEventListener('pointerdown', (event) => this.handleDown(event));
    this.canvas.addEventListener('pointermove', (event) => this.handleMove(event));
    this.canvas.addEventListener('pointerup', (event) => this.handleUp(event));
    this.canvas.addEventListener('pointercancel', () => { this.pointerDown = null; });
    this.resizeObserver = new ResizeObserver(() => this.draw());
    this.resizeObserver.observe(this.canvas);
  }

  get viewRotation() {
    if (!this.autoRotate) return 0;
    return ((this.state?.heading || 0) + 360) % 360;
  }

  setState(state) {
    this.state = state;
    if (state && this.opts.followRange !== false && typeof state.radar_range === 'number') {
      this.range = state.radar_range;
    }
    this.draw();
  }

  setRange(range) {
    this.range = Math.max(1, range);
    this.draw();
  }

  setAutoRotate(value) {
    this.autoRotate = Boolean(value);
    this.draw();
  }

  setSelected(id) {
    this.selectedId = id || '';
    this.draw();
  }

  setMode(mode) {
    this.mode = mode;
    this.draw();
  }

  worldToScreen(world) {
    if (!this.transform) return { x: 0, y: 0 };
    const { cx, cy, scale } = this.transform;
    let x = world.x - this.origin.x;
    let y = world.y - this.origin.y;
    const rotation = (this.viewRotation * Math.PI) / 180;
    if (rotation !== 0) {
      const rx = x * Math.cos(rotation) + y * Math.sin(rotation);
      const ry = -x * Math.sin(rotation) + y * Math.cos(rotation);
      x = rx;
      y = ry;
    }
    return { x: cx + x * scale, y: cy + y * scale };
  }

  screenToWorld(clientX, clientY) {
    if (!this.transform) return null;
    const rect = this.canvas.getBoundingClientRect();
    const px = (clientX - rect.left) * (this.canvas.width / Math.max(rect.width, 1));
    const py = (clientY - rect.top) * (this.canvas.height / Math.max(rect.height, 1));
    const { cx, cy, scale } = this.transform;
    let x = (px - cx) / scale;
    let y = (py - cy) / scale;
    const rotation = (this.viewRotation * Math.PI) / 180;
    if (rotation !== 0) {
      const rx = x * Math.cos(rotation) - y * Math.sin(rotation);
      const ry = x * Math.sin(rotation) + y * Math.cos(rotation);
      x = rx;
      y = ry;
    }
    return { x: x + this.origin.x, y: y + this.origin.y };
  }

  handleDown(event) {
    const world = this.screenToWorld(event.clientX, event.clientY);
    if (!world) return;
    this.pointerDown = world;
    this.canvas.setPointerCapture?.(event.pointerId);
  }

  handleMove(event) {
    if (!this.pointerDown || !this.opts.onDrag) return;
    const world = this.screenToWorld(event.clientX, event.clientY);
    if (world) this.opts.onDrag(world);
  }

  handleUp(event) {
    if (!this.pointerDown) return;
    const start = this.pointerDown;
    this.pointerDown = null;
    const world = this.screenToWorld(event.clientX, event.clientY);
    if (world && Math.hypot(world.x - start.x, world.y - start.y) < this.range * 0.01) {
      this.opts.onClick?.(world);
    }
  }

  imageFor(url) {
    if (!url) return null;
    if (!this.imageCache.has(url)) {
      const image = new Image();
      image.src = url;
      image.onload = () => this.draw();
      this.imageCache.set(url, image);
    }
    return this.imageCache.get(url);
  }

  tintImage(image, tint) {
    if (!image || !image.complete || !image.naturalWidth || !tint || tint === '#FFFFFFFF') return image;
    const key = `${image.src}|${tint}`;
    if (this.tintCache.has(key)) return this.tintCache.get(key);
    const canvas = document.createElement('canvas');
    canvas.width = image.naturalWidth;
    canvas.height = image.naturalHeight;
    const ctx = canvas.getContext('2d');
    ctx.drawImage(image, 0, 0);
    ctx.globalCompositeOperation = 'source-in';
    ctx.fillStyle = tint;
    ctx.fillRect(0, 0, canvas.width, canvas.height);
    this.tintCache.set(key, canvas);
    return canvas;
  }

  resize() {
    const rect = this.canvas.getBoundingClientRect();
    const dpr = window.devicePixelRatio || 1;
    const width = Math.max(1, Math.round((rect.width || this.opts.width || 360) * dpr));
    const height = Math.max(1, Math.round((rect.height || this.opts.height || 360) * dpr));
    if (this.canvas.width !== width || this.canvas.height !== height) {
      this.canvas.width = width;
      this.canvas.height = height;
    }
    return { width, height, dpr };
  }

  draw() {
    if (!this.ctx) return;
    const { width, height, dpr } = this.resize();
    const ctx = this.ctx;
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.clearRect(0, 0, width, height);

    const cx = width / 2;
    const cy = height / 2;
    const radius = Math.min(width, height) / 2 - 4 * dpr;
    const scale = radius / this.range;
    this.transform = { cx, cy, radius, scale, dpr };
    const state = this.state || {};
    this.origin = { x: state.radar_origin?.x || 0, y: state.radar_origin?.y || 0 };

    if (this.mode === 'rectangular') {
      ctx.fillStyle = 'rgba(2, 8, 14, 0.92)';
      ctx.fillRect(0, 0, width, height);
      this.drawSectorGrid(ctx, dpr, false);
    } else {
      ctx.fillStyle = 'rgba(20, 20, 20, 1)';
      ctx.beginPath();
      ctx.arc(cx, cy, radius, 0, Math.PI * 2);
      ctx.fill();
      ctx.save();
      ctx.beginPath();
      ctx.arc(cx, cy, radius, 0, Math.PI * 2);
      ctx.clip();
      this.drawRangeRings(ctx, dpr);
      this.drawSectorGrid(ctx, dpr, true);
    }

    this.drawRadarBlocking(ctx, dpr);
    this.drawZones(ctx, dpr);
    this.drawWaypoints(ctx, dpr);
    this.drawMissileTubes(ctx, dpr);
    this.drawContacts(ctx, dpr);
    this.drawOwnShip(ctx, dpr);
    if (this.mode !== 'rectangular') {
      ctx.restore();
      ctx.strokeStyle = color(this.theme.color('radar.outline'), 0.6);
      ctx.lineWidth = 2 * dpr;
      ctx.beginPath();
      ctx.arc(cx, cy, radius, 0, Math.PI * 2);
      ctx.stroke();
    }
  }

  drawRangeRings(ctx, dpr) {
    const { cx, cy, radius } = this.transform;
    const ringColor = color(this.theme.color('radar.range_indicators'), 0.66);
    ctx.strokeStyle = ringColor;
    ctx.lineWidth = Math.max(1, dpr);
    const step = this.ringStep > 0 ? this.ringStep : this.range / 4;
    const rings = [];
    for (let distance = step; distance < this.range && rings.length < 32; distance += step) {
      rings.push(distance);
    }
    if (!rings.length) rings.push(this.range);
    for (const distance of rings) {
      const r = (distance / this.range) * radius;
      ctx.beginPath();
      ctx.arc(cx, cy, r, 0, Math.PI * 2);
      ctx.stroke();
    }
    ctx.beginPath();
    ctx.moveTo(cx - radius, cy); ctx.lineTo(cx + radius, cy);
    ctx.moveTo(cx, cy - radius); ctx.lineTo(cx, cy + radius);
    ctx.stroke();

    ctx.fillStyle = color(this.theme.color('radar.range_indicators'), 0.9);
    ctx.font = `bold ${11 * dpr}px ${this.fontFamily()}`;
    ctx.textAlign = 'center';
    for (const distance of rings) {
      const r = (distance / this.range) * radius;
      ctx.fillText(`${(distance / 1000).toFixed(3).replace(/\.?0+$/, '')}U`, cx, cy - r - 4 * dpr);
    }
    ctx.textAlign = 'start';
  }

  drawSectorGrid(ctx, dpr, circular) {
    const { cx, cy, radius } = this.transform;
    ctx.strokeStyle = color(this.theme.color('radar.sector_grid'), 0.28);
    ctx.lineWidth = Math.max(1, dpr);
    if (!circular && this.mode === 'rectangular') {
      const { width, height } = this.canvas;
      for (let i = 1; i < 8; i += 1) {
        ctx.beginPath();
        ctx.moveTo((width * i) / 8, 0); ctx.lineTo((width * i) / 8, height);
        ctx.moveTo(0, (height * i) / 8); ctx.lineTo(width, (height * i) / 8);
        ctx.stroke();
      }
    }
  }


  drawRadarBlocking(ctx, dpr) {
    if (!this.opts.blocking) return;
    const blocks = this.state?.radar_blocks || [];
    if (!blocks.length) return;
    const { width, height } = this.canvas;
    for (const block of blocks) {
      const distance = Math.hypot(block.x - this.origin.x, block.y - this.origin.y);
      if (distance < block.range) {
        ctx.fillStyle = 'rgba(0, 0, 0, 1)';
        ctx.fillRect(0, 0, width, height);
        continue;
      }
      const center = this.worldToScreen({ x: block.x, y: block.y });
      const radius = block.range * this.transform.scale;
      ctx.fillStyle = 'rgba(0, 0, 0, 1)';
      ctx.beginPath();
      ctx.arc(center.x, center.y, radius, 0, Math.PI * 2);
      ctx.fill();
      if (block.behind) {
        const origin = this.worldToScreen(this.origin);
        const dx = center.x - origin.x;
        const dy = center.y - origin.y;
        const length = Math.hypot(dx, dy) || 1;
        const nx = -dy / length;
        const ny = dx / length;
        const farX = origin.x + (dx / length) * Math.max(width, height) * 2;
        const farY = origin.y + (dy / length) * Math.max(width, height) * 2;
        ctx.beginPath();
        ctx.moveTo(center.x + nx * radius, center.y + ny * radius);
        ctx.lineTo(center.x - nx * radius, center.y - ny * radius);
        ctx.lineTo(farX, farY);
        ctx.closePath();
        ctx.fill();
      }
    }
  }

  drawZones(ctx, dpr) {
    for (const zone of this.state?.zones || []) {
      const outline = zone.outline || [];
      if (outline.length < 3) continue;
      ctx.beginPath();
      outline.forEach(([x, y], index) => {
        const point = this.worldToScreen({ x, y });
        if (index === 0) ctx.moveTo(point.x, point.y);
        else ctx.lineTo(point.x, point.y);
      });
      ctx.closePath();
      ctx.fillStyle = color(zone.fill_color || '#ffffff44', 0.18);
      ctx.fill();
      ctx.strokeStyle = color(zone.color || '#ffffff88', 0.5);
      ctx.lineWidth = 1 * dpr;
      ctx.stroke();
    }
  }

  drawWaypoints(ctx, dpr) {
    const points = this.state?.waypoints?.points || [];
    const routes = this.state?.waypoints?.routes || [];
    for (let i = 0; i < points.length; i += 1) {
      const point = points[i];
      const screen = this.worldToScreen(point);
      if (routes[Math.max(0, point.set_id - 1)]) {
        const next = points[i + 1];
        if (next && next.set_id === point.set_id) {
          const nextScreen = this.worldToScreen(next);
          ctx.strokeStyle = 'rgba(128, 128, 255, 0.5)';
          ctx.lineWidth = 1.5 * dpr;
          ctx.beginPath();
          ctx.moveTo(screen.x, screen.y);
          ctx.lineTo(nextScreen.x, nextScreen.y);
          ctx.stroke();
        }
      }
      ctx.fillStyle = '#8080ffcc';
      ctx.beginPath();
      ctx.arc(screen.x, screen.y, 5 * dpr, 0, Math.PI * 2);
      ctx.fill();
      ctx.fillStyle = '#ffffffdd';
      ctx.font = `bold ${10 * dpr}px ${this.fontFamily()}`;
      ctx.fillText(`${point.set_id}-${point.id}`, screen.x + 7 * dpr, screen.y - 5 * dpr);
    }
  }

  drawMissileTubes(ctx, dpr) {
    if (!this.opts.showMissileTubes) return;
    const { cx, cy, scale } = this.transform;
    const state = this.state || {};
    const tubes = state.tubes || [];
    const rotation = (this.viewRotation * Math.PI) / 180;
    ctx.strokeStyle = color(this.theme.color('radar.missile_tubes'), 0.45);
    ctx.lineWidth = 2 * dpr;
    for (const tube of tubes) {
      const originX = tube.x || 0;
      const originY = tube.y || 0;
      const direction = ((state.rotation || 0) + (tube.direction || 0)) * (Math.PI / 180) - rotation;
      const screen = this.worldToScreen({ x: (state.radar_origin?.x || 0) + originX, y: (state.radar_origin?.y || 0) + originY });
      ctx.beginPath();
      ctx.moveTo(screen.x, screen.y);
      ctx.lineTo(screen.x + Math.cos(direction) * 700 * scale, screen.y + Math.sin(direction) * 700 * scale);
      ctx.stroke();
    }
  }

  nativeColor(contact) {
    if (!contact.color_by_faction) return contact.color || '#FFFFFFFF';
    if (contact.id && contact.id === this.state?.ship_id) return NATIVE_FACTION_COLORS.self;
    if (contact.scan_state === 'not_scanned') return NATIVE_FACTION_COLORS.unscanned;
    if (contact.relation === 'hostile') return NATIVE_FACTION_COLORS.hostile;
    if (contact.relation === 'friendly') return NATIVE_FACTION_COLORS.friendly;
    return NATIVE_FACTION_COLORS.neutral;
  }

  drawContacts(ctx, dpr) {
    const { cx, cy, radius, scale } = this.transform;
    const heading = this.viewRotation;
    for (const contact of this.state?.radar || []) {
      const worldX = contact.world_x ?? ((this.origin.x || 0) + (contact.x || 0));
      const worldY = contact.world_y ?? ((this.origin.y || 0) + (contact.y || 0));
      const screen = this.worldToScreen({ x: worldX, y: worldY });
      if (Math.hypot(screen.x - cx, screen.y - cy) > radius) continue;

      const traceRadius = Number.isFinite(contact.radius) ? contact.radius : 0;
      const minSize = Number.isFinite(contact.min_size) ? contact.min_size : 16;
      const maxSize = Number.isFinite(contact.size) ? contact.size : 256;
      let size = traceRadius * scale * 2;
      if (!Number.isFinite(size) || size <= 0) size = minSize;
      size = Math.max(minSize, Math.min(Math.max(minSize, maxSize), size));

      let iconPath = contact.icon;
      if (contact.arrow_if_not_scanned && (contact.scan_state === 'not_scanned' || contact.scan_state === 'friend_or_foe')) {
        iconPath = 'radar/ship.png';
      }
      const image = this.tintImage(this.imageFor(this.theme.assetUrl(iconPath)), this.nativeColor(contact));
      const traceColor = this.nativeColor(contact);
      const rotation = contact.rotate ? ((contact.rotation || 0) - heading) * (Math.PI / 180) : 0;

      ctx.save();
      ctx.translate(screen.x, screen.y);
      if (rotation) ctx.rotate(rotation);
      if (image && (image instanceof HTMLCanvasElement || (image.complete && image.naturalWidth))) {
        ctx.globalAlpha = 1;
        ctx.drawImage(image, -size / 2, -size / 2, size, size);
      } else {
        ctx.fillStyle = traceColor;
        ctx.beginPath();
        ctx.arc(0, 0, Math.max(2.5 * dpr, size * 0.3), 0, Math.PI * 2);
        ctx.fill();
      }
      if (contact.id && contact.id === this.selectedId) {
        ctx.strokeStyle = '#FFFFFF';
        ctx.lineWidth = 2 * dpr;
        ctx.beginPath();
        ctx.arc(0, 0, size * 0.65 + 4 * dpr, 0, Math.PI * 2);
        ctx.stroke();
      }
      ctx.restore();

      if (contact.callsign && this.opts.showCallsigns !== false) {
        ctx.fillStyle = '#FFFFFF';
        ctx.font = `bold ${13 * dpr}px ${this.fontFamily()}`;
        ctx.textAlign = 'center';
        const textDistance = Math.max(minSize, Math.min(maxSize, size)) * 0.5 + 15 * dpr;
        ctx.fillText(contact.callsign, screen.x, screen.y - textDistance);
        ctx.textAlign = 'start';
      }
    }
  }

  drawOwnShip(ctx, dpr) {
    if (!this.state?.ship_id) return;
    const { cx, cy } = this.transform;
    ctx.save();
    ctx.translate(cx, cy);
    if (!this.autoRotate) ctx.rotate(((this.state.heading || 0) * Math.PI) / 180);
    ctx.fillStyle = NATIVE_FACTION_COLORS.self;
    ctx.shadowColor = NATIVE_FACTION_COLORS.self;
    ctx.shadowBlur = 8 * dpr;
    ctx.beginPath();
    ctx.moveTo(0, -9 * dpr);
    ctx.lineTo(7 * dpr, 8 * dpr);
    ctx.lineTo(0, 4 * dpr);
    ctx.lineTo(-7 * dpr, 8 * dpr);
    ctx.closePath();
    ctx.fill();
    ctx.restore();
  }

  fontFamily() {
    if (typeof document === 'undefined') return 'sans-serif';
    return getComputedStyle(document.documentElement).getPropertyValue('--ee-font').trim() || 'sans-serif';
  }
}
