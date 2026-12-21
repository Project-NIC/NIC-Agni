// The page kept for use without the internet: the network first, so that a newer page is taken
// when there is one, and the copy kept where there is none.
const KEPT = 'agni-page';
const FILES = ['./', 'index.html', 'page.css', 'page.js', 'frames.js', 'cable.js', 'usbserial.js',
  'manifest.webmanifest', 'icon-192.png', 'icon-512.png'];

self.addEventListener('install', (event) => {
  event.waitUntil(caches.open(KEPT).then((cache) => cache.addAll(FILES)));
  self.skipWaiting();
});

self.addEventListener('activate', (event) => {
  event.waitUntil(self.clients.claim());
});

self.addEventListener('fetch', (event) => {
  if (event.request.method !== 'GET') return;
  event.respondWith(fetch(event.request).then((answer) => {
    if (answer.ok) {
      const copy = answer.clone();
      caches.open(KEPT).then((cache) => cache.put(event.request, copy));
    }
    return answer;
  }, () => caches.match(event.request, {ignoreSearch: true})));
});
