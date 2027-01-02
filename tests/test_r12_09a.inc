// Tests of item r12_09a, the rules behind the warning on copycat websites. Included by tests/test_unit_2.cpp; kRunOrder
// in tests/test_suite.cpp says when it runs.
#include "../src/copycat.hpp"

#include <chrono>
#include <sstream>

// 300 pairs of real sites with similar names. One of each is a saved login, the other is opened for the first time, then
// the other way round. ">" and "<" mark the direction that warns (left known, right known), then the rule: a the same
// look, b one letter. 28 of the 300 warn:
//   1 by rule a: modern.com and modem.com ("rn" reads as "m").
//   23 by rule b both ways: both names have 6 letters or more and differ by exactly one (philips/phillips,
//      ubuntu/kubuntu/xubuntu/lubuntu, python/cython/jython, openssl/openssh, winrar/win-rar, ...).
//   4 by rule b one way only, when the known name is the one with 6 letters: canyon/canon, canvas/canva, idealo/ideal,
//      kotaku/kotak.
// A site visited on an earlier day is never warned about by rule b, so only the first of these is left then.
static const char* const kR12_09aPairs = R"PAIRS(
gmx.de gmx.net
gmx.at gmx.ch
web.de web.com
amazon.de amazon.com
amazon.fr amazon.es
amazon.co.uk amazon.co.jp
amazon.it amazon.com.br
google.de google.fr
google.com google.org
google.co.uk google.co.in
ebay.de ebay.at
ebay.co.uk ebay.com
wikipedia.org wikipedia.de
wikimedia.org wikimedia.de
mozilla.org mozilla.com
debian.org debian.net
paypal.com paypal.me
spiegel.de spiegel.tv
orange.fr orange.es
vodafone.de vodafone.co.uk
telekom.de telekom.com
github.com github.io
gitlab.com gitlab.io
proton.me proton.ch
signal.org signal.me
discord.com discord.gg
instagram.com instagr.am
lidl.de lidl.fr
aldi.de aldi.us
dhl.de dhl.com
bahn.de bahn.com
sncf.com sncf.fr
bbc.com bbc.co.uk
cnn.com cnn.it
ikea.com ikea.de
mcdonalds.com mcdonalds.de
burgerking.com burgerking.de
homedepot.com homedepot.ca
bestbuy.com bestbuy.ca
santander.com santander.de
hsbc.com hsbc.co.uk
ing.nl ing.de
linux.com linux.org
swift.org swift.com
apache.org apache.com
nginx.org nginx.com
eclipse.org eclipse.com
java.com java.net
perl.org perl.com
redis.io redis.com
mariadb.org mariadb.com
wordpress.com wordpress.org
raspberrypi.com raspberrypi.org
arduino.cc arduino.org
go.dev go.com
wired.com wired.co.uk
mobile.de mobile.bg
kfc.com kfc.de
dominos.com dominos.de
n26.de n27.de
web.de weg.de
bbc.com abc.com
abc.com nbc.com
cbs.com cbc.com
aol.com aon.com
sap.com sas.com
nasa.gov nato.int
audi.com aldi.com
aldi.de lidl.de
asos.com asus.com
acer.com aver.com
dell.com bell.com
etsy.com etsi.org
sony.com sonos.com
yelp.com yell.com
zoom.us loom.com
wise.com wish.com
figma.com sigma.com
mint.com mind.org
hulu.com lulu.com
vice.com vine.co
bing.com ping.com
ring.com bing.com
kik.com kia.com
kia.com ikea.com
puma.com pima.edu
dm.de db.com
ing.com ign.com
ign.com inc.com
mdr.de ndr.de
ndr.de wdr.de
wdr.de swr.de
o2.de o2.com
aral.de arag.de
obi.de obo.de
toom.de zoom.de
kayak.com kajak.de
brave.com bravo.de
tum.de tui.com
lmu.de lsu.edu
ucl.ac.uk ucla.edu
nih.gov nhs.uk
who.int wto.org
wwf.org wwe.com
ieee.org ietf.org
imf.org imdb.com
pypi.org pypy.org
gap.com gab.com
nikon.com nixon.com
lowes.com loews.com
hertz.com herz.com
avis.com axis.com
sixt.com sift.com
vox.com vix.com
axios.com axis.com
dkb.de dbk.de
lbbw.de lbb.de
citi.com cisco.com
zdf.de zdfheute.de
visa.com vista.com
asics.com asic.gov.au
chase.com chess.com
spotify.com shopify.com
netflix.com netlify.com
paypal.com payback.de
paypal.com paylocity.com
github.com gitlab.com
github.com gitbook.com
gitlab.com gitea.com
dropbox.com dribbble.com
reddit.com redhat.com
discord.com discogs.com
twitch.tv twilio.com
amazon.com amazfit.com
walmart.com walgreens.com
airbnb.com airbus.com
booking.com bookbeat.com
linkedin.com linktr.ee
facebook.com faceit.com
instagram.com instacart.com
whatsapp.com whatnot.com
telegram.org telegraph.co.uk
microsoft.com microchip.com
mozilla.org mozillazine.org
stackoverflow.com stackexchange.com
cloudflare.com cloudera.com
salesforce.com sourceforge.net
coinbase.com coindesk.com
binance.com binary.com
revolut.com revolve.com
klarna.com klaviyo.com
zendesk.com zenefits.com
hubspot.com hubpages.com
shopify.com shopee.com
asana.com asahi.com
zalando.de zalora.com
lenovo.com lenta.ru
samsung.com samsonite.com
porsche.com porch.com
renault.com renfe.com
yamaha.com yahoo.com
lufthansa.com luftwaffe.de
spiegel.de spiele.de
tagesschau.de tagesspiegel.de
handelsblatt.com handelsbanken.se
sparkasse.de sparda.de
commerzbank.de comdirect.de
postbank.de postfinance.ch
deutschebank.de deutschebahn.com
volksbank.de volkswagen.de
mediamarkt.de mediaworld.it
kaufland.de kaufhof.de
rossmann.de roller.de
thalia.de italia.it
autoscout24.de immoscout24.ch
lieferando.de lieferheld.de
tripadvisor.com trivago.com
indeed.com index.hu
kickstarter.com kicker.de
bloomberg.com bloomingdales.com
fortune.com fortinet.com
corriere.it courrierinternational.com
elpais.com elmundo.es
lemonde.fr lefigaro.fr
slack.com slate.com
techcrunch.com techradar.com
arstechnica.com artstation.com
behance.net binance.com
pixabay.com pixiv.net
giphy.com gfycat.com
soundcloud.com mixcloud.com
bandcamp.com basecamp.com
deezer.com geizhals.de
tidal.com tidio.com
audible.com audiobooks.com
goodreads.com goodrx.com
scribd.com scribus.net
udemy.com udacity.com
khanacademy.org kahoot.com
quizlet.com quizizz.com
arxiv.org archive.org
costco.com costa.co.uk
adidas.com asics.com
uniqlo.com unicef.org
starbucks.com starbulletin.com
subway.com subaru.com
easyjet.com easypark.com
emirates.com etihad.com
qatarairways.com qantas.com
hostelworld.com hostelbookers.com
flixbus.com flixtrain.com
europcar.com eurowings.com
wellsfargo.com wellsfargoadvisors.com
barclays.co.uk barclaycard.co.uk
comdirect.de consorsbank.de
bitstamp.net bitfinex.com
bitpanda.com bitpay.com
nordvpn.com nordpass.com
expressvpn.com expressen.se
protonvpn.com protonmail.com
tutanota.com tutorialspoint.com
fastmail.com fastly.com
mailchimp.com mailchi.mp
sendgrid.com sendinblue.com
squarespace.com squareup.com
godaddy.com gocardless.com
namecheap.com namecheck.com
hetzner.com heroku.com
digitalocean.com digitalriver.com
linode.com linux.com
linux.de linuxfr.org
archlinux.org artixlinux.org
opensuse.org openssl.org
openwrt.org openhab.org
freebsd.org openbsd.org
gnu.org gnupg.org
blender.org blenderartists.org
audacityteam.org audible.com
keepass.info keepassxc.org
codecademy.com codepen.io
codeberg.org codeforces.com
leetcode.com lintcode.com
hackerrank.com hackerearth.com
hackaday.com hackster.io
sparkfun.com sparknotes.com
steamcommunity.com steampowered.com
epicgames.com epicurious.com
nintendo.com nintendolife.com
gamestop.com gamespot.com
theverge.com theage.com.au
rust-lang.org ruby-lang.org
ruby-lang.org dlang.org
php.net phpbb.com
kotlinlang.org dartlang.org
sqlite.org sqlitebrowser.org
postgresql.org postgis.net
mongodb.com mongoosejs.com
grafana.com graylog.org
jenkins.io jenkov.com
ansible.com ansys.com
terraform.io terraria.org
kubernetes.io kubeflow.org
jetbrains.com jetblue.com
atlassian.com atlasobscura.com
bitbucket.org bitwarden.com
lastpass.com last.fm
curseforge.com curse.com
tu-dresden.de tu-darmstadt.de
npmjs.com npm.im
w3.org w3schools.com
minecraft.net minecraftforum.net
medium.com medion.com
philips.com phillips.com >b <b
switch.ch twitch.tv >b <b
ubuntu.com kubuntu.org >b <b
ubuntu.com xubuntu.org >b <b
ubuntu.com lubuntu.me >b <b
python.org cython.org >b <b
python.org jython.org >b <b
reactjs.org preactjs.com >b <b
lemonde.fr lemonade.com >b <b
docker.com dockers.com >b <b
canyon.com canon.com >b
telekom.de telecom.com >b <b
notion.so motion.com >b <b
revolut.com revolt.chat >b <b
canvas.net canva.com >b
idealo.de ideal.nl >b
booking.com cooking.com >b <b
kotaku.com kotak.com >b
pexels.com pixels.com >b <b
hotels.com hostels.com >b <b
openssl.org openssh.com >b <b
winrar.com win-rar.com >b <b
keepass.info keepassx.org >b <b
nature.com natura.com >b <b
artstation.com artsation.com >b <b
springer.com sprinter.es >b <b
tu-berlin.de fu-berlin.de >b <b
modern.com modem.com >a <a
)PAIRS";

static int run_r12_09a_tests() {
    namespace cc = horeyeus::copycat;
    using cc::KnownSites;
    using cc::Rule;
    using cc::Source;

    const auto letter = [](Rule r) { return r == Rule::SameLook ? 'a' : r == Rule::OneLetter ? 'b' : 'c'; };
    const auto with = [](std::initializer_list<std::pair<const char*, Source>> sites) {
        KnownSites k;
        for (const auto& [address, source] : sites) k.add(address, source);
        return k;
    };
    // "known|here|rule" of the warning, "" for none.
    const auto seen = [&letter](const KnownSites& k, const std::string& url, bool before = false) -> std::string {
        const auto w = cc::check(url, k, before);
        return w ? w->known + "|" + w->here + "|" + letter(w->rule) : "";
    };
    KnownSites built_in;
    built_in.add_built_in();

    // ---- what is never warned about, and the key of a site
    {
        const KnownSites k = with({{"https://mybank.test/login", Source::Bookmark}});
        for (const char* url : {"https://mybank.test/login", "http://www.mybank.test", "https://a.b.mybank.test:8443/x?y#z",
                                "https://MyBank.TEST./", "https://user@mybank.test/", "https://127.0.0.1/", "https://10.1/",
                                "http://[::1]:8000/", "http://localhost:8000/", "https://rnybank/", "https://rnybank.local/",
                                "http://x.localhost/", "https://rnybank.onion/", "ftp://rnybank.test/", "file:///rnybank.test",
                                "perow://rnybank.test/", "data:text/html,rnybank.test", "rnybank.test", "https://", "https://a..b/",
                                "https://rny bank.test/", ""})
            CHECK(seen(k, url).empty(), std::string("r12-09a: never warned: ") + url);
        CHECK(seen(k, "http://rnybank.test/") == "mybank.test|rnybank.test|a", "r12-09a: http is checked too");
        CHECK(cc::site_of("https://www.Shop.example.co.uk/a") == "example.co.uk" && cc::site_of("shop.mybank.test") == "mybank.test",
              "r12-09a: the key of a site is its base domain");
        CHECK(cc::site_of("https://a_b.my_shop.com/") == "my_shop.com", "r12-09a: a name with '_' is a site too");
        CHECK(cc::site_of("https://192.168.0.1/").empty() && cc::site_of("perow://settings/").empty() &&
                  cc::site_of("https://printer.local/").empty(),
              "r12-09a: no key for what is never warned about");
        CHECK(k.size() == 1 && with({{"https://127.0.0.1/", Source::Login}, {"localhost", Source::Login}}).size() == 0,
              "r12-09a: addresses and local names are no known sites");
    }

    // ---- rule a: signs that look the same
    {
        for (const auto& [url, known] : std::initializer_list<std::pair<const char*, const char*>>{
                 {"https://paypa1.com/", "paypal.com"}, {"https://paypai.com/", "paypal.com"}, {"https://g00gle.com/", "google.com"},
                 {"https://rnicrosoft.com/", "microsoft.com"}, {"https://tvvitter.com/", "twitter.com"},
                 {"https://app1e.com/", "apple.com"}, {"https://www.paypa1.com/signin", "paypal.com"}}) {
            const auto w = cc::check(url, built_in, true);
            CHECK(w && w->known == known && w->rule == Rule::SameLook && !w->mixed,
                  std::string("r12-09a: looks the same, also after an earlier visit: ") + url);
        }
        CHECK(seen(with({{"modem.com", Source::Bookmark}}), "https://modern.com/") == "modem.com|modern.com|a",
              "r12-09a: \"rn\" reads as \"m\" in both directions");
        CHECK(seen(built_in, "https://paypa1.de/", true).empty(), "r12-09a: rule a wants the same ending");
    }

    // ---- rule b: one letter, six or more, never seen before
    {
        for (const char* url : {"https://paypl.com/", "https://paypall.com/", "https://papyal.com/", "https://paypel.com/",
                                "https://paypel.de/"}) {
            const auto w = cc::check(url, built_in, false);
            CHECK(w && w->known == "paypal.com" && w->rule == Rule::OneLetter, std::string("r12-09a: one letter off: ") + url);
            CHECK(seen(built_in, url, true).empty(), std::string("r12-09a: not after an earlier visit: ") + url);
        }
        for (const char* url : {"https://pyapel.com/", "https://paypalxy.com/", "https://appla.com/", "https://bingo.com/",
                                "https://shop-paypal.com/", "https://example.com/paypal.com"})
            CHECK(seen(built_in, url).empty(), std::string("r12-09a: not one letter, or a short name: ") + url);
        CHECK(seen(with({{"n26.com", Source::Login}}), "https://n27.com/").empty(), "r12-09a: n26 and n27");
    }

    // ---- rule c: the full name in front of another domain
    {
        for (const char* url : {"https://paypal.com.account-check.example/", "https://www-paypal-com.example/",
                                "https://paypal.com-login.example/", "https://login.paypal.com.evil.co.uk/",
                                "https://secure-paypal-com.evil.example/", "https://paypal.com.example/"}) {
            const auto w = cc::check(url, built_in, true);
            CHECK(w && w->known == "paypal.com" && w->rule == Rule::NameInFront, std::string("r12-09a: name in front: ") + url);
        }
        CHECK(seen(built_in, "https://paypal.com.account-check.example/x") ==
                  "paypal.com|paypal.com.account-check.example|c",
              "r12-09a: the bar shows the whole name then");
        CHECK(cc::check("https://www-paypal-com.a.example/", built_in, false)->site == "a.example",
              "r12-09a: the base domain is what an answer keeps");
        for (const char* url : {"https://paypal.com.au/", "https://mypaypal.com.example/", "https://paypal-company.example/",
                                "https://com.paypal.example/", "https://paypal.example.com/"})
            CHECK(seen(built_in, url).empty(), std::string("r12-09a: the name does not stand in front: ") + url);
        CHECK(seen(with({{"mybank.test", Source::Login}}), "https://mybank.test.evil.test/") ==
                  "mybank.test|mybank.test.evil.test|c",
              "r12-09a: a saved login's name counts");
        CHECK(seen(with({{"https://online.my-bank.com", Source::Login}}), "https://my-bank.com.evil.example/") ==
                  "my-bank.com|my-bank.com.evil.example|c",
              "r12-09a: a name with a hyphen");
        CHECK(seen(with({{"mybank.test", Source::Bookmark}, {"mybank.test", Source::History}}),
                   "https://mybank.test.evil.test/").empty(),
              "r12-09a: a bookmark or the history alone does not count for this rule");
        CHECK(seen(built_in, "https://paypal.com.account-check.example/").size() &&
                  seen(with({{"account-check.example", Source::History}, {"paypal.com", Source::Login}}),
                       "https://paypal.com.account-check.example/").empty(),
              "r12-09a: never on a known base domain");
    }

    // ---- same base domain, other ending, and the built-in list against itself
    {
        const KnownSites k = with({{"amazon.de", Source::Login}, {"mybank.co.uk", Source::Login}, {"google.il", Source::Bookmark}});
        for (const char* url : {"https://amazon.de/", "https://smile.amazon.de/", "https://amazon.com/", "https://amazon.co.uk/",
                                "https://mybank.com/", "https://login.mybank.co.uk/", "https://google.li/"})
            CHECK(seen(k, url).empty(), std::string("r12-09a: same site or only another ending: ") + url);
        for (const auto& site : horeyeus::did_you_mean_detail::known_sites()) {
            CHECK(seen(built_in, "https://www." + site + "/").empty(), "r12-09a: a built-in site itself: " + site);
            KnownSites one;
            one.add(site, Source::Login);
            for (const auto& other : horeyeus::did_you_mean_detail::known_sites())
                CHECK(seen(one, "https://" + other + "/").empty(), "r12-09a: built-in " + other + " next to " + site);
        }
    }

    // ---- the order: saved login, bookmark, history, built-in list
    {
        KnownSites k = with({{"paypa1s.com", Source::History}});
        k.add_built_in();
        CHECK(cc::check("https://paypa1.com/", k, false)->source == Source::History, "r12-09a: history before built-in");
        k.add("paypai.com", Source::Bookmark);
        CHECK(seen(k, "https://paypa1.com/") == "paypai.com|paypa1.com|a", "r12-09a: a bookmark before history");
        k.add("paypa12.com", Source::Login);
        const auto w = cc::check("https://paypa1.com/", k, false);
        CHECK(w && w->known == "paypa12.com" && w->source == Source::Login && w->rule == Rule::OneLetter,
              "r12-09a: a saved login first, whatever the rule");
        CHECK(seen(with({{"paypa12.com", Source::Login}, {"paypal.com", Source::Login}}), "https://paypa1.com/") ==
                  "paypal.com|paypa1.com|a",
              "r12-09a: of one source the surer rule");
        KnownSites twice;
        twice.add_built_in();
        twice.add("https://www.paypal.com/", Source::Login);
        CHECK(cc::check("https://paypa1.com/", twice, false)->source == Source::Login, "r12-09a: one site, its best source");
        CHECK(twice.size() == built_in.size(), "r12-09a: one entry for each base domain");
    }

    // ---- other alphabets and the xn-- form
    {
        const std::string mixed_url = "https://p\xd0\xb0ypal.com/";  // Cyrillic a
        for (const std::string& url : {mixed_url, std::string("https://xn--pypal-4ve.com/"), std::string("https://p%D0%B0ypal.com/")}) {
            const auto w = cc::check(url, built_in, true);
            CHECK(w && w->known == "paypal.com" && w->here == "xn--pypal-4ve.com" && w->mixed && w->site == "xn--pypal-4ve.com" &&
                      w->rule == Rule::SameLook,
                  "r12-09a: mixed alphabets, shown as xn--: " + url);
        }
        CHECK(cc::site_of(mixed_url) == "xn--pypal-4ve.com", "r12-09a: the key is ASCII");
        const auto greek = cc::check("https://g\xce\xbf\xce\xbfgle.com/", built_in, false);
        CHECK(greek && greek->known == "google.com" && greek->mixed, "r12-09a: Greek letters that look Latin");
        // All Cyrillic: one alphabet, so it is not mixed, and still the xn-- form: its letters read like "apple".
        for (const char* url : {"https://xn--80ak6aa92e.com/", "https://\xd0\xb0\xd1\x80\xd1\x80\xd3\x8f\xd0\xb5.com/"}) {
            const auto whole = cc::check(url, built_in, false);
            CHECK(whole && whole->known == "apple.com" && !whole->mixed && whole->here == "xn--80ak6aa92e.com",
                  std::string("r12-09a: a look-alike in one other alphabet is shown as xn--: ") + url);
        }
        CHECK(seen(with({{"https://xn--bcher-kva.de/", Source::Bookmark}}), "https://bucher.de/") ==
                  "b\xc3\xbc" "cher.de|bucher.de|b",
              "r12-09a: a known name with umlauts is shown with them");
        CHECK(cc::detail::punycode_encode(U"b\u00fccher") == "bcher-kva" && cc::detail::punycode_encode(U"m\u00fcnchen") == "mnchen-3ya",
              "r12-09a: punycode");
        for (const char* label : {"bcher-kva", "mnchen-3ya", "80ak6aa92e", "pypal-4ve", "p1ai"}) {
            std::u32string signs;
            CHECK(cc::detail::punycode_decode(label, signs) && cc::detail::punycode_encode(signs) == label,
                  std::string("r12-09a: punycode there and back: ") + label);
        }
        for (const char* url : {"https://xn--.com/", "https://xn--99999999999.com/", "https://xn--a-ecp.com/", "https://\xff.com/"})
            CHECK(seen(built_in, url).empty(), "r12-09a: a broken label is harmless");
    }

    // ---- the texts, long names, markup
    {
        cc::Warning w = *cc::check("https://paypa1.com/", built_in, false);
        CHECK(cc::title_text(w) == "This is not paypal.com.", "r12-09a: the title");
        CHECK(cc::line_text(w) == "You are on paypa1.com, a site you have not used before. Check the address before you type a password.",
              "r12-09a: the line for a new site");
        w.used_before = true;
        CHECK(cc::line_text(w) == "You are on paypa1.com. Check the address before you type a password.",
              "r12-09a: the line for a site visited before");
        CHECK(cc::markup(cc::title_text(w), w) == "This is not <span font_family=\"monospace\" weight=\"600\">paypal.com</span>.",
              "r12-09a: the names are set in their own font");
        w.known = "<b>&";
        w.here = "<b>&\"x\"";
        CHECK(cc::markup("a <i> <b>&\"x\" <b>&", w) ==
                  "a &lt;i&gt; <span font_family=\"monospace\" weight=\"600\">&lt;b&gt;&amp;&quot;x&quot;</span> "
                  "<span font_family=\"monospace\" weight=\"600\">&lt;b&gt;&amp;</span>",
              "r12-09a: markup in a name or a sentence is escaped");
        const std::string longer = "https://paypal.com." + std::string(60, 'a') + ".example/";
        const auto cut = cc::check(longer, built_in, false);
        CHECK(cut && cut->here == "\xe2\x80\xa6" + std::string(31, 'a') + ".example",
              "r12-09a: at most 40 signs, cut in front");
    }

    // ---- 5,000 known sites
    {
        KnownSites many;
        for (int i = 0; i < 5000; ++i) many.add("site" + std::to_string(100000 + i * 7) + "name.com", Source::Bookmark);
        many.add_built_in();
        double best = 1e9;
        bool quiet = true;
        for (int i = 0; i < 20; ++i) {  // the fastest of 20: builds beside the tests do not count
            const auto start = std::chrono::steady_clock::now();
            quiet = !cc::check("https://www.some-shop.a.b.example-page.com/login", many, false) && quiet;
            best = (std::min)(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        }
        CHECK(quiet && best < 2.0, "r12-09a: a check with 5,000 sites takes under 2 ms: " + std::to_string(best));
    }

    // ---- 300 pairs of honest names
    {
        std::istringstream lines(kR12_09aPairs);
        int pairs = 0, warned = 0;
        for (std::string line; std::getline(lines, line);) {
            std::istringstream words(line);
            std::string a, b, want, got;
            if (!(words >> a >> b)) continue;
            for (std::string mark; words >> mark;) want += mark;
            for (int way = 0; way < 2; ++way) {
                KnownSites one;
                one.add(way ? b : a, Source::Login);
                const std::string url = "https://" + (way ? a : b) + "/";
                if (const auto w = cc::check(url, one, false)) got += std::string(way ? "<" : ">") + letter(w->rule);
                const auto again = cc::check(url, one, true);
                CHECK(!again || again->rule == Rule::SameLook, "r12-09a: after an earlier visit only the look counts: " + line);
            }
            CHECK(got == want, "r12-09a: honest pair " + line + ", got " + got);
            ++pairs;
            warned += got.empty() ? 0 : 1;
        }
        CHECK(pairs == 300 && warned == 28, "r12-09a: 28 of 300 honest pairs warn");
    }
    return 0;
}
