#pragma once
// German page texts beyond the generated dictionary. Keys: the texts in tests/test_n1_10b_texts.inc, byte for byte.
// One entry per line in a piece: "English":"German",  (comma also after the last one). No key twice.
// Keep every <1> </1> <1/> with the same numbers, well nested; they may move. Escape " as \" and \ as \\.
// Write & as &amp; and a literal < as &lt;. No line break inside a text; never </script or )HXI18N.
// A piece is at most 12 KB: after about 50 lines close it with )HXI18N", and open the next with R"HXI18N(
// Leave out (never matched): texts with a.example, "2.8.0", "all 0 websites?".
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

} // namespace horeyeus::ui_i18n_data
