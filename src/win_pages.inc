// ==================== WINDOWS PAGES: MEMBERS ====================
// Included by browser_ui_windows.cpp INSIDE `struct BrowserApp::Impl`. The pure helpers are in win_pages.hpp.

    bool wp_home_private = true;  // the start page being built stands in a private tab: no saved titles for it

    void wp_start() {
        // The start page's date, to-do list, new articles and reading list. Saved titles are not read for a private tab.
        home_day::source() = [this]() {
            home_day::Day day;
            day.data_root = UserConfig::data_root_dir();
            day.is_private = wp_home_private;
            if (day.is_private) return day;
            const std::vector<feeds::Feed> followed = feeds::feeds(day.data_root);
            day.follows = !followed.empty();
            for (const feeds::Feed& f : followed)  // the last load that worked: a failed one keeps the old articles
                if (f.error.empty()) day.loaded = (std::max)(day.loaded, f.tried);
            if (day.follows) day.articles = home_day::newest(day.data_root, 5);
            std::vector<const ReadingItem*> unread;  // the list is newest first; the card shows the 3 oldest
            for (auto it = reading.items().rbegin(); it != reading.items().rend(); ++it)
                if (!it->read) unread.push_back(&*it);
            std::stable_sort(unread.begin(), unread.end(), [](const ReadingItem* a, const ReadingItem* b) { return a->added < b->added; });
            if (unread.size() > 3) unread.resize(3);
            for (const ReadingItem* item : unread)
                day.read.push_back({item->url, reading_page::shown_title(*item), reading_minutes(item->words)});
            return day;
        };
    }
    void wp_stop() { home_day::source() = nullptr; }

    // A message of a built-in page that this part handles. True = used up.
    bool wp_message(WinTab* tab, const std::string& msg) {
        const std::string& page = tab->url;
        auto on = [&page](const char* prefix) { return page.rfind(prefix, 0) == 0; };
        auto starts = [&msg](const char* p) { return msg.rfind(p, 0) == 0; };
        // The start page's to-do list and articles (home_day.hpp). The answer holds the list: only for the start page.
        if ((starts("todo-") || starts("home-article-")) && on("perow://home")) {
            const home_day::Answer answer = home_day::handle(UserConfig::data_root_dir(), msg, std::time(nullptr));
            if (!answer.script.empty()) p3_run(tab, winpages::only_builtin(answer.script));
            return true;
        }
        return false;
    }
