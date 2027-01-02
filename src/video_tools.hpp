#pragma once
// Video tools: the video fills the tab, repeats, or gives its current picture. Page scripts (run in a script
// world of their own) and the checks on what they hand back. Nothing here depends on a toolkit.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>

namespace horeyeus::video_tools {

inline constexpr const char* kWorld = "perow_video";
inline constexpr std::size_t kMaxPng = 40u * 1024u * 1024u;

// Web pages and local files. Built-in pages and goudp:// or go:// pages get no script.
inline bool offered(const std::string& url) {
    return url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0 || url.rfind("file://", 0) == 0;
}

// ==================== PAGE SCRIPTS ====================
// Every script is one expression whose value is a code: see result_text, plus "png:<base64>" and
// "screen:x,y,width,height,viewport width" from frame_script.
namespace detail {

// Finds videos in the page, in open shadow roots and in frames of the same site.
inline const char* kFind = R"JS(
var W = window;
function shown(el) {
  var view = el.ownerDocument.defaultView;
  if (!view) return false;
  var r = el.getBoundingClientRect();
  return r.width >= 2 && r.height >= 2 && view.getComputedStyle(el).visibility !== 'hidden';
}
function embeds(f) {
  if (!f.hasAttribute('allowfullscreen') && !/fullscreen/.test(f.getAttribute('allow') || '')) return false;
  var r = f.getBoundingClientRect();
  return shown(f) && r.width >= 200 && r.height >= 112;
}
function collect(root, chain, list, state) {
  var nodes = root.querySelectorAll('*');
  for (var i = 0; i < nodes.length; i++) {
    var n = nodes[i];
    if (n.shadowRoot) collect(n.shadowRoot, chain, list, state);
    if (n.localName === 'video') list.push({ video: n, chain: chain });
    else if (n.localName === 'iframe' || n.localName === 'frame') {
      var inner = null;
      try { inner = n.contentDocument; } catch (e) {}
      if (inner) collect(inner, [n].concat(chain), list, state);
      else if (embeds(n)) state.foreign = true;
    }
  }
}
// A box of the video's document as a box of the tab, cut by every frame on the way.
function toTop(box, chain) {
  var l = box[0], t = box[1], r = box[2], b = box[3];
  chain.forEach(function (f) {
    var at = f.getBoundingClientRect(), s = f.ownerDocument.defaultView.getComputedStyle(f);
    var x = at.left + f.clientLeft + (parseFloat(s.paddingLeft) || 0);
    var y = at.top + f.clientTop + (parseFloat(s.paddingTop) || 0);
    l = Math.max(l, 0) + x; t = Math.max(t, 0) + y;
    r = Math.min(r, f.clientWidth) + x; b = Math.min(b, f.clientHeight) + y;
  });
  return [l, t, r, b];
}
function find() {
  var list = [], state = { foreign: false };
  collect(document, [], list, state);
  list = list.filter(function (it) { return shown(it.video) && it.chain.every(shown); });
  var playing = list.filter(function (it) { return !it.video.paused && !it.video.ended; });
  var best = null, bestSeen = -1, bestFull = -1;
  if (playing.length === 1) best = playing[0];
  else list.forEach(function (it) {
    var r = it.video.getBoundingClientRect();
    var on = toTop([r.left, r.top, r.right, r.bottom], it.chain);
    var seen = Math.max(0, Math.min(on[2], W.innerWidth) - Math.max(on[0], 0)) *
               Math.max(0, Math.min(on[3], W.innerHeight) - Math.max(on[1], 0));
    var full = r.width * r.height;
    if (seen > bestSeen || (seen === bestSeen && full > bestFull)) { best = it; bestSeen = seen; bestFull = full; }
  });
  return { item: best, foreign: state.foreign };
}
// The video that fills the tab wins over the choice by playing and size.
function target() { return W.__perowVideo ? { item: W.__perowVideo.item, foreign: false } : find(); }
function missing(found) { return found.foreign ? 'frame' : 'none'; }
)JS";

inline const char* kFill = R"JS(
if (W.__perowVideo) { W.__perowVideo.undo(); return 'unfilled'; }
var found = find();
if (!found.item) return missing(found);
var v = found.item.video;
var saved = [v].concat(found.item.chain).map(function (el) {
  return { el: el, style: el.getAttribute('style'), popover: el.getAttribute('popover') };
});
var controls = v.getAttribute('controls');
var at = location.href.split('#')[0];
var timer = 0, lifted = false;
// WebKit refuses full screen for an open popover, which is how the video fills the view. In the corner box (box_script)
// the popover is closed for the time of full screen, so the video's own button works.
function lift() {
  if (lifted || !W.__perowVideo || !W.__perowVideo.box) return false;
  try { v.hidePopover(); } catch (e) { return false; }
  lifted = true;
  return true;
}
// The video's button: asked again at once. If that is refused too (another reason), the popover comes back, but only
// after the error event of this request.
function refused() {
  if (!lift()) return;
  try { v.requestFullscreen().catch(function () { setTimeout(lower, 200); }); } catch (e) { lower(); }
}
// A double click: a later retry no longer counts as the user's, so the popover goes before anyone asks.
function twice() { if (lift()) setTimeout(lower, 500); }
function lower() {
  if (!lifted || v.matches(':fullscreen')) return;
  lifted = false;
  try { v.showPopover(); } catch (e) {}
}
function put(el, name, value) { if (value === null) el.removeAttribute(name); else el.setAttribute(name, value); }
function undo() {
  if (!W.__perowVideo) return;
  W.__perowVideo = null;
  clearInterval(timer);
  W.removeEventListener('pagehide', undo);
  v.removeEventListener('fullscreenerror', refused);
  v.removeEventListener('fullscreenchange', lower);
  v.removeEventListener('dblclick', twice, true);
  saved.forEach(function (s) {
    try { s.el.hidePopover(); } catch (e) {}
    put(s.el, 'popover', s.popover);
    put(s.el, 'style', s.style);
  });
  put(v, 'controls', controls);
}
W.__perowVideo = { item: found.item, undo: undo };
var css = {
  'position': 'fixed', 'inset': '0', 'width': '100%', 'height': '100%', 'min-width': '0', 'min-height': '0',
  'max-width': 'none', 'max-height': 'none', 'margin': '0', 'padding': '0', 'border': '0', 'border-radius': '0',
  'outline': '0', 'box-sizing': 'border-box', 'display': 'block', 'visibility': 'visible', 'opacity': '1',
  'background': '#000', 'object-fit': 'contain', 'object-position': '50% 50%', 'transform': 'none',
  'translate': 'none', 'rotate': 'none', 'scale': 'none', 'zoom': '1', 'filter': 'none', 'clip-path': 'none',
  'mask': 'none', 'transition': 'none', 'animation': 'none', 'overflow': 'hidden'
};
try {
  saved.slice().reverse().forEach(function (s) {
    s.el.setAttribute('popover', 'manual');
    Object.keys(css).forEach(function (k) { s.el.style.setProperty(k, css[k], 'important'); });
    s.el.showPopover();
  });
  v.setAttribute('controls', '');
} catch (e) { undo(); return 'error'; }
timer = setInterval(function () {
  if (!v.isConnected || !v.ownerDocument.defaultView || (!lifted && !v.matches(':popover-open')) ||
      location.href.split('#')[0] !== at) undo();
}, 400);
W.addEventListener('pagehide', undo);
v.addEventListener('fullscreenerror', refused);
v.addEventListener('fullscreenchange', lower);
v.addEventListener('dblclick', twice, true);
return 'filled';
)JS";

inline const char* kUnfill = R"JS(
if (!window.__perowVideo) return 'nofill';
window.__perowVideo.undo();
return 'unfilled';
)JS";

inline const char* kRepeat = R"JS(
var found = target();
if (!found.item) return missing(found);
var v = found.item.video;
v.loop = !v.loop;
return v.loop ? 'repeat_on' : 'repeat_off';
)JS";

inline const char* kFrame = R"JS(
var found = target();
if (!found.item) return missing(found);
var v = found.item.video;
if (!v.videoWidth || !v.videoHeight || v.readyState < 2) return 'notready';
var w = Math.min(v.videoWidth, 4096), h = Math.max(1, Math.round(v.videoHeight * w / v.videoWidth));
try {
  var c = document.createElement('canvas');
  c.width = w; c.height = h;
  c.getContext('2d').drawImage(v, 0, 0, w, h);
  var u = c.toDataURL('image/png');
  return u.indexOf('data:image/png;base64,') === 0 ? 'png:' + u.slice(22) : 'error';
} catch (e) { if (!e || e.name !== 'SecurityError') return 'error'; }
// The site forbids reading the video: say where its picture is on the screen.
var r = v.getBoundingClientRect(), s = v.ownerDocument.defaultView.getComputedStyle(v);
function px(name) { return parseFloat(s[name]) || 0; }
var x = r.left + px('borderLeftWidth') + px('paddingLeft'), y = r.top + px('borderTopWidth') + px('paddingTop');
var bw = r.right - px('borderRightWidth') - px('paddingRight') - x;
var bh = r.bottom - px('borderBottomWidth') - px('paddingBottom') - y;
if (s.objectFit === 'contain' || s.objectFit === 'scale-down') {
  var k = Math.min(bw / v.videoWidth, bh / v.videoHeight);
  if (s.objectFit === 'scale-down') k = Math.min(k, 1);
  x += (bw - v.videoWidth * k) / 2; y += (bh - v.videoHeight * k) / 2;
  bw = v.videoWidth * k; bh = v.videoHeight * k;
}
var on = toTop([x, y, x + bw, y + bh], found.item.chain);
return 'screen:' + [on[0], on[1], on[2] - on[0], on[3] - on[1], W.innerWidth].map(Math.round).join(',');
)JS";

inline std::string wrap(const char* body) { return std::string("(function () {\n'use strict';") + kFind + body + "})()"; }

}  // namespace detail

inline std::string fill_script() { return detail::wrap(detail::kFill); }
inline std::string unfill_script() { return std::string("(function () {") + detail::kUnfill + "})()"; }
// For a filled view that stands in the corner box: its video may go full screen.
inline std::string box_script() { return "(function () { if (window.__perowVideo) window.__perowVideo.box = true; return ''; })()"; }
// A view as small as the corner box shows no scroll bars of its page: macOS may draw them inside the view, where they
// take room from the video. hide_ keeps what the page had, show_ puts it back.
inline std::string hide_bars_script() {
    return "(function () { if (window.__perowBars) return ''; var s = window.__perowVideo, docs = [document], saved = []; "
           "if (s && s.item) { docs.push(s.item.video.ownerDocument); s.item.chain.forEach(function (f) { docs.push(f.ownerDocument); }); } "
           "docs.forEach(function (d) { [d.documentElement, d.body].forEach(function (el) { "
           "if (!el || saved.some(function (x) { return x[0] === el; })) return; "
           "saved.push([el, el.style.getPropertyValue('overflow-x'), el.style.getPropertyValue('overflow-y'), "
           "el.style.getPropertyPriority('overflow-x'), el.style.getPropertyPriority('overflow-y')]); "
           "el.style.setProperty('overflow', 'hidden', 'important'); }); }); window.__perowBars = saved; return ''; })()";
}
inline std::string show_bars_script() {
    return "(function () { (window.__perowBars || []).forEach(function (x) { x[0].style.removeProperty('overflow'); "
           "if (x[1]) x[0].style.setProperty('overflow-x', x[1], x[3]); if (x[2]) x[0].style.setProperty('overflow-y', x[2], x[4]); }); "
           "window.__perowBars = null; return ''; })()";
}
// The browser left full screen by itself (tab switch, F11): the page leaves it too.
inline std::string leave_full_screen_script() {
    return "(function () { if (document.fullscreenElement) document.exitFullscreen().catch(function () {}); return ''; })()";
}
inline std::string repeat_script() { return detail::wrap(detail::kRepeat); }
inline std::string frame_script() { return detail::wrap(detail::kFrame); }

// ==================== CHECKS ON WHAT THE SCRIPTS HAND BACK ====================
// The message for a code; "" when there is nothing to say.
inline std::string result_text(const std::string& code) {
    if (code == "filled" || code == "unfilled" || code == "nofill") return "";
    if (code == "none") return "There is no video on this page.";
    if (code == "frame") return "This video is in a part of the page PEROW cannot change. Use full screen.";
    if (code == "repeat_on") return "The video repeats.";
    if (code == "repeat_off") return "The video plays once.";
    if (code == "notready") return "The video has no picture yet.";
    return "That did not work for this video.";
}

inline bool png_ok(const std::string& bytes) {
    static const char kSignature[] = "\x89PNG\r\n\x1a\n";
    return bytes.size() > 8 && bytes.size() <= kMaxPng && bytes.compare(0, 8, kSignature, 8) == 0;
}

// Bytes of a base64 picture from the page; "" for anything that is not a PNG of at most kMaxPng bytes.
inline std::string decode_png(const std::string& text) {
    if (text.size() % 4 != 0 || text.size() > (kMaxPng + 2) / 3 * 4) return "";
    std::string out;
    out.reserve(text.size() / 4 * 3);
    unsigned buffer = 0;
    int bits = 0;
    std::size_t end = text.size();
    for (int pad = 0; pad < 2 && end > 0 && text[end - 1] == '='; ++pad) --end;
    for (std::size_t i = 0; i < end; ++i) {
        const char c = text[i];
        int value;
        if (c >= 'A' && c <= 'Z') value = c - 'A';
        else if (c >= 'a' && c <= 'z') value = c - 'a' + 26;
        else if (c >= '0' && c <= '9') value = c - '0' + 52;
        else if (c == '+') value = 62;
        else if (c == '/') value = 63;
        else return "";
        buffer = ((buffer << 6) | static_cast<unsigned>(value)) & 0xffffffu;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<char>((buffer >> bits) & 0xffu));
        }
    }
    return png_ok(out) ? out : std::string();
}

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
};

// "screen:x,y,width,height,viewport width", whole numbers only.
inline bool parse_screen(const std::string& code, Rect& rect, int& view_width) {
    if (code.rfind("screen:", 0) != 0 || code.size() > 80) return false;
    long values[5] = {};
    std::size_t at = 7;
    for (int i = 0; i < 5; ++i) {
        const bool negative = at < code.size() && code[at] == '-';
        if (negative) ++at;
        const std::size_t first = at;
        while (at < code.size() && code[at] >= '0' && code[at] <= '9' && at - first < 7) values[i] = values[i] * 10 + (code[at++] - '0');
        if (at == first) return false;
        if (negative) values[i] = -values[i];
        if (i < 4) {
            if (at >= code.size() || code[at] != ',') return false;
            ++at;
        }
    }
    if (at != code.size() || values[4] <= 0) return false;
    rect = Rect{static_cast<int>(values[0]), static_cast<int>(values[1]), static_cast<int>(values[2]), static_cast<int>(values[3])};
    view_width = static_cast<int>(values[4]);
    return true;
}

// The part of `rect` (page pixels) inside a picture of width x height that has `scale` picture pixels per page
// pixel. All zero when nothing of it is inside.
inline Rect crop(const Rect& rect, double scale, int width, int height) {
    if (!(scale > 0.0) || !std::isfinite(scale) || rect.w <= 0 || rect.h <= 0 || width <= 0 || height <= 0) return {};
    const auto at = [scale](double page, int limit) {
        return static_cast<int>(std::lround(std::clamp(page * scale, 0.0, static_cast<double>(limit))));
    };
    const int left = at(rect.x, width), top = at(rect.y, height);
    const int right = at(static_cast<double>(rect.x) + rect.w, width), bottom = at(static_cast<double>(rect.y) + rect.h, height);
    if (right <= left || bottom <= top) return {};
    return Rect{left, top, right - left, bottom - top};
}

}  // namespace horeyeus::video_tools
