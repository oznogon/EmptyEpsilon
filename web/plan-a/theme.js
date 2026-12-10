// Runtime reader for EmptyEpsilon's KeyValueTree theme files.
//
// The native GuiTheme loader flattens the tree into element -> property maps,
// merges inherited themes, and resolves state overrides such as `color.hover`
// or `image.disabled`. This module mirrors that behaviour in the browser so
// Plan A can use the stock theme files and textures without editing them.

const STATE_SUFFIXES = ['disabled', 'hover', 'focus', 'active'];

export class ThemeError extends Error {
  constructor(message, cause) {
    super(message);
    this.name = 'ThemeError';
    if (cause) this.cause = cause;
  }
}

export function parseTheme(text) {
  const elements = new Map();
  const stack = [];
  let current = null;

  const commit = (name) => {
    if (!elements.has(name)) elements.set(name, new Map());
    return elements.get(name);
  };

  for (const rawLine of String(text || '').split(/\r?\n/)) {
    const line = rawLine.trim();
    if (!line || line.startsWith('#')) continue;

    if (line.endsWith('{')) {
      const header = line.slice(0, -1).trim();
      const match = header.match(/^\[([^\]]+)\]$/);
      if (match) {
        const name = match[1].trim();
        current = commit(name);
        stack.push(current);
      }
      continue;
    }

    if (line === '}') {
      stack.pop();
      current = stack.length ? stack[stack.length - 1] : null;
      continue;
    }

    if (!current) continue;
    const colon = line.indexOf(':');
    if (colon < 0) continue;
    const key = line.slice(0, colon).trim();
    const value = line.slice(colon + 1).trim();
    if (key) current.set(key, value);
  }

  return elements;
}

function mergeInto(target, source) {
  if (!source) return;
  for (const [element, properties] of source) {
    if (!target.has(element)) target.set(element, new Map());
    const out = target.get(element);
    for (const [key, value] of properties) out.set(key, value);
  }
}

function cloneElements(source) {
  const out = new Map();
  mergeInto(out, source);
  return out;
}

function splitInheritance(properties) {
  const inherit = properties && properties.get('inherit');
  if (!inherit) return [];
  return inherit.split(',').map((entry) => entry.trim()).filter(Boolean);
}

export class Theme {
  constructor(name = 'default', assetBase = 'resources/') {
    this.name = name;
    this.assetBase = assetBase;
    this.elements = new Map();
    this.fonts = new Map();
    this.loaded = false;
  }

  get urlBase() {
    return new URL(this.assetBase, document.baseURI);
  }

  assetUrl(path) {
    if (!path) return '';
    if (/^(?:data:|https?:|blob:)/i.test(path)) return path;
    return new URL(path.replace(/^\/+/, ''), this.urlBase).href;
  }

  async load() {
    const cache = new Map();
    const loadTree = async (name) => {
      if (cache.has(name)) return cache.get(name);
      const response = await fetch(this.assetUrl(`gui/${name}.theme.txt`), { cache: 'no-cache' });
      if (!response.ok) throw new ThemeError(`cannot load theme ${name}: HTTP ${response.status}`);
      const tree = parseTheme(await response.text());
      cache.set(name, tree);
      return tree;
    };

    const merged = new Map();
    const loadWithParents = async (name, chain = []) => {
      if (chain.includes(name)) throw new ThemeError(`circular theme inheritance: ${[...chain, name].join(' -> ')}`);
      const tree = await loadTree(name);
      const parents = [];
      const base = tree.get('base');
      if (base) parents.push(...splitInheritance(base));
      if (name !== 'default' && !parents.includes('default')) parents.unshift('default');
      for (const parent of parents) {
        try {
          await loadWithParents(parent, [...chain, name]);
          mergeInto(merged, cache.get(parent));
        } catch (error) {
          console.warn(`[theme] parent ${parent} unavailable for ${name}`, error);
        }
      }
      mergeInto(merged, tree);
    };

    await loadWithParents(this.name);

    // Match GuiTheme: elements not defined in the active theme inherit the
    // active theme's `base` properties.
    const base = merged.get('base');
    if (base) {
      const own = cache.get(this.name) || new Map();
      for (const [element, properties] of merged) {
        if (element === 'base') continue;
        if (own.has(element)) continue;
        for (const [key, value] of base) properties.set(key, value);
      }
    }

    this.elements = merged;
    this.loaded = true;
    this._registerFonts();
    return this;
  }

  _registerFonts() {
    if (typeof document === 'undefined' || !document.head) return;
    const families = [
      ['EETheme', 'base'],
      ['EEThemeBold', 'bold'],
    ];
    for (const [family, element] of families) {
      const path = this.property(element, 'font');
      if (!path || this.fonts.has(family)) continue;
      this.fonts.set(family, path);
      const style = document.createElement('style');
      style.dataset.eeThemeFont = family;
      style.textContent = `@font-face{font-family:'${family}';src:url('${this.assetUrl(path)}');font-display:swap;}`;
      document.head.appendChild(style);
    }
  }

  elementProperties(element) {
    if (!element) return null;
    if (this.elements.has(element)) return this.elements.get(element);
    const dot = element.lastIndexOf('.');
    if (dot < 0) return null;
    return this.elementProperties(element.slice(0, dot));
  }

  property(element, key, state = 'normal') {
    const properties = this.elementProperties(element);
    if (!properties) return '';
    const stateKey = state && state !== 'normal' ? `${key}.${state}` : '';
    if (stateKey && properties.has(stateKey)) return properties.get(stateKey);
    if (properties.has(key)) return properties.get(key);
    return '';
  }

  style(element, state = 'normal') {
    return {
      image: this.property(element, 'image', state),
      color: this.color(element, state),
      size: this.number(element, 'size', state, 30),
      font: this.property(element, 'font', state),
      fontOffset: this.number(element, 'font_offset', state, 0),
      lineHeight: this.number(element, 'line_height', state, 1),
      sound: this.property(element, 'sound', state),
    };
  }

  image(element, state = 'normal') {
    const path = this.property(element, 'image', state);
    return path ? this.assetUrl(path) : '';
  }

  color(element, state = 'normal') {
    return cssColor(this.property(element, 'color', state)) || 'rgba(255,255,255,1)';
  }

  number(element, key, state = 'normal', fallback = 0) {
    const raw = this.property(element, key, state);
    const value = Number.parseFloat(raw);
    return Number.isFinite(value) ? value : fallback;
  }

  fontSize(element, state = 'normal', fallback = 14) {
    return this.number(element, 'size', state, fallback);
  }

  applyToDocument() {
    const root = document.documentElement;
    if (!root) return;
    const background = this.color('background');
    root.style.setProperty('--ee-bg', background);
    root.style.setProperty('--ee-font', 'EETheme, "Big Shoulders Display", sans-serif');
    root.style.setProperty('--ee-font-bold', 'EEThemeBold, "Big Shoulders Display", sans-serif');
    root.style.setProperty('--ee-ink', this.color('label') || '#ffffff');
    root.style.setProperty('--ee-accent', this.color('radar.range_indicators') || '#ffffff');
    root.style.setProperty('--ee-panel-bg', this.image('panel') ? `url("${this.image('panel')}")` : 'none');
    root.style.setProperty('--ee-button-bg', this.image('button.back') ? `url("${this.image('button.back')}")` : 'none');
    root.style.setProperty('--ee-button-active-bg', this.image('button.toggle.on.back') ? `url("${this.image('button.toggle.on.back')}")` : 'none');
    root.style.setProperty('--ee-button-disabled-bg', this.image('button.back', 'disabled') ? `url("${this.image('button.back', 'disabled')}")` : 'none');
    root.style.setProperty('--ee-label-bg', this.image('label.back') ? `url("${this.image('label.back')}")` : 'none');
    root.style.setProperty('--ee-meter-bg', this.image('progressbar.back') ? `url("${this.image('progressbar.back')}")` : 'none');
    root.style.setProperty('--ee-meter-fill', this.image('progressbar.front') ? `url("${this.image('progressbar.front')}")` : 'none');
    root.style.setProperty('--ee-slider-bg', this.image('slider.back') ? `url("${this.image('slider.back')}")` : 'none');
    root.style.setProperty('--ee-slider-knob', this.image('slider.front') ? `url("${this.image('slider.front')}")` : 'none');
    root.style.setProperty('--ee-slider-tick', this.image('slider.tick') ? `url("${this.image('slider.tick')}")` : 'none');
    root.style.setProperty('--ee-kv-bg', this.image('keyvalue.back') ? `url("${this.image('keyvalue.back')}")` : 'none');
    root.style.setProperty('--ee-textentry-bg', this.image('textentry.back') ? `url("${this.image('textentry.back')}")` : 'none');
    root.style.setProperty('--ee-background-crosses', this.image('background.crosses') ? `url("${this.image('background.crosses')}")` : 'none');
    root.style.setProperty('--ee-background-gradient', this.image('background.gradient') ? `url("${this.image('background.gradient')}")` : 'none');
    root.style.setProperty('--ee-button-color', this.color('button'));
    root.style.setProperty('--ee-button-active-color', this.color('button.toggle.on.front'));
    root.style.setProperty('--ee-panel-edge', this.color('panel') === 'rgba(255,255,255,1)' ? 'rgba(255,255,255,0.18)' : this.color('panel'));
    document.body.dataset.theme = this.name;
  }
}

export function cssColor(value) {
  if (!value || typeof value !== 'string') return '';
  const text = value.trim();
  if (!text.startsWith('#')) return text;
  if (text.length === 7) return text;
  if (text.length === 9) {
    // EE stores RRGGBBAA. CSS uses RRGGBBAA too, so the order matches.
    return text;
  }
  return '';
}

export function parseColor(value) {
  const text = cssColor(value);
  if (!text.startsWith('#')) return { r: 255, g: 255, b: 255, a: 1 };
  const hex = text.slice(1);
  return {
    r: Number.parseInt(hex.slice(0, 2), 16) || 0,
    g: Number.parseInt(hex.slice(2, 4), 16) || 0,
    b: Number.parseInt(hex.slice(4, 6), 16) || 0,
    a: hex.length >= 8 ? (Number.parseInt(hex.slice(6, 8), 16) || 0) / 255 : 1,
  };
}

export const THEME_STATES = STATE_SUFFIXES;
