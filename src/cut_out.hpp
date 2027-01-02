#pragma once
// "Screenshot of a part" (by roman a. s. arco): the chosen rectangle and its 8 handles, dragging, the keyboard, the
// smallest sizes, the scale from window to picture, the place of the small bar and of the size label, the marks with
// undo, and the file name. Pure: no GTK, nothing is drawn, copied or saved here.
//
// All positions are whole window pixels with 0,0 at the upper left corner of the page view. to_picture*() turn them into
// pixels of the snapshot.

#include "port_common.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <optional>
#include <string>
#include <vector>

namespace horeyeus::cutout {

inline constexpr int kMinPart = 8;           // smallest part, both ways
inline constexpr int kMinMark = 4;           // smallest mark
inline constexpr int kStep = 10;             // one arrow key
inline constexpr int kFineStep = 1;          // with Ctrl
inline constexpr int kDragStart = 4;         // a pointer that stays closer than this to its press was a click
inline constexpr int kHandleSize = 10;       // drawn square
inline constexpr int kHandleTarget = 24;     // square that takes the pointer
inline constexpr int kCornersOnlyBelow = 48; // a smaller part shows the 4 corners only
inline constexpr int kGap = 8;               // bar and label to the part, bar to the window edge
inline constexpr int kWordsFromWidth = 560;  // page width from which the tools have a word

struct Point {
    int x = 0, y = 0;
};

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    int right() const { return x + w; }
    int bottom() const { return y + h; }
    bool contains(int px, int py) const { return px >= x && px < right() && py >= y && py < bottom(); }
    bool operator==(const Rect& o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
    bool operator!=(const Rect& o) const { return !(*this == o); }
};

enum class Hit { Outside, Inside, N, NE, E, SE, S, SW, W, NW };
enum class Tool { None, Frame, Arrow, Cover };

inline constexpr Hit kHandles[8] = {Hit::NW, Hit::N, Hit::NE, Hit::E, Hit::SE, Hit::S, Hit::SW, Hit::W};

// A frame or a cover: x1,y1 is the upper left and x2,y2 the lower right corner. An arrow: x1,y1 is the tail, x2,y2 the
// tip, in any direction. Marks belong to the page: moving the part leaves them where they are.
struct Mark {
    Tool tool = Tool::Frame;
    int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
    Rect box() const { return {(std::min)(x1, x2), (std::min)(y1, y2), std::abs(x2 - x1), std::abs(y2 - y1)}; }
};

// ==================== GEOMETRY ====================
// v inside [lo, hi]; lo when there is no room at all.
inline int limit(int v, int lo, int hi) { return (std::max)(lo, (std::min)(v, hi)); }

// One axis of a part or mark pulled from `fixed` to `moving`: stays in [0, view], is at least `smallest` long and
// grows towards the side the pointer is on. Crossing `fixed` turns it round.
inline void span(int fixed, int moving, int smallest, int view, int& start, int& length) {
    view = (std::max)(view, 1);
    smallest = (std::min)(smallest, view);
    fixed = limit(fixed, 0, view);
    moving = limit(moving, 0, view);
    length = (std::max)(std::abs(moving - fixed), smallest);
    start = limit(moving >= fixed ? fixed : fixed - length, 0, view - length);
}

// The part between two corners.
inline Rect dragged(Point from, Point to, int view_w, int view_h, int smallest = kMinPart) {
    Rect r;
    span(from.x, to.x, smallest, view_w, r.x, r.w);
    span(from.y, to.y, smallest, view_h, r.y, r.h);
    return r;
}

// The middle half of the page: where the keyboard starts.
inline Rect start_part(int view_w, int view_h) {
    view_w = (std::max)(view_w, 1);
    view_h = (std::max)(view_h, 1);
    Rect r;
    r.w = limit(view_w / 2, (std::min)(kMinPart, view_w), view_w);
    r.h = limit(view_h / 2, (std::min)(kMinPart, view_h), view_h);
    r.x = (view_w - r.w) / 2;
    r.y = (view_h - r.h) / 2;
    return r;
}

inline Rect moved(Rect r, int dx, int dy, int view_w, int view_h) {
    r.x = limit(r.x + dx, 0, view_w - r.w);
    r.y = limit(r.y + dy, 0, view_h - r.h);
    return r;
}

inline bool handle_west(Hit h) { return h == Hit::W || h == Hit::NW || h == Hit::SW; }
inline bool handle_east(Hit h) { return h == Hit::E || h == Hit::NE || h == Hit::SE; }
inline bool handle_north(Hit h) { return h == Hit::N || h == Hit::NW || h == Hit::NE; }
inline bool handle_south(Hit h) { return h == Hit::S || h == Hit::SW || h == Hit::SE; }
inline bool is_handle(Hit h) { return h != Hit::Outside && h != Hit::Inside; }
inline bool is_corner(Hit h) { return h == Hit::NW || h == Hit::NE || h == Hit::SE || h == Hit::SW; }

// The part `was` after its handle went dx,dy from where it was pressed. The opposite edge or corner stays; pulled past
// it, the part turns round. An edge handle changes one axis only.
inline Rect resized(const Rect& was, Hit handle, int dx, int dy, int view_w, int view_h) {
    Rect r = was;
    if (handle_west(handle)) span(was.right(), was.x + dx, kMinPart, view_w, r.x, r.w);
    else if (handle_east(handle)) span(was.x, was.right() + dx, kMinPart, view_w, r.x, r.w);
    if (handle_north(handle)) span(was.bottom(), was.y + dy, kMinPart, view_h, r.y, r.h);
    else if (handle_south(handle)) span(was.y, was.bottom() + dy, kMinPart, view_h, r.y, r.h);
    return r;
}

// Arrow keys: the right and the lower edge move, the upper left corner stays. Both stop at the window edge.
inline Rect key_sized(Rect r, int dw, int dh, int view_w, int view_h) {
    r.w = limit(r.w + dw, kMinPart, view_w - r.x);
    r.h = limit(r.h + dh, kMinPart, view_h - r.y);
    return r;
}

// ==================== HANDLES ====================
// Centre of a handle.
inline Point handle_point(const Rect& r, Hit h) {
    return {handle_west(h) ? r.x : handle_east(h) ? r.right() : r.x + r.w / 2,
            handle_north(h) ? r.y : handle_south(h) ? r.bottom() : r.y + r.h / 2};
}

inline bool handle_shown(const Rect& r, Hit h) {
    return is_handle(h) && (is_corner(h) || (r.w >= kCornersOnlyBelow && r.h >= kCornersOnlyBelow));
}

// What is under the pointer. The middle half of a small part always moves it, so the targets of its handles (which
// are larger than the part) never take the whole of it; of two targets the nearer centre wins.
inline Hit hit_test(const Rect& r, int px, int py) {
    const int reach = kHandleTarget / 2;
    const int in_x = (std::min)(reach, r.w / 4), in_y = (std::min)(reach, r.h / 4);
    if (px >= r.x + in_x && px < r.right() - in_x && py >= r.y + in_y && py < r.bottom() - in_y) return Hit::Inside;
    Hit best = Hit::Outside;
    long long best_distance = 0;
    for (Hit h : kHandles) {
        if (!handle_shown(r, h)) continue;
        const Point c = handle_point(r, h);
        const long long dx = px - c.x, dy = py - c.y;
        if (std::llabs(dx) > reach || std::llabs(dy) > reach) continue;
        const long long d = dx * dx + dy * dy;
        if (best == Hit::Outside || d < best_distance) {
            best = h;
            best_distance = d;
        }
    }
    if (best != Hit::Outside) return best;
    return r.contains(px, py) ? Hit::Inside : Hit::Outside;
}

// CSS name of the pointer shape.
inline const char* cursor_name(Hit h, Tool tool) {
    switch (h) {
        case Hit::N: return "n-resize";
        case Hit::NE: return "ne-resize";
        case Hit::E: return "e-resize";
        case Hit::SE: return "se-resize";
        case Hit::S: return "s-resize";
        case Hit::SW: return "sw-resize";
        case Hit::W: return "w-resize";
        case Hit::NW: return "nw-resize";
        case Hit::Inside: return tool == Tool::None ? "move" : "crosshair";
        case Hit::Outside: break;
    }
    return "crosshair";
}

// ==================== WINDOW TO PICTURE ====================
// Picture pixels per window pixel, read from the two real sizes (1, 1.25, 2, ...).
struct Scale {
    double x = 1.0, y = 1.0;
};

inline Scale scale_of(int view_w, int view_h, int picture_w, int picture_h) {
    Scale s;
    if (view_w > 0 && picture_w > 0) s.x = static_cast<double>(picture_w) / view_w;
    if (view_h > 0 && picture_h > 0) s.y = static_cast<double>(picture_h) / view_h;
    return s;
}

inline Point to_picture(Point p, const Scale& s) {
    return {static_cast<int>(std::lround(p.x * s.x)), static_cast<int>(std::lround(p.y * s.y))};
}

// The part in picture pixels, never outside the picture. Its w and h are the size that is shown and saved.
inline Rect to_picture(const Rect& r, const Scale& s, int picture_w, int picture_h) {
    const Point a = to_picture(Point{r.x, r.y}, s), b = to_picture(Point{r.right(), r.bottom()}, s);
    Rect out;
    out.x = limit(a.x, 0, picture_w - 1);
    out.y = limit(a.y, 0, picture_h - 1);
    out.w = limit(b.x, out.x + 1, picture_w) - out.x;
    out.h = limit(b.y, out.y + 1, picture_h) - out.y;
    return out;
}

// For "Cover": whole picture pixels, rounded outwards, so that nothing shows through at a scale like 1.25.
inline Rect to_picture_cover(const Rect& r, const Scale& s, int picture_w, int picture_h) {
    const double slack = 1e-6;  // 8 * 1.25 must stay 10
    Rect out;
    out.x = limit(static_cast<int>(std::floor(r.x * s.x + slack)), 0, picture_w);
    out.y = limit(static_cast<int>(std::floor(r.y * s.y + slack)), 0, picture_h);
    out.w = limit(static_cast<int>(std::ceil(r.right() * s.x - slack)), out.x, picture_w) - out.x;
    out.h = limit(static_cast<int>(std::ceil(r.bottom() * s.y - slack)), out.y, picture_h) - out.y;
    return out;
}

// ==================== BAR AND LABEL ====================
// Upper left corner of the bar: under the part at its right edge, else above it, else inside at the bottom; always
// kGap from the window edge (a bar wider than the window starts at the left one).
inline Point bar_place(const Rect& part, int bar_w, int bar_h, int view_w, int view_h) {
    Point p;
    p.x = part.right() - bar_w;
    p.y = part.bottom() + kGap;
    if (p.y + bar_h > view_h - kGap) p.y = part.y - kGap - bar_h;
    if (p.y < kGap) p.y = part.bottom() - kGap - bar_h;
    p.x = limit(p.x, kGap, view_w - kGap - bar_w);
    p.y = limit(p.y, kGap, view_h - kGap - bar_h);
    return p;
}

// Upper left corner of the size label: kGap above the part's upper left corner, inside the part if there is no room.
inline Point label_place(const Rect& part, int label_w, int label_h, int view_w, int view_h) {
    Point p{part.x, part.y - kGap - label_h};
    if (p.y < 0) p = {part.x + kGap, part.y + kGap};
    p.x = limit(p.x, 0, view_w - label_w);
    p.y = limit(p.y, 0, view_h - label_h);
    return p;
}

// Do Mark, Arrow and Cover show their word? `bar_w_with_words` is the measured width of the bar with them.
inline bool tool_words(int view_w, int bar_w_with_words) {
    return view_w >= kWordsFromWidth && bar_w_with_words <= view_w - 2 * kGap;
}

// ==================== THE MODE ====================
enum class Enter { Nothing, MarkSet, Copy };

class Session {
public:
    Session(int view_w, int view_h)
        : view_w_((std::max)(view_w, 1)), view_h_((std::max)(view_h, 1)), part_(start_part(view_w, view_h)) {}

    const Rect& part() const { return part_; }
    // False until the first drag, click, key or tool: the hint line shows that long.
    bool chosen() const { return chosen_; }
    Tool tool() const { return tool_; }
    const std::vector<Mark>& marks() const { return marks_; }
    // The mark being drawn or moved by keys, not in marks() yet; draw it after them.
    const std::optional<Mark>& draft() const { return draft_; }
    bool dragging() const { return drag_ != Drag::None; }

    // The pointer. The main button only.
    void press(int x, int y) {
        if (dragging()) return;
        const Point p = inside_view(x, y);
        draft_.reset();
        press_ = p;
        was_ = part_;
        far_ = false;
        const Hit hit = chosen_ ? hit_test(part_, p.x, p.y) : Hit::Outside;
        handle_ = hit;
        if (is_handle(hit)) drag_ = Drag::Size;
        else if (hit == Hit::Inside) drag_ = tool_ == Tool::None ? Drag::Move : Drag::Draw;
        else drag_ = Drag::New;
        chosen_ = true;
    }

    void motion(int x, int y) {
        if (!dragging()) return;
        const Point p = inside_view(x, y);
        const int dx = p.x - press_.x, dy = p.y - press_.y;
        if (std::abs(dx) >= kDragStart || std::abs(dy) >= kDragStart) far_ = true;
        switch (drag_) {
            case Drag::New:
                if (far_) part_ = dragged(press_, p, view_w_, view_h_);
                break;
            case Drag::Move: part_ = moved(was_, dx, dy, view_w_, view_h_); break;
            case Drag::Size: part_ = resized(was_, handle_, dx, dy, view_w_, view_h_); break;
            case Drag::Draw: draft_ = drawn(press_, p); break;
            case Drag::None: break;
        }
    }

    void release(int x, int y) {
        if (!dragging()) return;
        motion(x, y);
        if (drag_ == Drag::New && !far_) part_ = {0, 0, view_w_, view_h_};  // a click: the whole visible page
        if (drag_ == Drag::Draw && draft_) {
            // A press that stayed put draws nothing.
            const Point p = inside_view(x, y);
            if (std::abs(p.x - press_.x) >= kMinMark || std::abs(p.y - press_.y) >= kMinMark) marks_.push_back(*draft_);
            draft_.reset();
        }
        drag_ = Drag::None;
    }

    // What the pointer is over, for cursor_name(); during a drag, what it holds (a handle pulled across changes side).
    Hit hover(int x, int y) const {
        if (drag_ == Drag::Move) return Hit::Inside;
        if (drag_ == Drag::Size) return held_handle(inside_view(x, y));
        if (drag_ != Drag::None) return Hit::Outside;  // drawing: the cross
        return chosen_ ? hit_test(part_, x, y) : Hit::Outside;
    }

    // A tool button or its key. The chosen tool again: back to moving the part. From the keyboard a mark is offered in
    // the middle third of the part, so that it can be placed without a pointer.
    void set_tool(Tool tool, bool by_keyboard) {
        if (dragging()) return;
        tool_ = tool == tool_ ? Tool::None : tool;
        chosen_ = true;
        draft_.reset();
        if (by_keyboard && tool_ != Tool::None) draft_ = offered();
    }

    // dx, dy: -1, 0 or 1. Without a tool the part, with a tool the offered mark; Shift changes the size (of an arrow:
    // moves its tip).
    void arrow_key(int dx, int dy, bool shift, bool ctrl) {
        if (dragging()) return;
        const int step = ctrl ? kFineStep : kStep;
        dx *= step;
        dy *= step;
        chosen_ = true;
        if (tool_ == Tool::None) {
            part_ = shift ? key_sized(part_, dx, dy, view_w_, view_h_) : moved(part_, dx, dy, view_w_, view_h_);
            return;
        }
        if (!draft_) draft_ = offered();
        Mark m = *draft_;
        if (!shift) {
            const Rect box = m.box();
            const Rect to = moved(Rect{box.x - part_.x, box.y - part_.y, box.w, box.h}, dx, dy, part_.w, part_.h);
            const int sx = part_.x + to.x - box.x, sy = part_.y + to.y - box.y;
            m.x1 += sx;
            m.x2 += sx;
            m.y1 += sy;
            m.y2 += sy;
        } else if (m.tool == Tool::Arrow) {
            m.x2 = limit(m.x2 + dx, part_.x, part_.right());
            m.y2 = limit(m.y2 + dy, part_.y, part_.bottom());
            if (std::abs(m.x2 - m.x1) < kMinMark && std::abs(m.y2 - m.y1) < kMinMark) return;  // too short: stays
        } else {
            m.x2 = limit(m.x2 + dx, m.x1 + kMinMark, part_.right());
            m.y2 = limit(m.y2 + dy, m.y1 + kMinMark, part_.bottom());
        }
        draft_ = m;
    }

    // Enter: sets the offered mark if there is one, else the picture is to be copied.
    Enter enter() {
        if (dragging()) return Enter::Nothing;
        chosen_ = true;
        if (!draft_) return Enter::Copy;
        marks_.push_back(*draft_);
        draft_.reset();
        return Enter::MarkSet;
    }

    bool can_undo() const { return !marks_.empty(); }
    void undo() {
        if (!dragging() && !marks_.empty()) marks_.pop_back();
    }

private:
    enum class Drag { None, New, Move, Size, Draw };

    Point inside_view(int x, int y) const { return {limit(x, 0, view_w_), limit(y, 0, view_h_)}; }

    Mark drawn(Point from, Point to) const {
        if (tool_ == Tool::Arrow) return {tool_, from.x, from.y, to.x, to.y};
        const Rect r = dragged(from, to, view_w_, view_h_, kMinMark);
        return {tool_, r.x, r.y, r.right(), r.bottom()};
    }

    Mark offered() const {
        const int w = limit(part_.w / 3, kMinMark, part_.w), h = limit(part_.h / 3, kMinMark, part_.h);
        const int x = part_.x + (part_.w - w) / 2, y = part_.y + (part_.h - h) / 2;
        if (tool_ == Tool::Arrow) return {tool_, x, y + h, x + w, y};  // up and to the right, as its icon
        return {tool_, x, y, x + w, y + h};
    }

    Hit held_handle(Point p) const {
        const bool west = handle_west(handle_), east = handle_east(handle_);
        const bool north = handle_north(handle_), south = handle_south(handle_);
        // Which side of the edge that stays the pulled one is on now.
        const int x = (west ? was_.x : was_.right()) + p.x - press_.x;
        const int y = (north ? was_.y : was_.bottom()) + p.y - press_.y;
        const int h = west || east ? (x < (west ? was_.right() : was_.x) ? -1 : 1) : 0;
        const int v = north || south ? (y < (north ? was_.bottom() : was_.y) ? -1 : 1) : 0;
        if (v < 0) return h < 0 ? Hit::NW : h > 0 ? Hit::NE : Hit::N;
        if (v > 0) return h < 0 ? Hit::SW : h > 0 ? Hit::SE : Hit::S;
        return h < 0 ? Hit::W : Hit::E;
    }

    int view_w_, view_h_;
    Rect part_, was_;
    bool chosen_ = false, far_ = false;
    Tool tool_ = Tool::None;
    Drag drag_ = Drag::None;
    Hit handle_ = Hit::Outside;
    Point press_;
    std::vector<Mark> marks_;
    std::optional<Mark> draft_;
};

// ==================== PAGES THAT REFUSE ====================
enum class Refusal { None, Secret, Loading };

// Pages with passwords or passkeys and Driftline tabs are never written to a picture, loaded or not; another page has to
// be loaded first.
inline Refusal refusal(const std::string& page_url, bool driftline_tab, bool loading) {
    if (driftline_tab || page_url.rfind("goudp://", 0) == 0 || port::screenshot_blocked_for(page_url)) return Refusal::Secret;
    return loading ? Refusal::Loading : Refusal::None;
}

// ==================== FILE NAME ====================
// The name of today's screenshots. Isolated and Tor tabs get no site name: the file says "page".
inline std::string file_name(const std::string& page_url, bool private_tab, const std::tm& when) {
    return port::screenshot_file_name(private_tab ? std::string() : page_url, when);
}

}  // namespace horeyeus::cutout
