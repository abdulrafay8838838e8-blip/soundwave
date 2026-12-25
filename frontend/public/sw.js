// Keeps the app's own files so it opens instantly and without a connection. Never touches the API
// or audio: those are on another origin and always go to the network.
const CACHE = "soundwave-v1";
self.addEventListener("install", (e) => { e.waitUntil(caches.open(CACHE).then((c) => c.addAll(["/", "/icon.svg", "/config.js"]))); self.skipWaiting(); });
self.addEventListener("activate", (e) => e.waitUntil(caches.keys().then((k) => Promise.all(k.filter((x) => x !== CACHE).map((x) => caches.delete(x)))).then(() => self.clients.claim())));
self.addEventListener("fetch", (e) => {
  const u = new URL(e.request.url);
  if (e.request.method !== "GET" || u.origin !== location.origin) return;
  const save = (r, key) => { if (r.ok) { const copy = r.clone(); caches.open(CACHE).then((c) => c.put(key, copy)); } return r; };
  if (u.pathname.startsWith("/assets/")) e.respondWith(caches.match(e.request).then((hit) => hit || fetch(e.request).then((r) => save(r, e.request))));       // these names change with their contents
  else if (e.request.mode === "navigate") e.respondWith(fetch(e.request).then((r) => save(r, "/")).catch(() => caches.match("/")));
  else e.respondWith(fetch(e.request).then((r) => save(r, e.request)).catch(() => caches.match(e.request)));
});
