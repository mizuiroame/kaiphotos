// KaiPhotos: Share on the local network's page (source/sharepage.c). Without it the page
// still works: each photo is a link to itself. With it: a lightbox (also opened by the
// address's #number), arrows, swipes, light or dark, and Download all.
(function () {
  'use strict';
  var d = document, root = d.documentElement, THEME = 'kaiphotos-theme';
  var shots = Array.prototype.slice.call(d.querySelectorAll('.shot'));
  var box = d.getElementById('box'), img = d.getElementById('box-img'), title = d.getElementById('box-title');
  var at = d.getElementById('box-at'), save = d.getElementById('box-save');
  var prev = d.getElementById('box-prev'), next = d.getElementById('box-next');
  var current = -1, opener = null, ahead = new Image();

  // --- Light or dark: the system's at first, then the one chosen. ---
  function stored() {
    try { return localStorage.getItem(THEME); } catch (e) { return null; }
  }
  var theme = d.getElementById('theme'), kept = stored();
  if (kept === 'light' || kept === 'dark') root.setAttribute('data-theme', kept);
  theme.hidden = false;
  theme.addEventListener('click', function () {
    var now = root.getAttribute('data-theme') ||
      (window.matchMedia && matchMedia('(prefers-color-scheme: light)').matches ? 'light' : 'dark');
    var then = now === 'dark' ? 'light' : 'dark';
    root.setAttribute('data-theme', then);
    try { localStorage.setItem(THEME, then); } catch (e) { /* Private browsing: this visit only. */ }
  });

  // --- The lightbox ---
  function nameOf(n) { return shots[n].querySelector('img').alt; }

  function show(n) {
    if (n < 0 || n >= shots.length) return;
    current = n;
    img.src = shots[n].getAttribute('href');
    img.alt = nameOf(n);
    title.textContent = nameOf(n);
    at.textContent = (n + 1) + ' / ' + shots.length;
    save.href = '/d/' + n;
    prev.disabled = n === 0;
    next.disabled = n === shots.length - 1;
    if (n + 1 < shots.length) ahead.src = shots[n + 1].getAttribute('href');
    box.hidden = false;
    d.body.classList.add('locked');
    if (location.hash !== '#' + n) history.replaceState(null, '', '#' + n);
  }

  function close() {
    if (current < 0) return;
    box.hidden = true;
    current = -1;
    img.removeAttribute('src');
    d.body.classList.remove('locked');
    history.replaceState(null, '', location.pathname);
    if (opener) opener.focus();
  }

  shots.forEach(function (a, n) {
    a.addEventListener('click', function (e) {
      if (e.ctrlKey || e.metaKey || e.shiftKey || e.button) return;  // A new tab: the photo alone.
      e.preventDefault();
      opener = a;
      show(n);
    });
  });
  prev.addEventListener('click', function () { show(current - 1); });
  next.addEventListener('click', function () { show(current + 1); });
  d.getElementById('box-close').addEventListener('click', close);
  box.addEventListener('click', function (e) {
    if (e.target === box || e.target.classList.contains('stage')) close();
  });
  d.addEventListener('keydown', function (e) {
    if (current < 0) return;
    if (e.key === 'Escape') close();
    else if (e.key === 'ArrowLeft') show(current - 1);
    else if (e.key === 'ArrowRight') show(current + 1);
  });

  var startX = null;
  box.addEventListener('touchstart', function (e) {
    startX = e.touches.length === 1 ? e.touches[0].clientX : null;
  }, { passive: true });
  box.addEventListener('touchend', function (e) {
    if (startX === null) return;
    var dx = e.changedTouches[0].clientX - startX;
    startX = null;
    if (Math.abs(dx) > 50) show(current + (dx < 0 ? 1 : -1));
  });

  var asked = /^#(\d{1,6})$/.exec(location.hash);
  if (asked) show(parseInt(asked[1], 10));

  // --- Download all: one after another, as the console sends one at a time. ---
  var all = d.getElementById('all');
  if (!all || !shots.length) return;
  var count = all.querySelector('.n'), total = count.textContent;
  all.hidden = false;
  all.addEventListener('click', function () {
    var n = 0;
    all.disabled = true;
    (function step() {
      if (n >= shots.length) {
        all.disabled = false;
        count.textContent = total;
        return;
      }
      var a = d.createElement('a');
      a.href = '/d/' + n;
      a.download = '';
      d.body.appendChild(a);
      a.click();
      a.remove();
      n++;
      count.textContent = n + ' / ' + shots.length;
      setTimeout(step, 900);
    })();
  });
})();
