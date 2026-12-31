#pragma once
// German beyond the generated dictionary. kMore_: page texts (table kN1Texts10b), kNative_: texts the browser draws
// (kN1Native10b), both in tests/test_n1_10b_texts.inc. One entry per line: "English":"German",  (comma also after the last).
// Key byte for byte, no key twice in an array. Keep every <1> </1> <1/> with the same numbers, well nested; they may move.
// In kNative_ a <1/> is a value put in as it is (name, count). Escape " as \" and \ as \\. Write & as &amp;, a literal < as &lt;.
// A piece is at most 12 KB: after about 50 lines close it with )HXI18N", and open the next with R"HXI18N( . Never </script.
// Leave out of kMore_ (never matched): texts with a.example, "2.8.0", "all 0 websites?". UPPER CASE stays upper case.
// Keep the entries already there as they are: the tests compare some of them word for word.
// Tone: "Sie". Quotes „…“. Keys are Strg, Umschalt, Alt. Names stay: PEROW, Driftline, Tor, goudp, horeyeus.com.
// Terms: Einstellungen, Tab, Neuer Tab, isolierter Tab, Tor-Tab, Fenster, Lesezeichen, Lesezeichenleiste, Leseliste, Verlauf,
//   Downloads, Adressleiste, Startseite, Erweiterungen, Tastenkürzel, Lesemodus, Pop-up-Fenster, Standardbrowser, Markt.

namespace horeyeus::ui_i18n_data {

inline const char* const kMore_de[] = {
R"HXI18N(
"About PEROW":"Über PEROW",
"Check for updates":"Nach Updates suchen",
"Copying did not work. Press Ctrl+C to copy the selected text.":"Das Kopieren hat nicht geklappt. Drücken Sie Strg+C, um den markierten Text zu kopieren.",
"Delete browsing data":"Browserdaten löschen",
"Last hour":"Letzte Stunde",
"Select all":"Alle auswählen",
"0 selected":"0 ausgewählt",
"Search settings":"Einstellungen durchsuchen",
"General":"Allgemein",
"Appearance":"Darstellung",
"Bookmarks bar":"Lesezeichenleiste",
"Reading list":"Leseliste",
"Isolated tab":"Isolierter Tab",
"Try again":"Erneut versuchen",
"No downloads yet":"Noch keine Downloads",
"Nothing found for “<1></1>”":"Nichts gefunden für „<1></1>“",
"View two tabs side by side (Ctrl+\\)":"Zwei Tabs nebeneinander anzeigen (Strg+\\)",
"Press <1/>+<2/>+<3/> on a page to save it here.":"Drücken Sie auf einer Seite <1/>+<2/>+<3/>, um sie hier zu speichern.",
"<1/>Find someone":"<1/>Jemanden finden",
"Try another word, or look through <1>all pages</1> or <2>Settings</2>.":"Versuchen Sie ein anderes Wort oder sehen Sie unter <1>allen Seiten</1> oder in den <2>Einstellungen</2> nach.",
)HXI18N",
nullptr};

inline const char* const kNative_de[] = {
R"HXI18N(
"TAB PINNED":"TAB ANGEHEFTET",
"Restored <1/> tabs":"<1/> Tabs wiederhergestellt",
"Stay signed in on <1/>":"Auf <1/> angemeldet bleiben",
"<1/> wants to use your camera":"<1/> möchte Ihre Kamera verwenden",
"Checking &amp; downloading PEROW updates...":"PEROW-Updates werden gesucht und geladen...",
"Add search keyword \"<1/>\" for <2/>? Then type \"<3/> words\" in the address bar.":"Suchkürzel „<1/>“ für <2/> hinzufügen? Geben Sie dann „<3/> Wörter“ in die Adressleiste ein.",
"<1/> of <2/>":"<1/> von <2/>",
"Forget <1/>?":"<1/> vergessen?",
"Remember for this site":"Für diese Website merken",
"Paste and go":"Einfügen und öffnen",
"Match case":"Groß-/Kleinschreibung beachten",
"Forgot <1/>: <2/> history entries removed.":"<1/> vergessen: <2/> Verlaufseinträge entfernt.",
"PEROW is up to date.":"PEROW ist aktuell.",
)HXI18N",
nullptr};

} // namespace horeyeus::ui_i18n_data
