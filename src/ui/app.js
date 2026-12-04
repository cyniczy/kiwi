// Kiwi UI strip logic.
//
// Native -> UI:  mb.update(state), mb.focusAddress()   (browser_window.cc)
// UI -> native:  send(cmd, args) via window.cefQuery    (BrowserWindow::OnQuery)

(() => {
  'use strict';

  const $ = (id) => document.getElementById(id);
  const tabsEl = $('tabs');
  const omnibox = $('omnibox');
  const address = $('address');
  const display = $('addressDisplay');

  const GLOBE =
    '<svg viewBox="0 0 16 16"><circle cx="8" cy="8" r="5.6"/>' +
    '<path d="M2.6 8h10.8M8 2.4c1.6 1.6 2.3 3.6 2.3 5.6S9.6 12 8 13.6M8 2.4C6.4 4 5.7 6 5.7 8s.7 4 2.3 5.6"/></svg>';
  const CLOSE = '<svg viewBox="0 0 16 16"><path d="M4.5 4.5l7 7M11.5 4.5l-7 7"/></svg>';

  // macOS: the window has native traffic-light buttons (no Kiwi min/max/close)
  // and shortcuts use Cmd.
  const root = document.documentElement;
  const IS_MAC = root.classList.contains('platform-mac');  // set in index.html
  if (IS_MAC) {
    const hints = {
      back: 'Back (⌘[)',
      forward: 'Forward (⌘])',
      reload: 'Reload (⌘R)',
      newTab: 'New tab (⌘T)',
    };
    for (const id in hints) $(id).title = hints[id];
  }
  const CLOSE_HINT = IS_MAC ? 'Close tab (⌘W)' : 'Close tab (Ctrl+W)';

  let state = { tabs: [], active: 0, url: '' };
  let editing = false;            // user is typing in the address bar
  const tabEls = new Map();       // tab id -> element

  function send(cmd, args) {
    if (!window.cefQuery) return;
    window.cefQuery({
      request: JSON.stringify(Object.assign({ cmd }, args)),
      onSuccess() {},
      onFailure() {},
    });
  }

  // ------------------------------------------------------------ Address text

  // Turns what the user typed into a URL, or a Google search.
  function toUrl(input) {
    const text = input.trim();
    if (!text) return null;
    if (/^javascript:/i.test(text)) return googleSearch(text);
    if (/^[a-z][a-z0-9+.-]*:\/\//i.test(text) || /^(about|data|view-source):/i.test(text)) {
      return text;
    }
    if (!/\s/.test(text)) {
      if (/^(localhost|\d{1,3}(\.\d{1,3}){3}|\[[0-9a-f:]+\])(:\d+)?([/?#].*)?$/i.test(text)) {
        return 'http://' + text;
      }
      if (/^[^\s/?#.][^\s/?#]*\.[a-z][a-z0-9-]{1,}(:\d+)?([/?#].*)?$/i.test(text)) {
        return 'https://' + text;
      }
    }
    return googleSearch(text);
  }

  function googleSearch(text) {
    return 'https://www.google.com/search?q=' + encodeURIComponent(text);
  }

  function hostOf(url) {
    try { return new URL(url).hostname.replace(/^www\./, ''); } catch { return ''; }
  }

  // Domain-first display: "google.com/search?q=..." with the host emphasised.
  function renderDisplay(url) {
    display.textContent = '';
    let u;
    try { u = new URL(url); } catch { u = null; }
    if (!u || !/^https?:$/.test(u.protocol)) {
      display.textContent = url;
      return;
    }
    const host = document.createElement('span');
    host.className = 'host';
    host.textContent = u.host.replace(/^www\./, '');
    const rest = (u.pathname === '/' ? '' : u.pathname) + u.search + u.hash;
    display.append(host, document.createTextNode(rest));
  }

  function syncAddress() {
    const url = state.url || '';
    omnibox.classList.toggle('secure', url.startsWith('https://'));
    omnibox.classList.toggle('empty', url === '');
    if (editing || document.activeElement === address) return;
    address.value = url;
    renderDisplay(url);
    omnibox.classList.toggle('show-display', url !== '');
  }

  omnibox.addEventListener('submit', (e) => {
    e.preventDefault();
    const url = toUrl(address.value);
    if (!url) return;
    editing = false;
    address.blur();
    send('navigate', { url });
  });

  address.addEventListener('focus', () => {
    omnibox.classList.remove('show-display');
    address.value = editing ? address.value : (state.url || '');
    requestAnimationFrame(() => address.select());
  });

  address.addEventListener('input', () => { editing = true; });

  address.addEventListener('blur', () => {
    editing = false;
    syncAddress();
  });

  address.addEventListener('keydown', (e) => {
    if (e.key === 'Escape') {
      editing = false;
      address.value = state.url || '';
      address.select();
    }
  });

  // ------------------------------------------------------------------- Tabs

  function makeTab(id) {
    const el = document.createElement('div');
    el.className = 'tab';
    el.setAttribute('role', 'tab');
    el.innerHTML =
      '<span class="tab-icon"></span><span class="tab-title"></span>' +
      '<button class="tab-close" title="' + CLOSE_HINT + '" aria-label="Close tab">' + CLOSE + '</button>';

    el.addEventListener('mousedown', (e) => {
      if (e.button === 0 && !e.target.closest('.tab-close')) send('selectTab', { id });
    });
    el.addEventListener('auxclick', (e) => {
      if (e.button === 1) send('closeTab', { id });   // middle-click closes
    });
    el.querySelector('.tab-close').addEventListener('click', (e) => {
      e.stopPropagation();
      send('closeTab', { id });
    });
    return el;
  }

  function setIcon(el, tab) {
    const icon = el.querySelector('.tab-icon');
    const key = tab.loading ? 'loading' : (tab.favicon || 'globe');
    if (icon.dataset.key === key) return;
    icon.dataset.key = key;
    if (tab.loading) {
      icon.innerHTML = '<span class="spinner"></span>';
    } else if (tab.favicon) {
      const img = new Image();
      img.alt = '';
      img.onerror = () => { icon.innerHTML = GLOBE; };
      img.src = tab.favicon;
      icon.replaceChildren(img);
    } else {
      icon.innerHTML = GLOBE;
    }
  }

  function renderTabs() {
    const seen = new Set();
    state.tabs.forEach((tab, i) => {
      seen.add(tab.id);
      let el = tabEls.get(tab.id);
      if (!el) {
        el = makeTab(tab.id);
        tabEls.set(tab.id, el);
      }
      if (tabsEl.children[i] !== el) tabsEl.insertBefore(el, tabsEl.children[i] || null);

      const title = tab.title || hostOf(tab.url) || 'New Tab';
      el.querySelector('.tab-title').textContent = title;
      el.title = title;
      el.classList.toggle('active', tab.id === state.active);
      el.classList.toggle('sleeping', !!tab.sleeping);  // released by Memory Saver
      el.setAttribute('aria-selected', tab.id === state.active);
      setIcon(el, tab);
    });
    for (const [id, el] of tabEls) {
      if (!seen.has(id)) { el.remove(); tabEls.delete(id); }
    }
    updateTabLayout();
    if (state.active !== shownActive) {
      // Bring the newly selected tab into view if the strip is scrolled.
      shownActive = state.active;
      const el = tabEls.get(state.active);
      if (el) el.scrollIntoView({ block: 'nearest', inline: 'nearest' });
      updateScrollFades();
    }
  }

  let shownActive = 0;

  // Widths come from CSS flexbox (tabs shrink to fit, then the strip
  // scrolls). This only runs when tabs change or the window resizes: it
  // hides titles on tabs too narrow to show one and updates the edge fades.
  const bar = document.querySelector('.bar');
  const tabArea = document.querySelector('.tab-area');

  function updateTabLayout() {
    // Decide "crowded" from the space the address bar and tabs share, so the
    // answer does not depend on the current (crowded or not) layout.
    const shared = omnibox.getBoundingClientRect().width +
                   tabArea.getBoundingClientRect().width;
    const normalOmni = Math.min(560, Math.max(170, shared / 2.35));
    const comfortable = state.tabs.length * 112;   // ~100px tab + gap
    bar.classList.toggle('crowded', comfortable > shared - normalOmni);

    for (const el of tabEls.values()) {
      el.classList.toggle('narrow', el.getBoundingClientRect().width < 96);
    }
    updateScrollFades();
  }

  function updateScrollFades() {
    const max = tabsEl.scrollWidth - tabsEl.clientWidth;
    tabsEl.classList.toggle('more-left', max > 1 && tabsEl.scrollLeft > 1);
    tabsEl.classList.toggle('more-right', max > 1 && tabsEl.scrollLeft < max - 1);
  }

  tabsEl.addEventListener('scroll', updateScrollFades, { passive: true });
  // A mouse wheel scrolls the tab strip sideways.
  tabsEl.addEventListener('wheel', (e) => {
    if (tabsEl.scrollWidth <= tabsEl.clientWidth) return;
    e.preventDefault();
    tabsEl.scrollLeft += Math.abs(e.deltaY) > Math.abs(e.deltaX) ? e.deltaY : e.deltaX;
  }, { passive: false });

  // ---------------------------------------------------------------- Toolbar

  function renderToolbar() {
    $('back').disabled = !state.canGoBack;
    $('forward').disabled = !state.canGoForward;
    const reload = $('reload');
    reload.classList.toggle('loading', !!state.loading);
    reload.title = state.loading ? 'Stop' : (IS_MAC ? 'Reload (⌘R)' : 'Reload (F5)');
    const max = $('winMax');
    max.classList.toggle('maximized', !!state.maximized);
    max.title = state.maximized ? 'Restore' : 'Maximize';
    // Window state for platform styling (macOS: traffic-light gap, focus).
    root.classList.toggle('fullscreen', !!state.fullscreen);
    root.classList.toggle('inactive', state.focused === false);
    syncAddress();
  }

  $('newTab').addEventListener('click', () => send('newTab'));
  $('back').addEventListener('click', () => send('back'));
  $('forward').addEventListener('click', () => send('forward'));
  $('reload').addEventListener('click', () => send('reload'));
  $('menu').addEventListener('click', () => {
    // The native menu opens below the button, right-aligned to it.
    const r = $('menu').getBoundingClientRect();
    send('menu', { x: Math.round(r.right), y: Math.round(r.bottom + 4) });
  });
  $('winMin').addEventListener('click', () => send('minimize'));
  $('winMax').addEventListener('click', () => send('maximize'));
  $('winClose').addEventListener('click', () => send('close'));

  // No page-style context menu on the UI strip (the address bar keeps its own).
  document.addEventListener('contextmenu', (e) => {
    if (e.target !== address) e.preventDefault();
  });
  window.addEventListener('resize', updateTabLayout);

  // ----------------------------------------------------------- Native bridge

  window.mb = {
    update(next) {
      state = next;
      renderTabs();
      renderToolbar();
    },
    focusAddress() {
      editing = false;
      address.focus();
      address.select();
    },
  };

  send('ready');
})();
