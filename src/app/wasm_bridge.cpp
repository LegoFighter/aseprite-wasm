// Aseprite WASM port — introspection bridges
// Copyright (C) 2026 Igara Studio S.A.
//
// This file is released under the terms of the MIT license.

#ifdef __EMSCRIPTEN__

  #ifdef HAVE_CONFIG_H
    #include "config.h"
  #endif

  #include "app/app.h"
  #include "app/context.h"
  #include "app/doc.h"
  #include "app/ui/editor/editor.h"
  #include "doc/sprite.h"
  #include "gfx/rect.h"
  #include "ui/manager.h"
  #include "ui/widget.h"
  #include "ui/window.h"

  #include <cstdio>
  #include <cstring>
  #include <emscripten.h>
  #include <sstream>
  #include <string>

namespace {

// JSON-escape a string into out. Conservative: escapes the JSON-required
// chars and ASCII control codes; passes through other UTF-8 bytes.
void json_escape(std::string& out, const std::string& s)
{
  for (unsigned char c : s) {
    switch (c) {
      case '"':  out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof(buf), "\\u%04x", c);
          out += buf;
        }
        else {
          out += static_cast<char>(c);
        }
        break;
    }
  }
}

// Static buffer that owns the JSON returned to JS. JS reads it via
// Module.UTF8ToString; the pointer stays valid until the next query.
char g_query_buf[16 * 1024];

const char* return_json(const std::string& s)
{
  std::snprintf(g_query_buf, sizeof(g_query_buf), "%s", s.c_str());
  return g_query_buf;
}

// Walk up the widget chain from `from` and emit a JSON array of
// {type, id, text} entries — ancestor-first.
void describe_chain(std::string& out, ui::Widget* from)
{
  out += "[";
  // Collect the chain root-first.
  std::vector<ui::Widget*> chain;
  for (ui::Widget* w = from; w != nullptr; w = w->parent())
    chain.push_back(w);
  for (size_t i = chain.size(); i-- > 0;) {
    if (i + 1 != chain.size())
      out += ",";
    ui::Widget* w = chain[i];
    out += "{\"type\":";
    out += std::to_string(w->type());
    out += ",\"id\":\"";
    json_escape(out, w->id());
    out += "\",\"text\":\"";
    json_escape(out, w->text());
    out += "\",\"hasFocus\":";
    out += (w->hasFocus() ? "true" : "false");
    out += ",\"isMagnet\":";
    out += (w->isFocusMagnet() ? "true" : "false");
    out += "}";
  }
  out += "]";
}

} // namespace

extern "C" {

// Returns a JSON snapshot of the current UI state. Shape:
//   {
//     "windowCount": <int>,
//     "topWindow": { "id": "...", "text": "...", "isForeground": bool } | null,
//     "focus": { "id": "...", "text": "...", "type": <int> } | null,
//     "focusChain": [ { "type": ..., "id": ..., "text": ..., "hasFocus": bool, "isMagnet": bool }, ... ],
//     "docCount": <int>,
//     "activeDoc": { "name": "...", "w": <int>, "h": <int> } | null
//   }
//
// JS usage:
//   const ptr = Module.ccall('aseprite_query_state', 'number', [], []);
//   JSON.parse(Module.UTF8ToString(ptr));
EMSCRIPTEN_KEEPALIVE
const char* aseprite_query_state()
{
  std::string out;
  out += "{";

  ui::Manager* mgr = ui::Manager::getDefault();

  // Window list (manager's children are windows).
  out += "\"windowCount\":";
  out += std::to_string(mgr ? mgr->children().size() : 0);

  // Topmost window (the foreground / desktop window in z-order — last
  // child, since Aseprite paints front-to-back).
  out += ",\"topWindow\":";
  ui::Window* topWin = nullptr;
  if (mgr && !mgr->children().empty()) {
    for (auto it = mgr->children().rbegin(); it != mgr->children().rend(); ++it) {
      auto* w = static_cast<ui::Window*>(*it);
      if (w->isVisible()) {
        topWin = w;
        break;
      }
    }
  }
  if (topWin) {
    out += "{\"id\":\"";
    json_escape(out, topWin->id());
    out += "\",\"text\":\"";
    json_escape(out, topWin->text());
    out += "\",\"isForeground\":";
    out += (topWin->isForeground() ? "true" : "false");
    out += ",\"isDesktop\":";
    out += (topWin->isDesktop() ? "true" : "false");
    out += "}";
  }
  else {
    out += "null";
  }

  // Focus widget.
  out += ",\"focus\":";
  ui::Widget* fw = mgr ? mgr->getFocus() : nullptr;
  if (fw) {
    out += "{\"id\":\"";
    json_escape(out, fw->id());
    out += "\",\"text\":\"";
    json_escape(out, fw->text());
    out += "\",\"type\":";
    out += std::to_string(fw->type());
    out += "}";
  }
  else {
    out += "null";
  }

  // Ancestor chain of the focus widget (root → focus). Useful for
  // verifying the focus is inside the expected dialog.
  out += ",\"focusChain\":";
  if (fw)
    describe_chain(out, fw);
  else
    out += "[]";

  // Document count + active doc info.
  app::Context* ctx = app::App::instance() ? app::App::instance()->context() : nullptr;
  int docCount = 0;
  app::Doc* activeDoc = nullptr;
  if (ctx) {
    for (app::Doc* d : ctx->documents()) {
      ++docCount;
      (void)d;
    }
    activeDoc = ctx->activeDocument();
  }
  out += ",\"docCount\":";
  out += std::to_string(docCount);
  out += ",\"activeDoc\":";
  if (activeDoc && activeDoc->sprite()) {
    out += "{\"name\":\"";
    json_escape(out, activeDoc->name());
    out += "\",\"w\":";
    out += std::to_string(activeDoc->sprite()->width());
    out += ",\"h\":";
    out += std::to_string(activeDoc->sprite()->height());
    out += "}";
  }
  else {
    out += "null";
  }

  out += "}";
  return return_json(out);
}

// Returns a JSON object describing the active editor's view bounds in
// canvas backing-pixel coordinates, plus the projected sprite area
// (where doc pixels actually paint). Useful for QA tests so they can
// click/drag inside the document instead of guessing pixel locations.
//
// Shape:
//   {
//     "view": { "x": ..., "y": ..., "w": ..., "h": ... }, // editor widget bounds
//     "sprite": { "x": ..., "y": ..., "w": ..., "h": ... } // doc-pixels mapped to screen
//   }
//   or "null" when there's no active editor.
EMSCRIPTEN_KEEPALIVE
const char* aseprite_query_active_editor_bounds()
{
  app::Editor* editor = app::Editor::activeEditor();
  if (!editor || !editor->sprite())
    return return_json("null");

  const gfx::Rect view = editor->bounds();
  const gfx::Rect docArea(0, 0, editor->sprite()->width(), editor->sprite()->height());
  const gfx::Rect spriteOnScreen = editor->editorToScreen(docArea);

  std::string out;
  out += "{\"view\":{\"x\":";
  out += std::to_string(view.x);
  out += ",\"y\":";
  out += std::to_string(view.y);
  out += ",\"w\":";
  out += std::to_string(view.w);
  out += ",\"h\":";
  out += std::to_string(view.h);
  out += "},\"sprite\":{\"x\":";
  out += std::to_string(spriteOnScreen.x);
  out += ",\"y\":";
  out += std::to_string(spriteOnScreen.y);
  out += ",\"w\":";
  out += std::to_string(spriteOnScreen.w);
  out += ",\"h\":";
  out += std::to_string(spriteOnScreen.h);
  out += "}}";
  return return_json(out);
}

// Returns a JSON array describing every visible top-level window:
//   [{ "id":"...", "text":"...", "isForeground":bool, "isDesktop":bool }]
EMSCRIPTEN_KEEPALIVE
const char* aseprite_query_windows()
{
  std::string out = "[";
  ui::Manager* mgr = ui::Manager::getDefault();
  if (mgr) {
    bool first = true;
    for (auto* child : mgr->children()) {
      auto* w = static_cast<ui::Window*>(child);
      if (!w->isVisible())
        continue;
      if (!first)
        out += ",";
      first = false;
      out += "{\"id\":\"";
      json_escape(out, w->id());
      out += "\",\"text\":\"";
      json_escape(out, w->text());
      out += "\",\"isForeground\":";
      out += (w->isForeground() ? "true" : "false");
      out += ",\"isDesktop\":";
      out += (w->isDesktop() ? "true" : "false");
      out += "}";
    }
  }
  out += "]";
  return return_json(out);
}

} // extern "C"

#endif // __EMSCRIPTEN__
