// "Screenshot of a part" (cut_out.hpp): dragging, the handles, the edges, the scale, the bar, the marks with undo, the
// keys and the file name. Included by tests/test_unit_4.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/cut_out.hpp"

static int run_r12_11a_tests() {
    namespace cut = horeyeus::cutout;
    using cut::Hit;
    using cut::Rect;
    using cut::Session;
    using cut::Tool;

    // ---- dragging in all four directions, a click, the smallest part, the edges ----
    {
        const int ways[4][4] = {{100, 100, 300, 200}, {300, 200, 100, 100}, {300, 100, 100, 200}, {100, 200, 300, 100}};
        for (const auto& w : ways) {
            Session s(1000, 600);
            CHECK(!s.chosen() && s.part() == (Rect{250, 150, 500, 300}), "r12-11a: the start is the middle half");
            s.press(w[0], w[1]);
            s.motion(w[2], w[3]);
            s.release(w[2], w[3]);
            CHECK(s.chosen() && !s.dragging() && s.part() == (Rect{100, 100, 200, 100}), "r12-11a: a drag in every direction");
        }
        Session click(1000, 600);
        click.press(400, 300);
        click.release(402, 301);
        CHECK(click.part() == (Rect{0, 0, 1000, 600}), "r12-11a: a click takes the whole visible page");

        CHECK(cut::dragged({100, 100}, {105, 102}, 1000, 600) == (Rect{100, 100, 8, 8}), "r12-11a: at least 8 x 8");
        CHECK(cut::dragged({1000, 600}, {995, 598}, 1000, 600) == (Rect{992, 592, 8, 8}), "r12-11a: 8 x 8 in the corner");
        CHECK(cut::dragged({998, 10}, {1000, 30}, 1000, 600) == (Rect{992, 10, 8, 20}), "r12-11a: 8 wide at the edge");
        CHECK(cut::dragged({100, 100}, {5000, -50}, 1000, 600) == (Rect{100, 0, 900, 100}), "r12-11a: limited to the page");
        CHECK(cut::dragged({1, 1}, {2, 2}, 5, 3) == (Rect{0, 0, 5, 3}), "r12-11a: a page smaller than the smallest part");
    }

    // ---- handles, also pulled across ----
    {
        const Rect was{100, 100, 200, 100};
        CHECK(cut::resized(was, Hit::SE, -400, -300, 1000, 600) == (Rect{0, 0, 100, 100}), "r12-11a: lower right pulled across");
        CHECK(cut::resized(was, Hit::NW, 300, 150, 1000, 600) == (Rect{300, 200, 100, 50}), "r12-11a: upper left pulled across");
        CHECK(cut::resized(was, Hit::NE, -250, 150, 1000, 600) == (Rect{50, 200, 50, 50}), "r12-11a: upper right pulled across");
        CHECK(cut::resized(was, Hit::SW, 250, -150, 1000, 600) == (Rect{300, 50, 50, 50}), "r12-11a: lower left pulled across");
        CHECK(cut::resized(was, Hit::E, -250, 77, 1000, 600) == (Rect{50, 100, 50, 100}), "r12-11a: a side handle, one axis");
        CHECK(cut::resized(was, Hit::N, 77, 130, 1000, 600) == (Rect{100, 200, 200, 30}), "r12-11a: the upper handle pulled across");
        CHECK(cut::resized(was, Hit::E, -200, 0, 1000, 600) == (Rect{100, 100, 8, 100}), "r12-11a: onto the other side is 8 wide");
        CHECK(cut::resized(was, Hit::SE, 5000, 5000, 1000, 600) == (Rect{100, 100, 900, 500}), "r12-11a: handle stops at the edge");

        Session s(1000, 600);
        s.press(100, 100);
        s.release(300, 200);
        s.press(305, 204);
        s.release(315, 214);
        CHECK(s.part() == (Rect{100, 100, 210, 110}), "r12-11a: a handle does not jump to the pointer");
        s.press(310, 210);
        s.motion(50, 60);
        CHECK(s.part() == (Rect{50, 60, 50, 40}) && s.hover(50, 60) == Hit::NW, "r12-11a: the held handle changes side");
        s.release(50, 60);

        s.press(75, 80);
        s.motion(85, 90);
        CHECK(s.part() == (Rect{60, 70, 50, 40}) && s.hover(85, 90) == Hit::Inside, "r12-11a: dragging inside moves");
        s.release(5000, 5000);
        CHECK(s.part() == (Rect{950, 560, 50, 40}), "r12-11a: moving stops at the lower right");
        s.press(975, 580);
        s.release(-100, -100);
        CHECK(s.part() == (Rect{0, 0, 50, 40}), "r12-11a: moving stops at the upper left");
    }

    // ---- what is under the pointer ----
    {
        const Rect big{100, 100, 200, 100};
        CHECK(cut::hit_test(big, 100, 100) == Hit::NW && cut::hit_test(big, 200, 100) == Hit::N &&
                  cut::hit_test(big, 300, 100) == Hit::NE && cut::hit_test(big, 300, 150) == Hit::E &&
                  cut::hit_test(big, 300, 200) == Hit::SE && cut::hit_test(big, 200, 200) == Hit::S &&
                  cut::hit_test(big, 100, 200) == Hit::SW && cut::hit_test(big, 100, 150) == Hit::W,
              "r12-11a: eight handles");
        CHECK(cut::hit_test(big, 200, 150) == Hit::Inside && cut::hit_test(big, 150, 105) == Hit::Inside &&
                  cut::hit_test(big, 50, 50) == Hit::Outside && cut::hit_test(big, 88, 88) == Hit::NW &&
                  cut::hit_test(big, 87, 100) == Hit::Outside,
              "r12-11a: inside, outside and the 24 px target");
        const Rect little{100, 100, 40, 40};
        CHECK(cut::hit_test(little, 120, 100) == Hit::Inside && !cut::handle_shown(little, Hit::N) &&
                  cut::handle_shown(little, Hit::NW) && cut::handle_shown(Rect{0, 0, 48, 48}, Hit::N) &&
                  !cut::handle_shown(Rect{0, 0, 47, 100}, Hit::N),
              "r12-11a: below 48 px the corners only");
        const Rect tiny{100, 100, 8, 8};
        CHECK(cut::hit_test(tiny, 104, 104) == Hit::Inside && cut::hit_test(tiny, 100, 100) == Hit::NW &&
                  cut::hit_test(tiny, 108, 108) == Hit::SE,
              "r12-11a: the smallest part can still be moved and sized");
        CHECK(std::string(cut::cursor_name(Hit::Inside, Tool::None)) == "move" &&
                  std::string(cut::cursor_name(Hit::Inside, Tool::Cover)) == "crosshair" &&
                  std::string(cut::cursor_name(Hit::Outside, Tool::None)) == "crosshair" &&
                  std::string(cut::cursor_name(Hit::SE, Tool::Frame)) == "se-resize",
              "r12-11a: pointer shapes");
    }

    // ---- keys move and size the part ----
    {
        Session s(1000, 600);
        s.arrow_key(1, 0, false, false);
        CHECK(s.part() == (Rect{260, 150, 500, 300}) && s.chosen(), "r12-11a: an arrow key moves 10 px");
        s.arrow_key(1, 0, false, true);
        s.arrow_key(0, -1, false, false);
        CHECK(s.part() == (Rect{261, 140, 500, 300}), "r12-11a: 1 px with Ctrl");
        s.arrow_key(1, 0, true, false);
        s.arrow_key(0, 1, true, true);
        CHECK(s.part() == (Rect{261, 140, 510, 301}), "r12-11a: Shift changes the size");
        for (int i = 0; i < 100; ++i) s.arrow_key(1, 0, false, false);
        s.arrow_key(1, 0, true, false);
        CHECK(s.part() == (Rect{490, 140, 510, 301}), "r12-11a: keys stop at the edge");
        for (int i = 0; i < 100; ++i) s.arrow_key(-1, 0, true, false);
        CHECK(s.part().w == 8, "r12-11a: keys keep the smallest size");
        CHECK(s.enter() == cut::Enter::Copy, "r12-11a: Enter copies");
    }

    // ---- scale 1, 1.25 and 2 ----
    {
        const Rect part{100, 100, 200, 100};
        const cut::Scale one = cut::scale_of(1000, 600, 1000, 600), quarter = cut::scale_of(1000, 600, 1250, 750),
                         two = cut::scale_of(1000, 600, 2000, 1200);
        CHECK(cut::to_picture(part, one, 1000, 600) == part, "r12-11a: scale 1");
        CHECK(cut::to_picture(part, quarter, 1250, 750) == (Rect{125, 125, 250, 125}), "r12-11a: scale 1.25");
        CHECK(cut::to_picture(part, two, 2000, 1200) == (Rect{200, 200, 400, 200}), "r12-11a: scale 2 has twice the pixels");
        CHECK(cut::to_picture(cut::start_part(1000, 600), two, 2000, 1200) == (Rect{500, 300, 1000, 600}),
              "r12-11a: the start is half the picture");
        CHECK(cut::to_picture(Rect{0, 0, 801, 601}, cut::scale_of(801, 601, 1001, 751), 1001, 751) == (Rect{0, 0, 1001, 751}),
              "r12-11a: the whole page is the whole picture");
        CHECK(cut::to_picture(Rect{1, 1, 8, 8}, quarter, 1250, 750) == (Rect{1, 1, 10, 10}), "r12-11a: a part is rounded");
        CHECK(cut::to_picture_cover(Rect{1, 1, 8, 8}, quarter, 1250, 750) == (Rect{1, 1, 11, 11}),
              "r12-11a: a cover is rounded outwards");
        CHECK(cut::to_picture_cover(Rect{8, 8, 8, 8}, quarter, 1250, 750) == (Rect{10, 10, 10, 10}),
              "r12-11a: a cover on whole pixels stays");
    }

    // ---- the bar at every corner, the size label, the words ----
    {
        auto at = [](const Rect& part, int x, int y) {
            const cut::Point p = cut::bar_place(part, 300, 52, 1000, 600);
            return p.x == x && p.y == y;
        };
        CHECK(at({250, 150, 500, 300}, 450, 458), "r12-11a: bar under the right edge");
        CHECK(at({0, 0, 100, 80}, 8, 88), "r12-11a: bar, upper left corner");
        CHECK(at({900, 0, 100, 80}, 692, 88), "r12-11a: bar, upper right corner");
        CHECK(at({0, 520, 100, 80}, 8, 460), "r12-11a: bar above, lower left corner");
        CHECK(at({900, 520, 100, 80}, 692, 460), "r12-11a: bar above, lower right corner");
        CHECK(at({0, 0, 1000, 600}, 692, 540), "r12-11a: bar inside the whole page");
        CHECK(at({100, 20, 500, 560}, 300, 520), "r12-11a: bar inside a tall part");
        for (int x = 0; x <= 992; x += 62)
            for (int y = 0; y <= 592; y += 37) {
                const cut::Point p = cut::bar_place({x, y, (std::min)(300, 1000 - x), (std::min)(500, 600 - y)}, 300, 52, 1000, 600);
                CHECK(p.x >= 8 && p.y >= 8 && p.x + 300 <= 992 && p.y + 52 <= 592, "r12-11a: bar always inside the window");
            }
        CHECK(cut::bar_place({0, 0, 100, 100}, 300, 52, 200, 600).x == 8, "r12-11a: a bar wider than the window");
        const cut::Point above = cut::label_place({100, 100, 200, 100}, 90, 24, 1000, 600);
        const cut::Point inside = cut::label_place({100, 0, 200, 100}, 90, 24, 1000, 600);
        const cut::Point right = cut::label_place({990, 100, 8, 8}, 90, 24, 1000, 600);
        CHECK(above.x == 100 && above.y == 68 && inside.x == 108 && inside.y == 8 && right.x == 910, "r12-11a: size label");
        CHECK(cut::tool_words(900, 500) && !cut::tool_words(559, 100) && cut::tool_words(900, 884) && !cut::tool_words(900, 885),
              "r12-11a: words beside the tools");
    }

    // ---- marks with the pointer, undo ----
    {
        Session s(1000, 600);
        s.set_tool(Tool::Cover, false);
        CHECK(s.chosen() && !s.draft() && !s.can_undo(), "r12-11a: a tool chosen with the pointer offers nothing");
        s.press(300, 200);
        s.motion(400, 260);
        CHECK(s.draft() && s.draft()->box() == (Rect{300, 200, 100, 60}) && s.marks().empty(), "r12-11a: a mark in the making");
        s.release(400, 260);
        CHECK(!s.draft() && s.marks().size() == 1 && s.marks()[0].tool == Tool::Cover &&
                  s.part() == (Rect{250, 150, 500, 300}),
              "r12-11a: drawing leaves the part");
        s.press(500, 300);
        s.release(501, 302);
        CHECK(s.marks().size() == 1, "r12-11a: a click draws nothing");
        s.set_tool(Tool::Frame, false);
        s.press(500, 300);
        s.release(450, 301);
        CHECK(s.marks().size() == 2 && s.marks()[1].box() == (Rect{450, 300, 50, 4}), "r12-11a: a mark is at least 4 x 4");
        s.set_tool(Tool::Arrow, false);
        s.press(500, 300);
        s.release(300, 200);
        const cut::Mark a = s.marks()[2];
        CHECK(a.x1 == 500 && a.y1 == 300 && a.x2 == 300 && a.y2 == 200, "r12-11a: an arrow keeps its direction");
        s.press(750, 450);
        s.release(760, 460);
        CHECK(s.part() == (Rect{250, 150, 510, 310}) && s.marks().size() == 3, "r12-11a: handles work with a tool chosen");
        s.set_tool(Tool::Arrow, false);
        s.press(600, 300);
        s.release(620, 300);
        CHECK(s.tool() == Tool::None && s.part() == (Rect{270, 150, 510, 310}) && s.marks()[0].x1 == 300,
              "r12-11a: the tool again moves the part, the marks stay on the page");
        s.undo();
        CHECK(s.marks().size() == 2 && s.marks().back().tool == Tool::Frame, "r12-11a: undo takes the last mark");
        s.undo();
        s.undo();
        s.undo();
        CHECK(s.marks().empty() && !s.can_undo(), "r12-11a: undo down to nothing");
    }

    // ---- marks by keyboard ----
    {
        Session s(1000, 600);
        s.set_tool(Tool::Cover, true);
        CHECK(s.draft() && s.draft()->box() == (Rect{417, 250, 166, 100}), "r12-11a: a mark in the middle third is offered");
        s.arrow_key(1, 0, false, false);
        s.arrow_key(0, 1, false, true);
        s.arrow_key(1, 0, true, false);
        CHECK(s.draft()->box() == (Rect{427, 251, 176, 100}) && s.part() == (Rect{250, 150, 500, 300}),
              "r12-11a: keys move and size the mark, not the part");
        for (int i = 0; i < 60; ++i) {
            s.arrow_key(-1, 0, false, false);
            s.arrow_key(0, 1, false, false);
        }
        CHECK(s.draft()->box() == (Rect{250, 350, 176, 100}), "r12-11a: the mark stays in the part");
        for (int i = 0; i < 60; ++i) s.arrow_key(-1, 0, true, false);
        CHECK(s.draft()->box().w == 4, "r12-11a: the smallest mark by keys");
        CHECK(s.enter() == cut::Enter::MarkSet && s.marks().size() == 1 && !s.draft(), "r12-11a: Enter sets the mark");
        CHECK(s.enter() == cut::Enter::Copy, "r12-11a: then Enter copies");

        s.set_tool(Tool::Arrow, true);
        CHECK(s.draft()->x1 == 417 && s.draft()->y1 == 350 && s.draft()->x2 == 583 && s.draft()->y2 == 250,
              "r12-11a: the offered arrow");
        for (int i = 0; i < 10; ++i) s.arrow_key(0, 1, true, false);
        for (int i = 0; i < 16; ++i) s.arrow_key(-1, 0, true, false);
        for (int i = 0; i < 3; ++i) s.arrow_key(-1, 0, true, true);
        CHECK(s.draft()->x2 == 421 && s.draft()->y2 == 350, "r12-11a: an arrow is not made shorter than 4");
        s.set_tool(Tool::Arrow, true);
        CHECK(s.tool() == Tool::None && !s.draft(), "r12-11a: the tool again drops the offered mark");
        s.set_tool(Tool::Frame, false);
        s.arrow_key(1, 0, false, false);
        CHECK(s.draft() && s.draft()->x1 == 427, "r12-11a: an arrow key offers a mark too");
    }

    // ---- nothing happens beside a drag ----
    {
        Session s(1000, 600);
        s.set_tool(Tool::Cover, false);
        s.press(300, 200);
        s.motion(400, 300);
        s.arrow_key(1, 0, false, false);
        s.set_tool(Tool::Frame, false);
        CHECK(s.enter() == cut::Enter::Nothing && s.tool() == Tool::Cover, "r12-11a: keys wait while dragging");
    }

    // ---- the file name ----
    {
        std::tm t{};
        t.tm_year = 127;
        t.tm_mday = 2;
        t.tm_hour = 9;
        t.tm_min = 7;
        t.tm_sec = 3;
        CHECK(cut::file_name("https://secret.example.com/x", false, t) == "PEROW-secret.example.com-20270102-090703.png",
              "r12-11a: the name of today's screenshots");
        CHECK(cut::file_name("https://secret.example.com/x", true, t) == "PEROW-page-20270102-090703.png",
              "r12-11a: a private tab keeps the site out of the name");
    }
    return 0;
}
