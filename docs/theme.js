// Apply saved appearance on both pages; editing is in the Showcase debug menu.
(function () {
  'use strict';

  const scenes = document.currentScript.hasAttribute('data-scenes');
  const styles = [
    ['studio', 'Studio', 'Original · Custom colors', '#20232a', '#f2a7b9'],
    ['sun', 'Daylight', 'Calm · Natural light', '#e6d4bc', '#faac9f'],
  ];
  const root = document.documentElement;
  const key = 'showcase-look';      // not 'showcase-theme': that one was also saved without a choice, so it would hide new defaults
  const ROOMS = {
    neutral: { label: 'Neutral', dark: ['#0d1013', '#1b2228'], light: ['#e9e7e2', '#fbfaf7'] },
    blue: { label: 'Blue', dark: ['#0a0f1c', '#1a2540'], light: ['#dde5ef', '#f6f9fd'] },
    green: { label: 'Green', dark: ['#0b130f', '#1b2b22'], light: ['#dfe9e1', '#f7fbf7'] },
    plum: { label: 'Plum', dark: ['#120c16', '#2a1c31'], light: ['#ebe1ee', '#fbf6fc'] },
    warm: { label: 'Warm', dark: ['#15100b', '#2c2118'], light: ['#efe5d6', '#fdf8ef'] },
  };
  const ACCENTS = {
    yellow: { label: 'Yellow', color: '#ffe03a' },
    tomato: { label: 'Tomato', color: '#ff6b4a' },
    pink: { label: 'Pink', color: '#ff8fc8' },
    mint: { label: 'Mint', color: '#4fdca8' },
    sky: { label: 'Sky', color: '#5cbcff' },
    lilac: { label: 'Lilac', color: '#b49cff' },
    ink: { label: 'Ink', color: 'var(--ink)' },
  };
  const FONTS = [
    { key: 'system', label: 'System', stack: 'ui-sans-serif, -apple-system, "SF Pro Text", "Segoe UI", system-ui, sans-serif' },
    { key: 'rounded', label: 'Rounded', stack: 'ui-rounded, "SF Pro Rounded", "Hiragino Maru Gothic ProN", "Arial Rounded MT Bold", system-ui, sans-serif' },
    { key: 'serif', label: 'Serif', stack: 'ui-serif, "New York", Charter, "Iowan Old Style", Georgia, serif' },
    { key: 'geometric', label: 'Geometric', stack: '"Avenir Next", Avenir, Futura, "Century Gothic", system-ui, sans-serif' },
    { key: 'mono', label: 'Mono', stack: 'ui-monospace, "SF Mono", Menlo, Consolas, monospace' },
  ];

  // The simulator is a light page; whoever comes from there stays in the light.
  let state = { mode: /\/simulator\.html([?#]|$)/.test(document.referrer) ? 'light' : 'dark', room: 'neutral', accent: 'yellow', font: 'system', branding: 'classic' };
  try { state = { ...state, ...JSON.parse(localStorage.getItem(key) || '{}') }; } catch (error) {}
  if (!ROOMS[state.room]) state.room = 'neutral';
  if (!ACCENTS[state.accent]) state.accent = 'yellow';
  if (!FONTS.some((f) => f.key === state.font)) state.font = 'system';
  if (state.mode !== 'light') state.mode = 'dark';
  if (state.branding !== 'handwritten') state.branding = 'classic';

  let style = 'studio';
  if (scenes) {
    try { style = localStorage.getItem('showcase-style') || style; } catch {}
    if (!styles.some(([id]) => id === style)) style = 'studio';
  }

  function apply() {
    const [bg0, bg1] = ROOMS[state.room][state.mode];
    const light = state.mode === 'light';
    const font = FONTS.find((f) => f.key === state.font);
    if (scenes) {
      root.dataset.style = style;
      root.dataset.branding = state.branding;
    }
    root.dataset.room = style === 'studio' ? state.mode : 'light';
    root.style.setProperty('--bg0', bg0);
    root.style.setProperty('--bg1', bg1);
    root.style.setProperty('--ink', light ? '#1c1d20' : '#f4f1ea');
    root.style.setProperty('--muted', light ? 'rgba(28, 29, 32, .62)' : 'rgba(244, 241, 234, .62)');
    root.style.setProperty('--accent', ACCENTS[state.accent].color);
    root.style.setProperty('--font', font.stack);
    root.style.colorScheme = root.dataset.room;
    sync();
  }
  // Only a choice is saved, so everyone else gets the defaults, also when they change.
  function choose() {
    apply();
    try { localStorage.setItem(key, JSON.stringify(state)); } catch (error) {}
  }

  let ui;

  function swatch(group, id, label, color) {
    return `<button type="button" class="tp-swatch" data-group="${group}" data-id="${id}"
      aria-label="${label}" title="${label}" style="--sw: ${color}"></button>`;
  }

  function buildStyles() {
    const trigger = document.getElementById('styles-button');
    const panel = document.createElement('section');
    panel.id = 'style-panel';
    panel.setAttribute('popover', 'auto');
    panel.setAttribute('aria-label', 'Showcase debug menu');
    panel.innerHTML = `
      <header><strong>Debug</strong><button type="button" popovertarget="style-panel" popovertargetaction="hide">Done</button></header>
      <div class="style-options" role="group" aria-label="Scene styles">${styles.map(([id, name, detail, base, paint]) =>
        `<button type="button" data-scene="${id}" title="${detail}">
          <span style="--base:${base};--paint:${paint}" aria-hidden="true"></span>${name}
        </button>`).join('')}</div>
      <div class="tp" role="group" aria-label="Appearance">
        <div class="tp-toolbar">
          <button type="button" class="tp-font"></button>
          <button type="button" class="tp-mode"></button>
        </div>
        <div class="brand-options" role="group" aria-label="Logo and title">
          <span>Logo &amp; title</span>
          <button type="button" data-branding="handwritten">Handwritten</button>
          <button type="button" data-branding="classic">Classic</button>
        </div>
        <div class="tp-colours">
          <div class="tp-row" role="group" aria-label="Room colour"><span>Room</span>${Object.entries(ROOMS).map(([id, r]) => swatch('room', id, r.label,
            `linear-gradient(135deg, ${r.dark[1]} 50%, ${r.light[1]} 50%)`)).join('')}</div>
          <div class="tp-row" role="group" aria-label="Accent colour"><span>Accent</span>${Object.entries(ACCENTS).map(([id, a]) => swatch('accent', id, a.label, a.color)).join('')}</div>
        </div>
      </div>
      <footer><span aria-live="polite"></span><button type="button" class="frame-details">Frame details</button></footer>`;
    document.body.appendChild(panel);
    ui = panel.querySelector('.tp');
    const details = panel.querySelector('.frame-details');
    const update = () => {
      for (const b of panel.querySelectorAll('[data-scene]')) {
        b.setAttribute('aria-pressed', String(b.dataset.scene === style));
        if (b.dataset.scene === style) panel.querySelector('footer span').textContent = b.title;
      }
    };
    panel.addEventListener('beforetoggle', (event) => {
      if (event.newState === 'open') {
        trigger.classList.remove('open');
        update();
      }
    });
    panel.addEventListener('click', (e) => {
      const choice = e.target.closest('[data-scene]');
      if (!choice) return;
      style = choice.dataset.scene;
      try { localStorage.setItem('showcase-style', style); } catch {}
      apply();
      update();
    });
    details.addEventListener('click', () => {
      panel.hidePopover();
      trigger.classList.add('open');
      trigger.focus();
    });
    for (const type of ['keydown', 'keyup']) panel.addEventListener(type, (e) => e.stopPropagation());
    document.addEventListener('keydown', (e) => {
      if (e.key === 'Escape') trigger.classList.remove('open');
    });
    ui.addEventListener('click', (e) => {
      const brand = e.target.closest('button[data-branding]');
      if (brand) {
        state.branding = brand.dataset.branding;
        choose();
        return;
      }
      const b = e.target.closest('.tp-swatch');
      if (!b) return;
      state[b.dataset.group] = b.dataset.id;
      choose();
    });
    ui.querySelector('.tp-font').addEventListener('click', () => {
      const i = FONTS.findIndex((f) => f.key === state.font);
      state.font = FONTS[(i + 1) % FONTS.length].key;
      choose();
    });
    ui.querySelector('.tp-mode').addEventListener('click', () => {
      state.mode = state.mode === 'dark' ? 'light' : 'dark';
      choose();
    });
    update();
    sync();
  }

  function sync() {
    if (!ui) return;
    ui.querySelectorAll('button[data-branding]').forEach((b) => b.setAttribute('aria-pressed', String(b.dataset.branding === state.branding)));
    ui.querySelectorAll('.tp-swatch').forEach((b) => b.setAttribute('aria-pressed', String(state[b.dataset.group] === b.dataset.id)));
    const font = FONTS.find((f) => f.key === state.font);
    const next = FONTS[(FONTS.indexOf(font) + 1) % FONTS.length];
    const fontBtn = ui.querySelector('.tp-font');
    fontBtn.textContent = `Font: ${font.label}`;
    fontBtn.title = `${font.label} — switch to ${next.label}`;
    fontBtn.setAttribute('aria-label', fontBtn.title);
    fontBtn.style.fontFamily = font.stack;
    const mode = ui.querySelector('.tp-mode');
    mode.textContent = state.mode === 'dark' ? 'Dark room' : 'Light room';
    mode.setAttribute('aria-label', state.mode === 'dark' ? 'Switch to a light room' : 'Switch to a dark room');
    mode.title = mode.getAttribute('aria-label');
  }

  apply();
  if (scenes) {
    if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', buildStyles, { once: true });
    else buildStyles();
  }
})();
