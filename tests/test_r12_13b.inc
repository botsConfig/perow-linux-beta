// The icons of the visual refresh: each is in the shared icon set and in the pages, made of the allowed commands and
// inside the 24x24 grid. Included by tests/test_unit_3.cpp; kRunOrder in tests/test_suite.cpp says when it runs.

static int run_r12_13b_tests() {
    // Takes every point of a path, the control points of curves and arcs too.
    struct Bounds {
        bool inside = true;
        void pt(double x, double y) { if (x < 0 || x > 24 || y < 0 || y > 24) inside = false; }
        void move_to(double x, double y) { pt(x, y); }
        void line_to(double x, double y) { pt(x, y); }
        void curve_to(double a, double b, double c, double d, double e, double f) { pt(a, b); pt(c, d); pt(e, f); }
        void close() {}
    };
    for (const char* name : {"moon", "sun", "chevron-down", "chevron-up", "chevron-right", "minus", "layers", "devices", "warning",
                             "pen", "marker", "text", "comment", "part", "frame", "arrow-up-right", "cover", "undo"}) {
        const std::string what = std::string("13b: icon ") + name;
        const auto* def = horeyeus::gtk_icons::find(name);
        CHECK(def != nullptr, what + " is in the icon set");
        if (!def) continue;
        const std::string d = def->d;
        CHECK(d.find_first_not_of("MLHVCAZ0123456789. ") == std::string::npos, what + " uses only M L H V C A Z");
        Bounds bounds;
        CHECK(horeyeus::gtk_icons::parse_path(def->d, bounds) && bounds.inside, what + " is read and stays inside 0 to 24");
        const std::string svg = horeyeus::page_icon(name);
        CHECK(svg.find("<path d=\"" + d + "\"/>") != std::string::npos, what + " is in the pages");
        CHECK((svg.find("fill=\"currentColor\"") != std::string::npos) == (std::string(name) == "cover"),
              what + " is filled in the pages only if it is the cover");
    }
    return 0;
}
