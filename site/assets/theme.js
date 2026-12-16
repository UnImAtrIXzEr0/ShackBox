// Runs before the page is drawn: marks that JavaScript runs (for the
// scroll-in effects) and applies a colour theme the visitor picked earlier
// (kept in this browser only). Without a pick the page follows the system.
(function () {
  var root = document.documentElement;
  root.classList.add('js');
  try {
    var t = localStorage.getItem('shackbox-theme');
    if (t === 'light' || t === 'dark') root.setAttribute('data-theme', t);
  } catch (e) { /* storage blocked: follow the system */ }
})();
