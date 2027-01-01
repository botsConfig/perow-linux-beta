#pragma once
// What is playing (by roman a. s. arco): the page scripts, the rules of the list and the texts of its rows. The scripts
// run in the script world of the video tools. Nothing here depends on a toolkit, and nothing is stored.

#include "page_question.hpp"
#include "passkeys.hpp"
#include "playing_api.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace horeyeus::playing {

inline constexpr std::int64_t kListAfter = 2000;      // milliseconds of sound before a tab is listed
inline constexpr std::int64_t kGoneAfter = 5000;      // an ended or removed piece leaves the list
inline constexpr std::size_t kMaxText = 200;          // characters of a title, artist or website
inline constexpr std::size_t kMaxAnswer = 64 * 1024;  // bytes of what a page hands back

// ==================== PAGE SCRIPTS ====================
// Each script is one expression with a string as its value.
namespace detail {

// Media of the page, of open shadow roots and of frames of the same site, and how much each one counts:
// 6 heard now, 5 paused here, 4 paused with sound, 3 playing muted, 2 paused muted, 1 ended, 0 never played.
inline const char* kFind = R"JS(
var W = window;
var all = [], cross = false;
function walk(root) {
  var nodes = root.querySelectorAll('*');
  for (var i = 0; i < nodes.length; i++) {
    var n = nodes[i];
    if (n.shadowRoot) walk(n.shadowRoot);
    if (n.localName === 'video' || n.localName === 'audio') all.push(n);
    else if (n.localName === 'iframe' || n.localName === 'frame') {
      var inner = null;
      try { inner = n.contentDocument; } catch (e) {}
      if (inner) walk(inner); else cross = true;
    }
  }
}
walk(document);
function playing(m) { return !m.paused && !m.ended; }
function rank(m) {
  var audible = !m.muted && m.volume > 0;
  if (playing(m)) return audible ? 6 : 3;
  if (!m.ended && !(m.currentTime > 0) && !(m.played && m.played.length)) return 0;
  if (m.ended) return 1;
  if (!audible) return 2;
  return (W.__perowPaused || []).indexOf(m) >= 0 ? 5 : 4;
}
function area(m) {
  if (m.localName !== 'video') return 0;
  var r = m.getBoundingClientRect();
  return r.width * r.height;
}
var pick = null, score = 0, size = -1;
all.forEach(function (m) {
  var s = rank(m), a = area(m);
  if (s > 0 && (s > score || (s === score && a > size))) { pick = m; score = s; size = a; }
});
)JS";

inline const char* kInfo = R"JS(
// Muted pictures beside a frame of another website: the sound is the frame's.
if (cross && (score === 2 || score === 3)) pick = null;
if (pick && score >= 4) W.__perowSeen = true;
var view = pick && pick.ownerDocument.defaultView;
function meta(w) { try { return w.navigator.mediaSession.metadata; } catch (e) { return null; } }
var data = (view && meta(view)) || meta(W);
function text(v) { return typeof v === 'string' ? v.slice(0, 500) : ''; }
var video = false;
if (pick && view && pick.localName === 'video' && pick.videoWidth > 0) {
  var r = pick.getBoundingClientRect();
  video = r.width >= 200 && r.height >= 112 && view.getComputedStyle(pick).visibility !== 'hidden';
}
return JSON.stringify({
  ok: !!pick, video: video, paused: !!pick && (pick.paused || pick.ended), ended: !!pick && pick.ended,
  foreign: !pick && cross && !W.__perowSeen,
  filled: !!W.__perowVideo,
  title: text(data && data.title), artist: text(data && data.artist)
});
)JS";

// Pauses everything that plays and remembers it, so that Play continues just that.
inline const char* kPause = R"JS(
var now = all.filter(playing);
if (now.length) W.__perowPaused = now;
now.forEach(function (m) { m.pause(); });
return now.length ? 'ok' : 'none';
)JS";

inline const char* kPlay = R"JS(
var back = (W.__perowPaused || []).filter(function (m) { return m.isConnected && m.paused; });
if (!back.length && !all.some(playing) && pick) back = [pick];
W.__perowPaused = null;
back.forEach(function (m) {
  try { var p = m.play(); if (p && p.catch) p.catch(function () {}); } catch (e) {}
});
return back.length ? 'ok' : 'none';
)JS";

inline std::string wrap(const char* body) { return std::string("(function () {\n'use strict';") + kFind + body + "})()"; }

}  // namespace detail

inline std::string info_script() { return detail::wrap(detail::kInfo); }
inline std::string play_script(bool play) { return detail::wrap(play ? detail::kPlay : detail::kPause); }

// ==================== CHECKS ON WHAT THE SCRIPT HANDS BACK ====================
// A title or name of a website: one line, without control and direction characters, at most kMaxText characters.
inline std::string clean_text(const std::string& text) { return page_question::clean(text, false, true, kMaxText); }

inline Info parse_info(const std::string& json) {
    Info out;
    passkeys::Json j;
    if (json.size() > kMaxAnswer || !passkeys::json_parse(json, j, 4) || !j.is_object()) return out;
    out.ok = j.get_bool("ok");
    out.video = out.ok && j.get_bool("video");
    out.paused = out.ok && j.get_bool("paused");
    out.ended = out.ok && j.get_bool("ended");
    out.foreign = j.get_bool("foreign");
    out.unfilled = j.find("filled") && !j.get_bool("filled");  // only an answer that says so
    out.title = clean_text(j.get_string("title"));
    out.artist = clean_text(j.get_string("artist"));
    return out;
}

// ==================== RULES ====================
// Whether a tab has a row. `since.heard` says that it had one before; `since.silent` is 0 while sound is heard.
// A paused piece stays, and so does a frame of another website (nothing tells whether it ended); an ended or removed
// piece stays kGoneAfter. The caller starts a fresh Since when the page is left.
inline bool listed(const Since& since, const Info& info, std::int64_t now) {
    if (!since.heard) {
        if (since.started <= 0 || (since.silent ? since.silent : now) - since.started < kListAfter) return false;
    }
    if (!since.silent) return true;
    if (info.ok ? !info.ended : info.foreign) return true;
    return now - since.silent < kGoneAfter;
}

// Whether a tab with a row, or on its way to one, is asked again. Nothing is while it is paused or only a frame of
// another website is left, the list is closed and what followed the sound is known (kGoneAfter): the next sound starts
// it again. The view in the corner is the caller's business.
inline bool ask_again(const Since& since, const Info& info, std::int64_t now, bool list_open) {
    if (!since.started && !since.heard) return false;
    if (list_open || !since.silent || now - since.silent < kGoneAfter) return true;
    return info.ok ? info.ended || !info.paused : !info.foreign;  // ended or removed: until its row is gone
}

// The picture of the box in the corner, by the page area and the window's width; 0 x 0 when the area is too small.
inline Size box_size(int area_w, int area_h, int window_w) {
    if (area_w < 500 || area_h < 350) return {};
    return window_w < 1000 ? Size{320, 180} : Size{400, 225};
}

// ==================== TEXTS OF A ROW ====================
inline const char* play_label(bool paused) { return paused ? "Play" : "Pause"; }
inline const char* play_icon(bool paused) { return paused ? "play" : "pause"; }
inline const char* mute_label(bool muted) { return muted ? "Unmute tab" : "Mute tab"; }
inline const char* mute_icon(bool muted) { return muted ? "volume-x" : "volume-2"; }
inline const char* corner_label(bool in_corner) { return in_corner ? "Back to the tab" : "Show in the corner"; }
inline std::string row_note(bool can_pause, const std::string& note) {
    return can_pause ? note : std::string("Only the page itself can pause this.");
}
// The name of an icon button of a row for a screen reader: "Pause: <title>".
inline std::string named(const std::string& action, const std::string& title) {
    return title.empty() ? action : action + ": " + title;
}

}  // namespace horeyeus::playing
