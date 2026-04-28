# Aseprite Web Harness

Static scaffolding for the WASM/Emscripten port of Aseprite.

## Serving locally

From this directory:

```
python3 -m http.server 8080
```

Then open `http://localhost:8080/`.

## COOP/COEP headers

Not required for v1. The build is single-threaded with ASYNCIFY, so we do not
need `SharedArrayBuffer` and therefore do not need `Cross-Origin-Opener-Policy:
same-origin` / `Cross-Origin-Embedder-Policy: require-corp`. This keeps local
serving painless and avoids third-party isolation issues.

## Build artifacts

`aseprite.js`, `aseprite.wasm`, and `aseprite.data` are not yet built. Once the
Emscripten build produces them, copy them into this directory alongside
`index.html`. Then:

- Uncomment the loader block in `loader.js` that injects `aseprite.js`.
- Add `/aseprite.js`, `/aseprite.wasm`, `/aseprite.data` to `PRECACHE_URLS` in
  `sw.js` and bump `CACHE_NAME` (e.g. `aseprite-v2`) so clients refresh.
