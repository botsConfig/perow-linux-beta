// Tests of item n2_03a: the feed reader (feed_parse.hpp). Included by tests/test_suite.cpp after the CHECK macro.
// The sample files are in tests/data/feeds; all addresses in them are made up.
#include "../src/feeds_api.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace n2_03a {

static std::string sample(const char* name) {
    std::ifstream in(std::filesystem::path(__FILE__).parent_path() / "data" / "feeds" / name, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

static std::string times(const std::string& s, size_t n) {
    std::string out;
    out.reserve(s.size() * n);
    for (size_t i = 0; i < n; ++i) out += s;
    return out;
}

static std::string rss(const std::string& items) {
    return "<rss version=\"2.0\"><channel><title>T</title>" + items + "</channel></rss>";
}

}  // namespace n2_03a

static int run_n2_03a_tests() {
    namespace fd = horeyeus::feeds;
    using n2_03a::rss;
    using n2_03a::sample;
    using n2_03a::times;
    const std::string base = "https://example.org/feeds/rss.xml";

    // RSS 2.0
    {
        const fd::Parsed p = fd::parse(sample("rss20.xml"), base);
        CHECK(p.ok && p.entries.size() == 3, "n2_03a rss2: three entries");
        CHECK(p.title == "Example & News", "n2_03a rss2: channel title, not the image title");
        CHECK(p.site == "https://example.org/", "n2_03a rss2: site is the channel link, not atom:link or the logo");
        const fd::Entry& a = p.entries[0];
        CHECK(a.title == "Bread <b> butter", "n2_03a rss2: an escaped tag in a title stays text");
        CHECK(a.link == "https://example.org/posts/1", "n2_03a rss2: relative link against the feed address");
        CHECK(a.id == "post-1", "n2_03a rss2: guid is the id");
        CHECK(a.text == "First paragraph. Ampersand & sign < here", "n2_03a rss2: tags, scripts and images removed");
        CHECK(a.time == 1055217600, "n2_03a rss2: RFC 822 date");
        CHECK(!a.read, "n2_03a rss2: a new entry is unread");
        const fd::Entry& b = p.entries[1];
        CHECK(b.title == "Tom\xE2\x80\x99s <i>CDATA</i>", "n2_03a rss2: CDATA title");
        CHECK(b.link == "https://example.org/posts/2", "n2_03a rss2: a permalink guid serves as link");
        CHECK(b.text == "Only the full text here \xE2\x80\x94 ok", "n2_03a rss2: content:encoded when no description");
        CHECK(b.time == 1055305800, "n2_03a rss2: dc:date with an offset");
        const fd::Entry& c = p.entries[2];
        CHECK(c.link.empty(), "n2_03a rss2: javascript: link dropped");
        CHECK(c.time == 0, "n2_03a rss2: missing date is 0");
        CHECK(c.id.size() == 18 && c.id.compare(0, 2, "h:") == 0, "n2_03a rss2: missing id and link give a hash");
        CHECK(c.id == fd::parse(sample("rss20.xml"), base).entries[2].id, "n2_03a rss2: the made id is stable");
        CHECK(c.text == "Unescaped markup inside", "n2_03a rss2: unescaped markup in a description");
    }

    // Atom
    {
        const fd::Parsed p = fd::parse(sample("atom.xml"), "https://elsewhere.example/atom.xml");
        CHECK(p.ok && p.entries.size() == 2, "n2_03a atom: two entries");
        CHECK(p.title == "A <Blog>", "n2_03a atom: feed title");
        CHECK(p.site == "https://blog.example/home", "n2_03a atom: site resolved with xml:base, self skipped");
        const fd::Entry& a = p.entries[0];
        CHECK(a.title == "Caf\xC3\xA9 <open> now", "n2_03a atom: html title without its tags");
        CHECK(a.id == "urn:uuid:1", "n2_03a atom: the entry's id, not the one of <source>");
        CHECK(a.link == "https://blog.example/base/2024/one", "n2_03a atom: alternate html link, nested xml:base");
        CHECK(a.text == "Write <p> like this", "n2_03a atom: xhtml summary wins over content");
        CHECK(a.time == 1071340202, "n2_03a atom: published wins over updated");
        const fd::Entry& b = p.entries[1];
        CHECK(b.link == "https://blog.example/other/two#part", "n2_03a atom: xml:base on the link itself");
        CHECK(b.id == b.link, "n2_03a atom: missing id falls back to the link");
        CHECK(b.text == "From content", "n2_03a atom: content when there is no summary");
        CHECK(b.time == 1071414000, "n2_03a atom: updated with fraction and offset");
    }

    // RSS 1.0 and Latin-1
    {
        const fd::Parsed p = fd::parse(sample("rss10.xml"), "http://rdf.example/index.rdf");
        CHECK(p.ok && p.entries.size() == 1, "n2_03a rdf: one item beside the channel");
        CHECK(p.title == "RDF Site" && p.site == "http://rdf.example/", "n2_03a rdf: channel");
        CHECK(p.entries[0].id == "http://rdf.example/about-a", "n2_03a rdf: rdf:about is the id");
        CHECK(p.entries[0].link == "http://rdf.example/a" && p.entries[0].text == "Plain words", "n2_03a rdf: item");
        CHECK(p.entries[0].time == 1020211200, "n2_03a rdf: a date without a time");

        const fd::Parsed l = fd::parse(sample("latin1.xml"), base);
        CHECK(l.ok && l.title == "Caf\xC3\xA9 M\xC3\xBCller", "n2_03a latin-1: converted");
        CHECK(l.entries.size() == 1 && l.entries[0].title == "\xE2\x80\x9CQuoted\xE2\x80\x9D na\xC3\xAFve",
              "n2_03a latin-1: the windows-1252 quotes");
    }

    // Broken and hostile input
    {
        CHECK(!fd::parse(sample("cut.xml"), base).ok, "n2_03a: a cut-off file is not a feed");
        CHECK(fd::parse(sample("cut.xml"), base).entries.empty(), "n2_03a: a cut-off file gives no entries");
        const std::string whole = sample("rss20.xml");
        const size_t closed = whole.rfind("</rss>") + 6;
        bool all = closed > 6;
        for (size_t n = 0; n < closed; ++n) all = all && !fd::parse(whole.substr(0, n), base).ok;
        CHECK(all, "n2_03a: no cut of a feed reads as a whole one");

        const fd::Parsed bomb = fd::parse(sample("bomb.xml"), base);
        CHECK(bomb.ok && bomb.title == "&lol3;", "n2_03a: a declared entity is never expanded");
        CHECK(bomb.entries.size() == 1 && bomb.entries[0].title == "&file;" && bomb.entries[0].text == "&lol3;",
              "n2_03a: no external entity is read");

        CHECK(!fd::parse(rss(times("<a>", 10000)), base).ok, "n2_03a: 10000 nested tags are refused");
        CHECK(!fd::parse(times("<a>", 10000), base).ok, "n2_03a: 10000 unclosed tags are not a feed");
        const fd::Parsed deep = fd::parse(rss("<item><title>x</title><description>" + times("<div>", 10000) + "y" +
                                              times("</div>", 10000) + "</description></item>"),
                                          base);
        CHECK(deep.ok && deep.entries.size() == 1 && deep.entries[0].text == "y",
              "n2_03a: deep markup inside a description is only text");
        const fd::Parsed open = fd::parse(rss("<item><description>a<br><br>b</item><item><title>n</title></item>"), base);
        CHECK(open.ok && open.entries.size() == 2 && open.entries[0].text == "a b",
              "n2_03a: a field without its end tag ends with its item");

        CHECK(!fd::parse("", base).ok && !fd::parse(sample("page.html"), base).ok, "n2_03a: empty, web page");
        CHECK(!fd::parse(std::string("\xFF\xFE<\0r\0", 6), base).ok, "n2_03a: UTF-16 is not read");
        CHECK(fd::parse(rss(""), base).ok, "n2_03a: a feed without items");
        CHECK(!fd::parse(rss("<item><title>x</title></item>") + std::string(3 * 1024 * 1024, ' '), base).ok,
              "n2_03a: more than 2 MB is refused");

        const fd::Parsed raw = fd::parse(rss("<item><title>a\xFF\xC3 b\x01\t\n c&#0;&#xD800;</title></item>"), base);
        CHECK(raw.ok && raw.entries.size() == 1 &&
                  raw.entries[0].title == "a\xEF\xBF\xBD\xEF\xBF\xBD b c\xEF\xBF\xBD\xEF\xBF\xBD",
              "n2_03a: wrong bytes and control characters");

        const fd::Parsed big = fd::parse(rss("<item><title>" + times("\xC3\xA9", 5000) + "</title><description>" +
                                             times("word ", 100000) + "</description><guid>" + times("g", 5000) +
                                             "</guid><link>http://h.example/" + times("p", 5000) + "</link></item>"),
                                         base);
        CHECK(big.ok && big.entries[0].title == times("\xC3\xA9", 300) + "\xE2\x80\xA6", "n2_03a: title cut at 300");
        CHECK(big.entries[0].text.size() <= 303 && big.entries[0].text.size() > 290, "n2_03a: text cut at 300");
        CHECK(big.entries[0].id.size() == 18 && big.entries[0].link.empty(), "n2_03a: long id hashed, long link dropped");

        const std::string twice = "<item><title>t</title></item><item><guid>g</guid><title>u</title></item>";
        const fd::Parsed many = fd::parse(rss(times(twice, 3)), base);
        CHECK(many.ok && many.entries.size() == 2, "n2_03a: the same entry written again appears once");
        const fd::Parsed same = fd::parse(rss("<item><title>a</title><link>http://s.example/</link></item>"
                                              "<item><title>b</title><link>http://s.example/</link></item>"),
                                          base);
        CHECK(same.entries.size() == 2 && same.entries[0].id != same.entries[1].id,
              "n2_03a: two articles at one address keep their own ids");

        // Input that would take hours if any scan started over from each sign.
        const auto from = std::chrono::steady_clock::now();
        const size_t n = 300000;
        for (const char* piece : {"<", "<a ", "&", "<!--", "<![CDATA[", "<a b=\"", "<?", "<!x [", "</a>", "</"}) {
            const std::string junk = times(piece, n / 2);
            fd::parse(rss("<item><description>" + junk + "</description></item>"), base);
            fd::parse(rss(junk), base);
            fd::parse(rss("<item><description><![CDATA[" + junk + "]]></description></item>"), base);
            fd::find_feed_links(junk, base);
        }
        CHECK(std::chrono::steady_clock::now() - from < std::chrono::seconds(30), "n2_03a: hostile input stays fast");
    }

    // Addresses
    {
        const auto link = [&](const std::string& ref) {
            const fd::Parsed p = fd::parse(rss("<item><title>t</title><link>" + ref + "</link></item>"), base);
            return p.ok && p.entries.size() == 1 ? p.entries[0].link : std::string("?");
        };
        CHECK(link("item") == "https://example.org/feeds/item", "n2_03a url: relative");
        CHECK(link("../a/./b?q=1#f") == "https://example.org/a/b?q=1#f", "n2_03a url: dot segments");
        CHECK(link("//other.example/x") == "https://other.example/x", "n2_03a url: scheme relative");
        CHECK(link("HTTP://Host.example:8080") == "http://Host.example:8080/", "n2_03a url: absolute");
        CHECK(link("http://[::1]:8765/a") == "http://[::1]:8765/a", "n2_03a url: IPv6 host");
        CHECK(link("/a b\"&lt;c") == "https://example.org/a%20b%22%3Cc", "n2_03a url: odd characters encoded");
        for (const char* bad : {"javascript:alert(1)", "JaVaScRiPt:alert(1)", "java&#10;script:alert(1)", "data:text/html,x",
                                "file:///etc/passwd", "mailto:a@b.example", "ftp://h.example/", "http:x",
                                "http://user:pw@h.example/", "http://a.example\\@b.example/", "http://%31.example/",
                                "http://h.example:99999/", "http:///x"})
            CHECK(link(bad).empty(), "n2_03a url: refused " << bad);
    }

    // Feed links of a web page
    {
        const std::vector<std::string> l = fd::find_feed_links(sample("page.html"), "https://site.example/blog/post");
        CHECK(l.size() == 3, "n2_03a links: three feeds, comments, scripts and bad addresses skipped");
        CHECK(l[0] == "https://site.example/blog/feed.xml?a=1&b=2", "n2_03a links: relative, entity in href");
        CHECK(l[1] == "https://site.example/atom.xml", "n2_03a links: unquoted attributes");
        CHECK(l[2] == "https://cdn.example/f.atom", "n2_03a links: scheme relative, fragment dropped");
        const auto based = fd::find_feed_links(
            "<base href=\"/sub/\"><link rel=\"alternate\" type=\"application/rss+xml\" href=\"f\">", "http://b.example/x/y");
        CHECK(based.size() == 1 && based[0] == "http://b.example/sub/f", "n2_03a links: <base href>");
        CHECK(fd::find_feed_links("<html><body>none</body></html>", base).empty(), "n2_03a links: none");
        std::string lots;
        for (int i = 0; i < 100; ++i)
            lots += "<link rel=alternate type=application/rss+xml href=f" + std::to_string(i) + ">";
        CHECK(fd::find_feed_links(lots, base).size() == 20, "n2_03a links: at most 20");
    }
    return 0;
}
