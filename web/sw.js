// sw.js - service worker: keeps the site files in the browser cache so the
// app opens with no network. Everything it caches comes from this site.
const CACHE = "hostel-split-v1";
const FILES = ["./", "index.html", "styles.css", "app.js", "core.js", "hostel-split.wasm"];

self.addEventListener("install", (event) => {
  event.waitUntil(caches.open(CACHE).then((cache) => cache.addAll(FILES)).then(() => self.skipWaiting()));
});

self.addEventListener("activate", (event) => {
  event.waitUntil(
    caches.keys()
      // Other apps on the same github.io address keep their offline files here too, so only old copies of this one may go.
      .then((names) => Promise.all(names.filter((n) => n.startsWith("hostel-split-") && n !== CACHE).map((n) => caches.delete(n))))
      .then(() => self.clients.claim()));
});

// Network first (so updates show up), fall back to the cache when offline.
self.addEventListener("fetch", (event) => {
  if (event.request.method !== "GET") return;
  event.respondWith(
    fetch(event.request)
      .then((response) => {
        const copy = response.clone();
        caches.open(CACHE).then((cache) => cache.put(event.request, copy));
        return response;
      })
      .catch(() => caches.match(event.request)));
});
