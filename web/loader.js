const canvas = document.getElementById('canvas');
const bootEl = document.getElementById('boot');

let Module = null;

function setBoot(text) {
  if (bootEl) bootEl.textContent = text;
}
function hideBoot() {
  if (bootEl) bootEl.classList.add('hidden');
}

async function loadAseprite() {
  setBoot('Loading aseprite.js…');
  const script = document.createElement('script');
  script.src = 'aseprite.js';
  document.body.appendChild(script);
  await new Promise((resolve, reject) => {
    script.addEventListener('load', resolve);
    script.addEventListener('error', () => reject(new Error('failed to load aseprite.js')));
  });

  setBoot('Initializing module…');
  Module = await window.AsepriteModule({
    canvas,
    print: (t) => console.log('[aseprite]', t),
    printErr: (t) => console.warn('[aseprite]', t),
    noInitialRun: true,
  });
  window.Module = Module;
}

function enterEditorMode() {
  // SDL's video driver is disabled under Emscripten (see laf/os/sdl/window.cpp
  // and system.cpp). JS fully owns the canvas backing store. We render the
  // editor at half the viewport's pixel resolution and CSS-upscale 2×
  // (image-rendering: pixelated keeps pixel-art crisp). This way Aseprite's
  // theme paints native-size assets — no fragile guiscale=2 path that
  // mis-aligns 9-patch slice math — while the user still sees a legible
  // 2×-scaled UI on a typical display.
  const UI_SCALE = 2;
  const sizeToViewport = () => {
    const cssW = Math.floor(window.innerWidth);
    const cssH = Math.floor(window.innerHeight);
    canvas.width = Math.max(1, Math.floor(cssW / UI_SCALE));
    canvas.height = Math.max(1, Math.floor(cssH / UI_SCALE));
    canvas.style.width = cssW + 'px';
    canvas.style.height = cssH + 'px';
  };
  sizeToViewport();

  let resizeTimer = 0;
  const scheduleResizeNotify = () => {
    clearTimeout(resizeTimer);
    resizeTimer = setTimeout(() => {
      if (!Module || typeof Module._aseprite_notify_resize !== 'function') return;
      sizeToViewport();
      Module._aseprite_notify_resize(canvas.width, canvas.height);
    }, 120);
  };
  window.addEventListener('resize', scheduleResizeNotify);
  window.matchMedia('(orientation: portrait)').addEventListener?.('change', scheduleResizeNotify);

  // Pointer events -> aseprite_inject_pointer (C entrypoint in
  // laf/os/sdl/pointer_injector.cpp). Event type ints match os::Event::Type:
  // 11=MouseMove, 12=MouseDown, 13=MouseUp.
  const POINTER_EVENT_TYPES = { pointerdown: 12, pointermove: 11, pointerup: 13, pointercancel: 13 };
  const POINTER_KIND = { mouse: 1, pen: 2, touch: 3 };
  function forwardPointer(ev) {
    if (!Module || typeof Module._aseprite_inject_pointer !== 'function') return;
    ev.preventDefault();
    const typeCode = POINTER_EVENT_TYPES[ev.type];
    if (typeCode === undefined) return;
    const rect = canvas.getBoundingClientRect();
    const sx = canvas.width / rect.width;
    const sy = canvas.height / rect.height;
    const emit = (e) => {
      const x = (e.clientX - rect.left) * sx;
      const y = (e.clientY - rect.top) * sy;
      // For down/up, PointerEvent.buttons is the post-event held-button
      // bitfield (0 on pointerup), so we'd lose the click identity. Use
      // e.button (which button changed: 0=left, 1=mid, 2=right) and
      // promote it into the same bitfield shape our injector expects.
      let buttonsBits;
      if (e.type === 'pointerdown' || e.type === 'pointerup' || e.type === 'pointercancel') {
        buttonsBits = (e.button === 2) ? 2 : (e.button === 1) ? 4 : 1;
      } else {
        buttonsBits = e.buttons;
      }
      Module._aseprite_inject_pointer(
        typeCode, x, y,
        e.pressure, e.tiltX ?? 0, e.tiltY ?? 0,
        POINTER_KIND[e.pointerType] ?? 1,
        buttonsBits);
    };
    if (ev.type === 'pointermove' && typeof ev.getCoalescedEvents === 'function') {
      const coal = ev.getCoalescedEvents();
      if (coal.length > 0) { for (const c of coal) emit(c); return; }
    }
    emit(ev);
  }
  for (const n of ['pointerdown', 'pointermove', 'pointerup', 'pointercancel']) {
    canvas.addEventListener(n, forwardPointer, { passive: false });
  }

  canvas.addEventListener('wheel', (ev) => {
    if (!Module || typeof Module._aseprite_inject_wheel !== 'function') return;
    ev.preventDefault();
    const rect = canvas.getBoundingClientRect();
    const sx = canvas.width / rect.width;
    const sy = canvas.height / rect.height;
    const x = (ev.clientX - rect.left) * sx;
    const y = (ev.clientY - rect.top) * sy;
    let mods = 0;
    if (ev.shiftKey) mods |= 1;
    if (ev.ctrlKey)  mods |= 2;
    if (ev.altKey)   mods |= 4;
    if (ev.metaKey)  mods |= 8;
    const scale = (ev.deltaMode === 1) ? 40 : (ev.deltaMode === 2) ? 400 : 1;
    Module._aseprite_inject_wheel(x, y, ev.deltaX * scale, ev.deltaY * scale, mods);
  }, { passive: false });

  // Keyboard events -> aseprite_inject_key. Event type ints match
  // os::Event::Type: 16=KeyDown, 17=KeyUp. Modifiers: 1=Shift, 2=Ctrl, 4=Alt, 8=Cmd.
  const KEY_EVENT_TYPES = { keydown: 16, keyup: 17 };
  const KEY_SCANCODE = (() => {
    const m = {};
    for (let i = 0; i < 26; i++) m['Key' + String.fromCharCode(65 + i)] = i + 1;
    for (let i = 0; i < 10; i++) m['Digit' + i] = 27 + i;
    for (let i = 0; i < 10; i++) m['Numpad' + i] = 37 + i;
    for (let i = 1; i <= 12; i++) m['F' + i] = 46 + i;
    Object.assign(m, {
      Escape: 59, Backquote: 60, Minus: 61, Equal: 62, Backspace: 63, Tab: 64,
      BracketLeft: 65, BracketRight: 66, Enter: 67, Semicolon: 68, Quote: 69,
      Backslash: 70, IntlBackslash: 71, Comma: 72, Period: 73, Slash: 74,
      Space: 75, Insert: 76, Delete: 77, Home: 78, End: 79, PageUp: 80,
      PageDown: 81, ArrowLeft: 82, ArrowRight: 83, ArrowUp: 84, ArrowDown: 85,
      NumpadDivide: 86, NumpadMultiply: 87, NumpadSubtract: 88, NumpadAdd: 89,
      NumpadDecimal: 90, NumpadEnter: 91,
      ShiftLeft: 114, ShiftRight: 115, ControlLeft: 116, ControlRight: 117,
      AltLeft: 118, AltRight: 119, MetaLeft: 120, MetaRight: 121,
      CapsLock: 126,
    });
    return m;
  })();
  function forwardKey(ev) {
    if (!Module || typeof Module._aseprite_inject_key !== 'function') return;
    const typeCode = KEY_EVENT_TYPES[ev.type];
    if (typeCode === undefined) return;
    const scancode = KEY_SCANCODE[ev.code] || 0;
    let mods = 0;
    if (ev.shiftKey) mods |= 1;
    if (ev.ctrlKey)  mods |= 2;
    if (ev.altKey)   mods |= 4;
    if (ev.metaKey)  mods |= 8;
    const unicode = (ev.key && ev.key.length === 1) ? ev.key.charCodeAt(0) : 0;
    if (ev.ctrlKey || ev.metaKey || ev.altKey ||
        (ev.code && (ev.code === 'Tab' || ev.code.startsWith('F') || ev.code === 'Escape'))) {
      ev.preventDefault();
    }
    Module._aseprite_inject_key(typeCode, scancode, mods, unicode, ev.repeat ? 1 : 0);
  }
  window.addEventListener('keydown', forwardKey, { passive: false });
  window.addEventListener('keyup', forwardKey, { passive: false });

  hideBoot();
  try {
    const rc = Module.callMain([]);
    console.log('[aseprite] main() returned exit', rc);
  } catch (err) {
    console.error('[aseprite] main() threw:', err);
  }
}

if ('serviceWorker' in navigator) {
  navigator.serviceWorker.register('sw.js').catch((err) => console.error('sw registration failed', err));
}

loadAseprite()
  .then(enterEditorMode)
  .catch((err) => {
    setBoot('Failed to load: ' + err.message);
    console.error(err);
  });
