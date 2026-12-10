// Small DOM component kit for Plan A. It deliberately has no framework or
// build step, and pulls every visual value it can from the stock EE theme.

export function h(tag, attrs = {}, ...children) {
  const node = document.createElement(tag);
  for (const [key, value] of Object.entries(attrs || {})) {
    if (value === undefined || value === null || value === false) continue;
    if (key === 'class') node.className = value;
    else if (key === 'dataset') Object.assign(node.dataset, value);
    else if (key === 'style' && typeof value === 'object') Object.assign(node.style, value);
    else if (key.startsWith('on') && typeof value === 'function') node.addEventListener(key.slice(2).toLowerCase(), value);
    else if (key === 'text') node.textContent = value;
    else if (key === 'html') node.innerHTML = value;
    else node.setAttribute(key, String(value));
  }
  for (const child of children.flat(Infinity)) {
    if (child === undefined || child === null || child === false) continue;
    node.append(child instanceof Node ? child : document.createTextNode(String(child)));
  }
  return node;
}

export function icon(theme, path, alt = '') {
  const node = h('img', {
    class: 'ee-icon',
    src: theme.assetUrl(path || ''),
    alt,
    draggable: 'false',
  });
  if (!path) node.hidden = true;
  return node;
}

export function panel(theme, opts = {}) {
  return h('section', {
    class: ['ee-panel', opts.class].filter(Boolean).join(' '),
    dataset: opts.testid ? { testid: opts.testid } : {},
  }, opts.title ? h('h2', { class: 'ee-heading', text: opts.title }) : null, ...(opts.children || []));
}

export function heading(text, extraClass = '') {
  return h('h2', { class: ['ee-heading', extraClass].filter(Boolean).join(' '), text });
}

export function label(text, extraClass = '') {
  return h('span', { class: ['ee-label', extraClass].filter(Boolean).join(' '), text });
}

export function button(theme, text, opts = {}) {
  const node = h('button', {
    type: 'button',
    class: ['ee-button', opts.class].filter(Boolean).join(' '),
    dataset: opts.testid ? { testid: opts.testid } : {},
    disabled: opts.disabled,
    onclick: opts.onClick,
    title: opts.title,
  }, opts.icon ? icon(theme, opts.icon) : null, h('span', { class: 'ee-button-text', text }));
  if (opts.pressed) node.dataset.pressed = 'true';
  return node;
}

export function toggleButton(theme, text, pressed, opts = {}) {
  const node = button(theme, text, { ...opts, pressed });
  node.setAttribute('aria-pressed', String(Boolean(pressed)));
  if (pressed) node.dataset.pressed = 'true';
  return node;
}

export function iconButton(theme, path, opts = {}) {
  const node = h('button', {
    type: 'button',
    class: ['ee-button', 'ee-icon-button', opts.class].filter(Boolean).join(' '),
    title: opts.title || '',
    dataset: opts.testid ? { testid: opts.testid } : {},
    onclick: opts.onClick,
  }, icon(theme, path));
  if (opts.pressed) node.dataset.pressed = 'true';
  return node;
}

export function kv(theme, key, value = '', opts = {}) {
  const valueNode = value instanceof Node
    ? value
    : h('span', {
      class: 'ee-kv-value',
      dataset: opts.testid ? { testid: opts.testid } : {},
      text: value,
    });
  if (opts.icon) {
    return h('div', { class: ['ee-kv', opts.class].filter(Boolean).join(' ') },
      h('span', { class: 'ee-kv-key' }, icon(theme, opts.icon), label(key)),
      valueNode);
  }
  return h('div', { class: ['ee-kv', opts.class].filter(Boolean).join(' ') },
    label(key), valueNode);
}

export function meter(theme, key, opts = {}) {
  const fill = h('div', {
    class: ['ee-meter-fill', opts.class].filter(Boolean).join(' '),
    dataset: opts.testid ? { testid: opts.testid } : {},
  });
  const bar = h('div', { class: 'ee-meter', role: 'progressbar', 'aria-label': key }, fill);
  return {
    node: h('div', { class: 'ee-meter-row' }, label(key), bar, h('span', { class: 'ee-readout', dataset: opts.valueTestid ? { testid: opts.valueTestid } : {} })),
    fill,
    value: null,
    set(ratio, text) {
      const safe = Number.isFinite(ratio) ? Math.max(0, Math.min(1, ratio)) : 0;
      fill.style.width = `${Math.round(safe * 100)}%`;
      const readout = bar.parentElement.querySelector('.ee-readout');
      if (readout) readout.textContent = text ?? `${Math.round(safe * 100)}%`;
    },
  };
}

export function bar(theme, opts = {}) {
  const fill = h('div', { class: 'ee-bar-fill' });
  const node = h('div', { class: 'ee-bar', dataset: opts.testid ? { testid: opts.testid } : {} }, fill);
  return {
    node,
    fill,
    set(ratio) {
      const safe = Number.isFinite(ratio) ? Math.max(0, Math.min(1, ratio)) : 0;
      fill.style.width = `${Math.round(safe * 100)}%`;
    },
    setColor(value) {
      fill.style.background = value;
    },
  };
}

export function selector(theme, options, opts = {}) {
  const node = h('div', {
    class: 'ee-selector',
    dataset: opts.testid ? { testid: opts.testid } : {},
    tabindex: '0',
  });
  const prev = h('button', { type: 'button', class: 'ee-selector-arrow', text: '‹', tabindex: '-1' });
  const label = h('button', { type: 'button', class: 'ee-selector-label', text: '' });
  const next = h('button', { type: 'button', class: 'ee-selector-arrow', text: '›', tabindex: '-1' });
  const list = h('div', { class: 'ee-selector-list', hidden: true });
  node.append(prev, label, next, list);

  let items = [];
  let selected = 0;
  let disabled = false;
  let expanded = false;

  const current = () => items[selected] || { value: '', label: '' };
  const notify = () => {
    if (typeof opts.onChange === 'function') opts.onChange(current().value, current().label);
    node.dispatchEvent(new Event('change', { bubbles: true }));
  };
  const render = () => {
    label.textContent = current().label;
    label.disabled = disabled || !items.length;
    prev.disabled = disabled || !items.length;
    next.disabled = disabled || !items.length;
    node.dataset.disabled = String(disabled);
    label.setAttribute('aria-expanded', String(expanded));
    for (const [index, item] of items.entries()) {
      item.node.dataset.selected = String(index === selected);
    }
  };
  const setIndex = (index, fire = true) => {
    if (!items.length) return;
    const nextIndex = ((index % items.length) + items.length) % items.length;
    if (nextIndex === selected) return;
    selected = nextIndex;
    render();
    if (fire) notify();
  };
  const setExpanded = (value) => {
    expanded = Boolean(value) && !disabled && items.length > 0;
    list.hidden = !expanded;
    if (expanded) {
      const rect = node.getBoundingClientRect();
      list.style.left = `${rect.left}px`;
      list.style.top = `${rect.bottom}px`;
      list.style.minWidth = `${rect.width}px`;
    }
    render();
  };
  const setItems = (nextItems, value) => {
    items = (nextItems || []).map((option) => {
      const item = typeof option === 'object' ? option : { value: option, label: option };
      return { value: String(item.value), label: String(item.label ?? item.value), node: null };
    });
    list.replaceChildren();
    for (const [index, item] of items.entries()) {
      item.node = h('button', {
        type: 'button',
        class: 'ee-selector-option',
        text: item.label,
        onclick: (event) => {
          event.stopPropagation();
          setIndex(index);
          setExpanded(false);
        },
      });
      list.append(item.node);
    }
    const wanted = value === undefined ? current().value : String(value);
    const found = items.findIndex((item) => item.value === wanted);
    selected = found >= 0 ? found : 0;
    render();
  };

  prev.addEventListener('click', (event) => { event.stopPropagation(); setIndex(selected - 1); });
  next.addEventListener('click', (event) => { event.stopPropagation(); setIndex(selected + 1); });
  label.addEventListener('click', (event) => { event.stopPropagation(); setExpanded(!expanded); });
  node.addEventListener('click', (event) => {
    if (!list.contains(event.target) && event.target !== label) setExpanded(false);
  });
  node.addEventListener('keydown', (event) => {
    if (event.key === 'ArrowLeft') { event.preventDefault(); setIndex(selected - 1); }
    else if (event.key === 'ArrowRight') { event.preventDefault(); setIndex(selected + 1); }
    else if (event.key === 'Enter' || event.key === ' ') { event.preventDefault(); setExpanded(!expanded); }
    else if (event.key === 'Escape') setExpanded(false);
  });
  document.addEventListener('click', (event) => {
    if (!node.contains(event.target)) setExpanded(false);
  });

  Object.defineProperty(node, 'value', {
    get() { return current().value; },
    set(value) {
      const index = items.findIndex((item) => item.value === String(value));
      if (index >= 0) { selected = index; render(); }
    },
  });
  Object.defineProperty(node, 'disabled', {
    get() { return disabled; },
    set(value) { disabled = Boolean(value); setExpanded(false); render(); },
  });
  node.__eeSelector = {
    setOptions(nextItems, value) { setItems(nextItems, value); },
    get value() { return current().value; },
    set value(value) { node.value = value; },
    get disabled() { return disabled; },
    set disabled(value) { node.disabled = value; },
  };
  setItems(options, opts.value);
  return node;
}

export function setOptions(select, options, value) {
  if (!select) return;
  if (select.__eeSelector) {
    select.__eeSelector.setOptions(options, value);
    return;
  }
  const previous = value === undefined ? select.value : value;
  select.replaceChildren();
  for (const option of options || []) {
    const item = typeof option === 'object' ? option : { value: option, label: option };
    select.append(h('option', { value: item.value, text: item.label }));
  }
  if (previous !== undefined && Array.from(select.options).some((option) => option.value === String(previous))) {
    select.value = String(previous);
  }
}

export function slider(theme, opts = {}) {
  const input = h('input', {
    type: 'range',
    class: 'ee-slider',
    min: opts.min ?? 0,
    max: opts.max ?? 1,
    step: opts.step ?? 0.05,
    value: opts.value ?? 0,
    dataset: opts.testid ? { testid: opts.testid } : {},
    oninput: opts.onInput,
    onchange: opts.onChange,
  });
  if (opts.vertical) input.classList.add('ee-slider-vertical');
  return input;
}

export function textEntry(theme, opts = {}) {
  return h('input', {
    type: opts.password ? 'password' : 'text',
    class: 'ee-textentry',
    value: opts.value ?? '',
    placeholder: opts.placeholder ?? '',
    dataset: opts.testid ? { testid: opts.testid } : {},
    oninput: opts.onInput,
    onkeydown: opts.onKeyDown,
  });
}

export function spinner(theme, opts = {}) {
  return h('input', {
    type: 'number',
    class: 'ee-number',
    min: opts.min,
    max: opts.max,
    step: opts.step ?? 1,
    value: opts.value ?? 0,
    dataset: opts.testid ? { testid: opts.testid } : {},
    oninput: opts.onInput,
  });
}

export function list(items, render, opts = {}) {
  const node = h('div', { class: ['ee-list', opts.class].filter(Boolean).join(' ') });
  for (const item of items || []) node.append(render(item));
  return node;
}

export function scroll(content, opts = {}) {
  return h('div', { class: ['ee-scroll', opts.class].filter(Boolean).join(' '), dataset: opts.testid ? { testid: opts.testid } : {} }, content);
}

export function signalBars(theme, value, max = 1) {
  const node = h('div', { class: 'ee-signal-bars' });
  const count = 10;
  const lit = Math.round(Math.max(0, Math.min(1, value / (max || 1))) * count);
  for (let i = 0; i < count; i += 1) {
    node.append(h('span', { class: i < lit ? 'lit' : '' }));
  }
  return node;
}

// Native GuiSlider equivalent: a vertical or horizontal track with optional
// snap/detent values. This replaces the browser range input, whose native
// styling and snapping cannot match the EE theme.
export class NativeSlider {
  constructor(theme, opts = {}) {
    this.theme = theme;
    this.min = opts.min ?? 0;
    this.max = opts.max ?? 1;
    this.value = opts.value ?? this.min;
    this.actual = null;
    this.vertical = opts.vertical !== false;
    this.step = opts.step ?? 0.01;
    this.snaps = Array.isArray(opts.snaps) ? [...opts.snaps] : [];
    this.snapDistance = opts.snapDistance ?? 0.005;
    this.onInput = opts.onInput || (() => {});
    this.onChange = opts.onChange || (() => {});
    this.enabled = opts.enabled !== false;
    this.dragging = false;

    this.fill = opts.fillColor ? h('div', { class: 'ee-native-slider-fill' }) : null;
    if (this.fill) this.fill.style.backgroundColor = opts.fillColor;
    this.knob = h('div', { class: 'ee-native-slider-knob' });
    this.ticks = h('div', { class: 'ee-native-slider-ticks' });
    this.track = h('div', { class: 'ee-native-slider-track' }, ...(this.fill ? [this.fill] : []), this.ticks, this.knob);
    this.node = h('div', { class: ['ee-native-slider', this.vertical ? 'vertical' : 'horizontal', opts.class].filter(Boolean).join(' '), dataset: opts.testid ? { testid: opts.testid } : {} }, this.track);

    this.node.addEventListener('pointerdown', (event) => this.onPointerDown(event));
    this.node.addEventListener('pointermove', (event) => this.onPointerMove(event));
    this.node.addEventListener('pointerup', (event) => this.onPointerUp(event));
    this.node.addEventListener('pointercancel', (event) => this.onPointerUp(event));
    this.node.addEventListener('keydown', (event) => this.onKeyDown(event));
    this.node.tabIndex = 0;
    this.render();
  }

  setRange(min, max) {
    this.min = min;
    this.max = max;
    this.value = Math.max(min, Math.min(max, this.value));
    this.render();
  }

  setSnaps(snaps) {
    this.snaps = [...snaps];
    this.render();
  }

  setValue(value, fire = false) {
    const next = this.clamp(value);
    if (next === this.value && !fire) return;
    this.value = next;
    this.render();
    if (fire) {
      this.onInput(this.value);
      this.onChange(this.value);
    }
  }

  setActual(value) {
    this.actual = value === null || value === undefined
      ? null
      : Math.max(this.min, Math.min(this.max, Number(value) || 0));
    this.render();
  }

  getValue() {
    return this.value;
  }

  isDragging() {
    return this.dragging;
  }

  setEnabled(enabled) {
    this.enabled = Boolean(enabled);
    this.node.dataset.disabled = String(!this.enabled);
    this.node.setAttribute('aria-disabled', String(!this.enabled));
  }

  clamp(value) {
    let next = Math.max(this.min, Math.min(this.max, Number(value) || 0));
    if (this.snaps.length) {
      let best = next;
      let bestDistance = Infinity;
      for (const snap of this.snaps) {
        const distance = Math.abs(next - snap);
        if (distance < bestDistance) {
          best = snap;
          bestDistance = distance;
        }
      }
      if (bestDistance <= Math.abs(this.max - this.min) * this.snapDistance) next = best;
    }
    if (this.step) next = Math.round(next / this.step) * this.step;
    return Math.max(this.min, Math.min(this.max, next));
  }

  ratio() {
    return this.max === this.min ? 0 : (this.value - this.min) / (this.max - this.min);
  }

  actualRatio() {
    const value = this.actual === null ? this.value : this.actual;
    return this.max === this.min ? 0 : (value - this.min) / (this.max - this.min);
  }

  pointerValue(event) {
    const rect = this.track.getBoundingClientRect();
    const ratio = this.vertical
      ? 1 - Math.max(0, Math.min(1, (event.clientY - rect.top) / Math.max(rect.height, 1)))
      : Math.max(0, Math.min(1, (event.clientX - rect.left) / Math.max(rect.width, 1)));
    return this.min + ratio * (this.max - this.min);
  }

  onPointerDown(event) {
    if (!this.enabled) return;
    this.dragging = true;
    this.node.setPointerCapture?.(event.pointerId);
    this.setValue(this.pointerValue(event), true);
  }

  onPointerMove(event) {
    if (!this.enabled || !this.dragging) return;
    this.setValue(this.pointerValue(event), true);
  }

  onPointerUp(event) {
    if (!this.dragging) return;
    this.dragging = false;
    this.node.releasePointerCapture?.(event.pointerId);
    this.onChange(this.value);
  }

  onKeyDown(event) {
    if (!this.enabled) return;
    const direction = this.vertical ? -1 : 1;
    if (event.key === 'ArrowUp' || event.key === 'ArrowRight') {
      event.preventDefault();
      this.setValue(this.value + direction * (this.step || 1) * 5, true);
    } else if (event.key === 'ArrowDown' || event.key === 'ArrowLeft') {
      event.preventDefault();
      this.setValue(this.value - direction * (this.step || 1) * 5, true);
    } else if (event.key === 'Home') {
      event.preventDefault();
      this.setValue(this.min, true);
    } else if (event.key === 'End') {
      event.preventDefault();
      this.setValue(this.max, true);
    }
  }

  render() {
    const ratio = Math.max(0, Math.min(1, this.ratio()));
    const width = this.node.clientWidth || 0;
    const height = this.node.clientHeight || 0;
    if (this.fill) {
      const actual = Math.max(0, Math.min(1, this.actualRatio()));
      this.fill.style.width = this.vertical ? '100%' : `${actual * 100}%`;
      this.fill.style.height = this.vertical ? `${actual * 100}%` : '100%';
    }
    const shortSide = this.vertical ? width : height;
    // Native GuiSlider sizes the knob to the short side of the control.
    const knobSize = Math.max(1, shortSide);
    this.knob.style.width = `${knobSize}px`;
    this.knob.style.height = `${knobSize}px`;
    if (this.vertical) {
      const travel = Math.max(0, height - knobSize);
      this.knob.style.left = `${(width - knobSize) / 2}px`;
      this.knob.style.bottom = `${travel * ratio}px`;
    } else {
      const travel = Math.max(0, width - knobSize);
      this.knob.style.top = `${(height - knobSize) / 2}px`;
      this.knob.style.left = `${travel * ratio}px`;
    }
    this.ticks.replaceChildren();
    for (const snap of this.snaps) {
      const tickRatio = this.max === this.min ? 0 : Math.max(0, Math.min(1, (snap - this.min) / (this.max - this.min)));
      const tick = h('span', { class: 'ee-native-slider-tick' });
      tick.style.width = `${knobSize}px`;
      tick.style.height = `${knobSize}px`;
      if (this.vertical) {
        tick.style.left = `${(width - knobSize) / 2}px`;
        tick.style.bottom = `${Math.max(0, height - knobSize) * tickRatio}px`;
      } else {
        tick.style.top = `${(height - knobSize) / 2}px`;
        tick.style.left = `${Math.max(0, width - knobSize) * tickRatio}px`;
        tick.style.transform = 'rotate(90deg)';
      }
      this.ticks.append(tick);
    }
  }
}

// Native GuiProgressSlider equivalent: a GuiProgressbar that can be dragged to
// set its value. The fill shows the actual level, while dragging sends the
// requested level to the server.
export class ProgressSlider {
  constructor(theme, opts = {}) {
    this.theme = theme;
    this.min = opts.min ?? 0;
    this.max = opts.max ?? 1;
    this.value = opts.value ?? this.min;
    this.vertical = opts.vertical === true;
    this.onChange = opts.onChange || (() => {});
    this.enabled = opts.enabled !== false;
    this.dragging = false;
    this.color = opts.color || 'rgba(255,255,255,0.35)';
    this.marker = null;

    this.fill = h('div', { class: 'ee-progress-slider-fill' });
    this.markerNode = h('div', { class: 'ee-progress-slider-marker', hidden: true });
    this.track = h('div', { class: 'ee-progress-slider-track' }, this.fill, this.markerNode);
    this.node = h('div', {
      class: ['ee-progress-slider', this.vertical ? 'vertical' : 'horizontal', opts.class].filter(Boolean).join(' '),
      dataset: opts.testid ? { testid: opts.testid } : {},
    }, this.track);
    this.fill.style.backgroundColor = this.color;

    this.node.addEventListener('pointerdown', (event) => this.onPointerDown(event));
    this.node.addEventListener('pointermove', (event) => this.onPointerMove(event));
    this.node.addEventListener('pointerup', (event) => this.onPointerUp(event));
    this.node.addEventListener('pointercancel', (event) => this.onPointerUp(event));
    this.render();
  }

  setRange(min, max) {
    this.min = min;
    this.max = max;
    this.value = Math.max(min, Math.min(max, this.value));
    this.render();
  }

  setValue(value) {
    this.value = Math.max(this.min, Math.min(this.max, Number(value) || 0));
    this.render();
  }

  setColor(color) {
    this.color = color;
    this.fill.style.backgroundColor = color;
    this.render();
  }

  setMarker(value) {
    this.marker = value === null || value === undefined ? null : Math.max(this.min, Math.min(this.max, Number(value)));
    this.render();
  }

  isDragging() {
    return this.dragging;
  }

  setEnabled(enabled) {
    this.enabled = Boolean(enabled);
    this.node.dataset.disabled = String(!this.enabled);
    this.node.setAttribute('aria-disabled', String(!this.enabled));
  }

  ratio(value = this.value) {
    return this.max === this.min ? 0 : (value - this.min) / (this.max - this.min);
  }

  pointerValue(event) {
    const rect = this.track.getBoundingClientRect();
    const ratio = this.vertical
      ? 1 - Math.max(0, Math.min(1, (event.clientY - rect.top) / Math.max(rect.height, 1)))
      : Math.max(0, Math.min(1, (event.clientX - rect.left) / Math.max(rect.width, 1)));
    return this.min + ratio * (this.max - this.min);
  }

  onPointerDown(event) {
    if (!this.enabled) return;
    this.dragging = true;
    this.node.setPointerCapture?.(event.pointerId);
    this.onChange(this.pointerValue(event));
  }

  onPointerMove(event) {
    if (!this.enabled || !this.dragging) return;
    this.onChange(this.pointerValue(event));
  }

  onPointerUp(event) {
    if (!this.dragging) return;
    this.dragging = false;
    this.node.releasePointerCapture?.(event.pointerId);
    this.onChange(this.pointerValue(event));
  }

  render() {
    const ratio = Math.max(0, Math.min(1, this.ratio()));
    const percent = `${ratio * 100}%`;
    if (this.vertical) {
      this.fill.style.height = percent;
      this.fill.style.width = '';
    } else {
      this.fill.style.width = percent;
      this.fill.style.height = '';
    }
    const showMarker = this.marker !== null && this.ratio(this.marker) > 0;
    this.markerNode.hidden = !showMarker;
    if (showMarker) {
      const markerRatio = Math.max(0, Math.min(1, this.ratio(this.marker)));
      if (this.vertical) this.markerNode.style.bottom = `${markerRatio * 100}%`;
      else this.markerNode.style.left = `${markerRatio * 100}%`;
    }
  }
}

// Two-axis snap joystick used by combat maneuvering. Horizontal is -1..1,
// vertical is 0..1, and release snaps both axes back to zero like native.
export class SnapJoystick2D {
  constructor(theme, opts = {}) {
    this.onChange = opts.onChange || (() => {});
    this.enabled = opts.enabled !== false;
    this.value = { x: 0, y: 0 };
    this.knob = h('div', { class: 'ee-joystick-knob' });
    this.axes = h('div', { class: 'ee-joystick-axes' });
    this.node = h('div', { class: ['ee-joystick', opts.class].filter(Boolean).join(' '), dataset: opts.testid ? { testid: opts.testid } : {} }, this.axes, this.knob);
    this.node.addEventListener('pointerdown', (event) => this.down(event));
    this.node.addEventListener('pointermove', (event) => this.move(event));
    this.node.addEventListener('pointerup', () => this.up());
    this.node.addEventListener('pointercancel', () => this.up());
    this.dragging = false;
    this.render();
  }

  setEnabled(enabled) {
    this.enabled = Boolean(enabled);
    this.node.dataset.disabled = String(!this.enabled);
  }

  setValue(x, y, fire = false) {
    this.value = { x: Math.max(-1, Math.min(1, x)), y: Math.max(0, Math.min(1, y)) };
    this.render();
    if (fire) this.onChange({ ...this.value });
  }

  down(event) {
    if (!this.enabled) return;
    this.dragging = true;
    this.node.setPointerCapture?.(event.pointerId);
    this.updateFrom(event);
  }

  move(event) {
    if (!this.dragging) return;
    this.updateFrom(event);
  }

  up() {
    if (!this.dragging) return;
    this.dragging = false;
    this.setValue(0, 0, true);
  }

  updateFrom(event) {
    const rect = this.node.getBoundingClientRect();
    const x = ((event.clientX - rect.left) / Math.max(rect.width, 1)) * 2 - 1;
    const y = 1 - ((event.clientY - rect.top) / Math.max(rect.height, 1));
    this.setValue(x, y, true);
  }

  render() {
    this.knob.style.left = `calc(${((this.value.x + 1) / 2) * 100}% - 13px)`;
    this.knob.style.top = `calc(${(1 - this.value.y) * 100}% - 13px)`;
  }
}

export function format(value, digits = 0, fallback = '--') {
  if (typeof value !== 'number' || !Number.isFinite(value)) return fallback;
  return value.toFixed(digits);
}

export function percent(value, fallback = '--') {
  if (typeof value !== 'number' || !Number.isFinite(value)) return fallback;
  return `${Math.round(Math.max(0, Math.min(1, value)) * 100)}%`;
}

export function distance(value) {
  if (typeof value !== 'number' || !Number.isFinite(value)) return '--';
  if (Math.abs(value) >= 1000) return `${(value / 1000).toFixed(1)}k`;
  return `${Math.round(value)}`;
}

export function color(hex, alpha = 1) {
  if (!hex) return `rgba(255,255,255,${alpha})`;
  const text = String(hex);
  if (text.startsWith('#') && text.length === 9) {
    const a = Number.parseInt(text.slice(7, 9), 16) / 255;
    return `rgba(${Number.parseInt(text.slice(1, 3), 16)},${Number.parseInt(text.slice(3, 5), 16)},${Number.parseInt(text.slice(5, 7), 16)},${a * alpha})`;
  }
  return text;
}

export function clear(node) {
  if (node) node.replaceChildren();
  return node;
}

export function setText(node, value) {
  if (node) node.textContent = value;
}

export function stageLayer(className = '') {
  return h('div', { class: ['ee-layer', className].filter(Boolean).join(' ') });
}
