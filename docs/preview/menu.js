/* The button at the left of the header: the menu with names, or a narrow strip with
 * only its icons. The choice is kept in the browser, the same for every app, and set
 * before the page is drawn. Not on phones, where the menu is a row, and not on a page
 * without a menu. This file is the same in every app. */
(function () {
  'use strict';
  const root = document.documentElement;
  let menu = 'names';
  try { if (localStorage.getItem('menu') === 'icons') menu = 'icons'; } catch (e) { /* storage is blocked */ }
  root.dataset.menu = menu;
  document.addEventListener('DOMContentLoaded', () => {
    const nav = document.querySelector('nav');
    if (!nav) return;
    if (!nav.id) nav.id = 'menu';
    const button = document.createElement('button');
    button.type = 'button';
    button.id = 'menu-toggle';
    button.setAttribute('aria-label', 'Menu names');
    button.setAttribute('aria-controls', nav.id);
    const show = () => {
      const names = root.dataset.menu === 'names';
      button.setAttribute('aria-expanded', String(names));
      button.title = names ? 'Show only the icons of the menu' : 'Show the names in the menu';
      nav.querySelectorAll('a, button').forEach((entry) => {
        if (names) entry.removeAttribute('title'); else entry.title = entry.textContent.trim();
      });
    };
    button.onclick = () => {
      root.dataset.menu = root.dataset.menu === 'names' ? 'icons' : 'names';
      try { localStorage.setItem('menu', root.dataset.menu); } catch (e) { /* for this page only */ }
      show();
      dispatchEvent(new Event('resize')); // charts and editors take the new width
    };
    document.querySelector('header').prepend(button);
    // Entries that a script adds later get their tooltip too.
    new MutationObserver(show).observe(nav, { childList: true });
    show();
  });
})();
