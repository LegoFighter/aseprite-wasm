# Aseprite — WebAssembly port

This is an unofficial, experimental fork of [Aseprite](https://github.com/aseprite/aseprite)
that compiles to WebAssembly via Emscripten and runs in the browser. The
motivation was simple: I wanted to draw with an Apple Pencil on iPad, and there
is no native iPad build of Aseprite.

> **License notice.** Aseprite source is distributed under [Igara Studio's
> EULA](EULA.txt). The EULA permits compiling and modifying the source for
> personal use or to propose a contribution upstream — both of which apply
> here. It does **not** permit distributing compiled binaries. For that
> reason this repository ships **source only**: `web/aseprite.{js,wasm,data}`
> are `.gitignore`d and not present in any release. To run the port you must
> clone and build it yourself.

## Reporting issues

This fork's [issue tracker](https://github.com/LegoFighter/aseprite-wasm/issues)
is **scoped to the WebAssembly / browser build only**. Please file:

- ✅ Build failures with `emcmake` / `emmake` / Emscripten toolchain.
- ✅ Things that work on a desktop Aseprite build but not in the browser
  (rendering glitches, missing input, performance regressions, file I/O
  through the JS bridge, Apple Pencil / pointer issues).
- ✅ Suggestions specific to the web host page (`web/index.html`,
  `web/loader.js`, service worker, manifest).

Please do **not** file:

- ❌ General Aseprite bugs that also reproduce in the official desktop build —
  those belong upstream at
  [aseprite/aseprite/issues](https://github.com/aseprite/aseprite/issues).
- ❌ Feature requests for Aseprite itself (tools, file formats, scripting API).
- ❌ Licensing / commercial questions — contact
  [Igara Studio](https://www.aseprite.org/).

## Status

Working:

- Aseprite UI rendered to an HTML canvas (full toolbox, timeline, layer panel,
  color pickers, menus).
- Pointer input with pressure / tilt / palm-rejection via the Pointer Events
  API — Apple Pencil on iPad Safari, Wacom on desktop browsers, plain mouse.
- Keyboard input including modifiers and held-key events.
- Mouse wheel for zoom / scroll.
- Dynamic resize when the host page changes the canvas size.
- File open / save through the Emscripten in-memory filesystem (drag-and-drop
  in the host page, save back via download).
- Single-format export (PNG) and `.aseprite` round-trip.

Not yet working / known to be broken:

- No multi-threading. The build is single-threaded with `ASYNCIFY` (see
  *Architecture* below). Heavy operations block the main thread.
- No clipboard integration with the host OS (in-app copy/paste only).
- Lua scripting is **disabled** in the WASM build.
- No persistent storage. Files live in the Emscripten MEMFS for the duration
  of the session.
- No native file dialogs — all I/O is routed through the host page.
- A custom "QA harness" (`web/qa-harness.js`) exists for headless regression
  checks but is not user-facing.

## Building

Prerequisites:

- Emscripten SDK (tested with 3.1.x). `emcmake` and `emmake` must be on PATH.
- CMake ≥ 3.16, Ninja, Python 3.
- Standard Aseprite build prerequisites for your host (so the recursive
  submodule fetch and configure step succeeds).

```sh
# Clone with submodules — the laf submodule points at LegoFighter/laf,
# wasm-port branch.
git clone --recursive https://github.com/LegoFighter/aseprite-wasm.git
cd aseprite-wasm

# Configure under Emscripten.
mkdir build && cd build
emcmake cmake -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DENABLE_UI=ON \
  -DENABLE_SCRIPTING=OFF \
  -DLAF_BACKEND=web \
  ..

emmake ninja aseprite

# Copy the build outputs into the static harness.
cp bin/aseprite.{js,wasm,data} ../web/

# Serve and open.
cd ../web
python3 -m http.server 8080
# → http://localhost:8080/
```

There is no need for `Cross-Origin-Opener-Policy` / `Cross-Origin-Embedder-Policy`
headers because the build is single-threaded — `SharedArrayBuffer` is not used.

## Architecture

The desktop builds of Aseprite sit on top of [`laf`](https://github.com/aseprite/laf),
a small platform-abstraction library (windows, surfaces, events, clipboard). The
port introduces a new `os/web/` backend in laf that draws to an HTML canvas
through a thin C++/JS bridge, plus a small set of patches to Aseprite itself
that make the desktop main loop cooperate with the browser event loop.

### `laf/os/web/`

- **`SurfaceWeb`** — implements `os::Surface` over a Canvas2D context. All
  blits and rectangle fills land in an off-screen `m_pixels` buffer; the buffer
  is flushed to the real canvas with a *dirty rectangle* tracker so we don't
  re-upload the entire surface on every frame.
- **`SystemWeb`** — replaces `SystemSDL` under Emscripten. Stubs out display
  enumeration (we only have one canvas), routes events from the JS side, and
  reports the canvas's CSS size (not its backing-store size — see *Phase D*
  below).
- **`bridge.{h,cpp}`** — the JS-callable C entrypoints:
  `aseprite_inject_pointer`, `aseprite_inject_key`, `aseprite_inject_wheel`,
  `aseprite_notify_resize`, plus introspection getters used by the QA harness.

### `src/app/wasm_bridge.cpp`

A small Aseprite-side companion to laf's bridge. It exposes JSON-serialized
*state* — current document, selected tool, editor bounds, focused widget chain,
etc. — so the QA harness in `web/qa-harness.js` can drive deterministic tests
through real C++ state instead of brittle screen-coordinate scraping.

### Main-loop cooperation

Aseprite's GUI is built around a synchronous "modal window" loop —
`run_modal_window()` blocks until the window closes. Browsers can't yield like
that, so under Emscripten we compile with `ASYNCIFY`. Specifically:

- `app::Job::wait_for()` and the inner `run_modal_window` loop call
  `emscripten_sleep(0)` so control returns to the browser scheduler.
- The main `app_main` is replaced by a `requestAnimationFrame`-driven step
  function that calls into the Aseprite manager once per frame.
- All blocking I/O (file load/save) is routed through the same yielding path.

## How it was built — phase notes

The work happened in five phases. The distinctions are real, not just commit
hygiene — each phase resolved a specific class of bug that blocked the next.

### Phase 0 — making it compile

- Added an Emscripten branch to the top-level CMake.
- Disabled Skia (the desktop renderer): we draw to Canvas2D, so we don't need
  it and it's a 50MB+ build dependency.
- Disabled Lua scripting (no readily available wasm build).
- Stubbed `pthread_setname_np` in laf's `base/thread.cpp` for single-threaded
  builds.
- Set `thread_pool` to *n=0 synchronous mode*: jobs run inline on the calling
  thread.

### Phase 1 — UI visible in the browser (`wasm-port-v2 M1–M2`)

This was the biggest single chunk. To get any pixels on screen we needed:

- A new `os::Surface` implementation over Canvas2D (`SurfaceWeb`).
- A bypass of SDL's video subsystem (`SDL_INIT_VIDEO`) under Emscripten — SDL
  insists on owning a real GL context, which we don't have.
- The Aseprite main loop running cooperatively with `requestAnimationFrame`
  instead of blocking on SDL's event pump.

The "M2 WIP" commit ("compositing pipeline alive, canvas 0x0 bug remains")
captures the long bug: laf was creating its surface before the JS side reported
the canvas size, so everything composited into a 0×0 buffer. The fix was to
delay surface creation until the first `aseprite_notify_resize` call.

### Phase 2 — input (`M3, M5, M9`)

- Pointer events (`M3`): the host page registers `pointerdown/move/up/cancel`
  on the canvas and forwards them via `aseprite_inject_pointer`. Pressure /
  tilt come straight from `PointerEvent.pressure` / `tiltX/Y`.
- Keyboard (`M5`): a parallel `aseprite_inject_key` entrypoint with a key-code
  map. Modifiers (Shift/Ctrl/Alt/Meta) are explicitly set on the synthetic
  events so Aseprite's shortcut handling sees them.
- Wheel (`M9`): zoom and scroll forwarded through `aseprite_inject_wheel`.

### Phase 3 — rendering correctness (`M4, M6, M7, M8, M10`)

A series of small but maddening bugs:

- **Sprite-sheet fonts not rendering** (`M4`): laf decodes the PNG into its
  own pixel buffer; we had to flush that buffer onto the canvas before the
  text-rendering blits read from it.
- **Coordinate spaces** (`M6, M10`): three different coordinate systems were
  in play — CSS pixels, device pixels, and Aseprite's own UI-scale-multiplied
  coordinates. After two failed attempts (M6 used a CSS transform; M10 ripped
  that out), the working scheme is *1:1 backing coordinates everywhere* —
  the canvas backing store matches the surface size, and the JS side scales
  via plain CSS `width`/`height`.
- **9-patch rendering** (`M8`, then phase B): theme widgets use 9-patch
  scaling; the original implementation read corner widths from the wrong axis
  when the destination was narrower than the corners.
- **Pointer/wheel coordinates** (`M10` and follow-ups): had to stop applying
  device-pixel-ratio scaling to incoming events — they're already in CSS
  space.
- **Background color R/B swap** (`M8`): Canvas2D `ImageData` is RGBA, laf is
  BGRA by convention.

### Phase A — extract a clean bridge layer

By the end of v2 the JS↔C++ surface had grown organically into a soup of
exported functions sprinkled across `os/sdl/*` and `system_web.cpp`. Phase A
moved them into a dedicated `os/web/bridge.{h,cpp}` so the surface boundary
is auditable.

### Phase B — 9-patch coord fix (laf)

Theme rendering was still subtly wrong on narrow widgets. The 9-patch dst
clamp (introduced in v2) was right for width but not height; phase B
generalizes the clamp.

### Phase C — defer KeyUp one frame (laf)

Aseprite's tool/modal logic occasionally received a KeyUp before its KeyDown
had finished propagating, because both events arrived in the same JS task and
were drained inside the same C++ event-pump call. Solution: KeyUp events are
queued in `EventQueueWeb` and dispatched on the *next* frame. Also: the QA
harness was rewritten on top of the C++ state bridges (rather than DOM
sampling), since it now needs to wait one frame for KeyUp dispatches.

### Phase D — dirty-rect pixel flush

The canvas was being completely re-uploaded via `putImageData(fullSurface)`
every frame. Profiler showed this as the #1 cost on iPad. Phase D introduces
a dirty rectangle tracker in `SurfaceWeb`: every blit / fill / clear tags
the dirty bounds, and the per-frame flush only re-uploads the affected
rectangle. This also exposed a `lazy-flush` invariant — `m_pixels` must be
flushed before any direct `drawImage` blit reads from the canvas.

A new editor-bounds bridge was added so the dirty tracker can be invalidated
correctly when the editor scrolls.

## Repository layout

```
src/app/wasm_bridge.cpp        — Aseprite-side state introspection bridges
laf/                           — submodule → LegoFighter/laf, wasm-port branch
  os/web/                      — Canvas2D backend (added by this port)
  os/sdl/                      — SDL2 backend (refactor; used by desktop too)
web/                           — static harness (HTML/JS/SW/manifest/icons)
  index.html, loader.js, sw.js — host page
  qa-harness.js                — automation-driven regression checks
  README.md                    — local-serving instructions
WASM.md                        — this file
EULA.txt                       — original Aseprite EULA (preserved)
```

## Submodule

The `laf` submodule is repointed to
[`LegoFighter/laf`](https://github.com/LegoFighter/laf) `wasm-port` branch.
All other submodules are untouched and still pull from `aseprite/*`.

## Upstream

This is intended as a contribution proposal. If Igara Studio is interested in
landing a WebAssembly target upstream, I'd be happy to break this work into a
series of PRs — laf's web backend first, then the Aseprite-side glue.

## Acknowledgements

The hard work is in the original Aseprite codebase by David Capello and Igara
Studio. This fork is a thin shim that adapts it to a different host. All
copyright notices in the source tree are preserved.
