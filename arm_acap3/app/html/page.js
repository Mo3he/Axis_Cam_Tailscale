/* Light or dark: what was chosen with the button, else what the browser asks for.
 * The choice is kept under the same name as Event Engine's, so it goes for both. */
(function () {
  'use strict';
  const root = document.documentElement;
  let chosen = null;
  try { chosen = localStorage.getItem('theme'); } catch (e) { /* storage is blocked */ }
  const dark = matchMedia('(prefers-color-scheme: dark)');
  const set = (theme) => {
    root.dataset.theme = theme;
    const button = document.getElementById('theme');
    if (button) button.textContent = theme === 'dark' ? '\u2600' : '\u263e';
  };
  const show = () => set(chosen === 'dark' || chosen === 'light' ? chosen : dark.matches ? 'dark' : 'light');
  show();
  dark.addEventListener('change', show);
  document.addEventListener('DOMContentLoaded', () => {
    show();
    document.getElementById('theme').onclick = () => {
      chosen = root.dataset.theme === 'dark' ? 'light' : 'dark';
      try { localStorage.setItem('theme', chosen); } catch (e) { /* for this page only */ }
      show();
    };
  });
})();

/* The menu: each entry shows one <section class="view"> of the page. The address
 * keeps it (index.html#log), so reload, back and links work. Without one the first
 * view opens, or the one given to openFirst(), for an app that is not set up yet.
 * openView() goes to a view. */
let firstView = '';
let openFirst = (name) => { firstView = name; };
let openView = (name) => { location.hash = '#' + name; };
document.addEventListener('DOMContentLoaded', () => {
  'use strict';
  const views = [...document.querySelectorAll('.view')];
  if (!views.length) return; // one page, no menu
  const links = [...document.querySelectorAll('nav a[href^="#"]')];
  const named = (name) => views.find((view) => view.dataset.view === name);
  let first = named(firstView) || views[0];
  let shown = null;
  const show = () => {
    const wanted = named(location.hash.slice(1)) || first;
    if (wanted === shown) return;
    shown = wanted;
    views.forEach((view) => { view.hidden = view !== wanted; });
    links.forEach((link) => {
      const on = link.hash === '#' + wanted.dataset.view;
      link.classList.toggle('active', on);
      if (on) link.setAttribute('aria-current', 'page'); else link.removeAttribute('aria-current');
    });
    scrollTo(0, 0);
    wanted.dispatchEvent(new Event('viewshown'));
  };
  openFirst = (name) => { first = named(name) || first; show(); };
  openView = (name) => { location.hash = '#' + name; show(); };
  addEventListener('hashchange', show);
  show();
});
