// После первой загрузки игра открывается из кэша (и без интернета)
const CACHE = 'kotbarista-@VER@';
self.addEventListener('install', () => self.skipWaiting());
self.addEventListener('activate', e => e.waitUntil(
  caches.keys().then(ks => Promise.all(ks.filter(k => k.startsWith('kotbarista-') && k !== CACHE).map(k => caches.delete(k)))).then(() => self.clients.claim())));
self.addEventListener('fetch', e => {
  const r = e.request;
  if (r.method !== 'GET' || new URL(r.url).origin !== location.origin) return;
  const keep = res => { if (res.ok) { const copy = res.clone(); caches.open(CACHE).then(c => c.put(r, copy)).catch(() => {}); } return res; };
  if (r.mode === 'navigate') e.respondWith(fetch(r).then(keep).catch(() => caches.match(r)));
  else e.respondWith(caches.match(r).then(hit => hit || fetch(r).then(keep)));
});
