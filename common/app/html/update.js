/* Tells when there is a newer version of the app: a notice with a link to it, and a
 * "Check for updates" button (above the a.source link, or the page's own #check-update). The browser asks GitHub when the page opens, at most once
 * a day; the camera itself asks nothing. Installing stays with the user.
 *   <script src="update.js" data-repo="Mo3he/Name"></script>
 * data-version is only for a package whose camera leaves out the -N of 1.16.18-3
 * (ACAP 3); ci/apply-version.sh keeps it. This file is the same in every app. */
(function () {
  'use strict';

  /* 1.23.0 < 1.23.0-1 < 1.23.0-2 < 1.24.0: the number after the dash is our own
   * packaging of the same version. null for what is not a version. */
  function parse(version) {
    const m = /^v?(\d+(?:\.\d+)*)(?:-(\d+))?$/i.exec(String(version).trim());
    return m && { numbers: m[1].split('.').map(Number), packaging: Number(m[2] || 0) };
  }

  function compareVersions(a, b) {
    const x = parse(a), y = parse(b);
    if (!x || !y) return 0; // never offer what can't be compared
    for (let i = 0; i < Math.max(x.numbers.length, y.numbers.length); i++) {
      const d = (x.numbers[i] || 0) - (y.numbers[i] || 0);
      if (d) return Math.sign(d);
    }
    return Math.sign(x.packaging - y.packaging);
  }

  /* What the camera says is installed. For an ACAP 3 package it writes 1.16-18 for
   * 1.16.18, without the -3 of 1.16.18-3: that comes from the page. */
  function installedVersion(camera, page) {
    const version = String(camera || '').trim().replace(/^(\d+\.\d+)-(\d+)$/, '$1.$2');
    if (!parse(version)) return '';
    return page && page.startsWith(version + '-') && parse(page) ? page : version;
  }

  if (typeof module !== 'undefined') { module.exports = { compareVersions, installedVersion }; return; }

  const DAY = 24 * 3600 * 1000;
  const { repo, version: pageVersion } = document.currentScript.dataset;
  const app = (/^\/local\/([^/]+)\//.exec(location.pathname) || [])[1];
  if (!app) return; // not on a camera: the copy on the website

  const KEY = 'update:' + repo;
  let kept = {};
  try { kept = JSON.parse(localStorage.getItem(KEY)) || {}; } catch (e) { /* nothing kept */ }
  const keep = (change) => {
    kept = Object.assign({}, kept, change);
    try { localStorage.setItem(KEY, JSON.stringify(kept)); } catch (e) { /* for this page only */ }
  };

  /* Empty when the camera does not say, or for an account that is not an
   * administrator: asking for the list would bring up the login window. */
  async function readInstalled() {
    const who = await fetch('/axis-cgi/usergroup.cgi', { cache: 'no-store' });
    if (who.ok && !/\badmin\b/.test((await who.text()).split('\n').slice(1).join(' '))) return '';
    const res = await fetch('/axis-cgi/applications/list.cgi', { cache: 'no-store' });
    if (!res.ok) return '';
    const list = new DOMParser().parseFromString(await res.text(), 'text/xml').getElementsByTagName('application');
    const own = [...list].find((entry) => entry.getAttribute('Name') === app);
    return own ? installedVersion(own.getAttribute('Version'), pageVersion) : '';
  }

  async function askGitHub() {
    keep({ asked: Date.now() });
    const res = await fetch('https://api.github.com/repos/' + repo + '/releases/latest',
      { headers: { Accept: 'application/vnd.github+json' }, referrerPolicy: 'no-referrer' });
    if (!res.ok) throw new Error('HTTP ' + res.status);
    const tag = String((await res.json()).tag_name || '');
    if (!parse(tag)) throw new Error('no version');
    keep({ latest: tag });
  }

  /* In the page before any text, so that screen readers read out what is put in it. */
  const live = document.createElement('div');
  live.setAttribute('role', 'status');

  function notice(text, link, onDismiss) {
    const box = document.createElement('div');
    box.id = 'update-notice';
    box.className = 'notice';
    box.append(text + ' ');
    if (link) {
      const a = document.createElement('a');
      a.href = link;
      a.target = '_blank';
      a.rel = 'noopener';
      a.textContent = 'See the release';
      box.append(a);
    }
    const button = document.createElement('button');
    button.type = 'button';
    button.textContent = 'Dismiss';
    button.onclick = () => { box.remove(); if (onDismiss) onDismiss(); };
    box.append(button);
    live.replaceChildren(box);
  }

  function offer(installed) {
    const latest = kept.latest;
    if (!latest || compareVersions(latest, installed) <= 0) return false;
    notice('Version ' + latest.replace(/^v/i, '') + ' is available. Installed: ' + installed + '.',
      'https://github.com/' + repo + '/releases/tag/' + encodeURIComponent(latest), () => keep({ dismissed: latest }));
    return true;
  }

  async function onOpen() {
    (document.querySelector('.page, main') || document.body).prepend(live);
    document.addEventListener('click', (e) => { // a page may draw its own button later
      const pressed = e.target.closest('#check-update');
      if (pressed) onButton(pressed);
    });
    try {
      const installed = await readInstalled();
      if (!installed) return;
      addButton();
      const age = Date.now() - (kept.asked || 0);
      if (age < 0 || age > DAY) await askGitHub().catch(() => {});
      if (kept.latest !== kept.dismissed) offer(installed);
    } catch (e) { /* no answer from the camera */ }
  }

  async function onButton(button) {
    button.disabled = true;
    try {
      const installed = await readInstalled();
      if (!installed) notice('The camera did not say which version is installed.');
      else {
        await askGitHub();
        if (!offer(installed)) notice('You have the newest version, ' + installed + '.');
      }
    } catch (e) {
      notice('Could not check for updates: this browser got no answer from GitHub (' + e.message + ').');
    }
    button.disabled = false;
  }

  function addButton() {
    const source = document.querySelector('a.source');
    if (!source) return;
    const button = document.createElement('button');
    button.type = 'button';
    button.id = 'check-update';
    button.dataset.icon = 'update';
    button.textContent = 'Check for updates';
    if (source.closest('nav')) source.before(button);
    else { button.className = 'link'; source.after(button); }
  }

  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', onOpen); else onOpen();
})();
