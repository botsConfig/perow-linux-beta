#pragma once
// Spanish page texts beyond the generated dictionary. Keys: the texts in tests/test_n1_10b_texts.inc, byte for byte.
// One entry per line in a piece: "English":"Spanish",  (comma also after the last one). No key twice.
// Keep every <1> </1> <1/> with the same numbers, well nested; they may move. Escape " as \" and \ as \\.
// Write & as &amp; and a literal < as &lt;. No line break inside a text; never </script or )HXI18N.
// A piece is at most 12 KB: after about 50 lines close it with )HXI18N", and open the next with R"HXI18N(
// Leave out (never matched): texts with a.example, "2.8.0", "all 0 websites?".
// Tone: "usted", never "tú". Quotes «…». Names stay: PEROW, Driftline, Tor, goudp, horeyeus.com, Ctrl.
// Terms: Ajustes, pestaña, pestaña aislada, pestaña Tor, ventana, marcadores, barra de marcadores, lista de lectura, Historial,
//   Descargas, barra de direcciones, página de inicio, extensiones, atajos, modo de lectura, ventanas emergentes, mercado.

namespace horeyeus::ui_i18n_data {

inline const char* const kMore_es[] = {
R"HXI18N(
"About PEROW":"Acerca de PEROW",
"Check for updates":"Buscar actualizaciones",
"Copying did not work. Press Ctrl+C to copy the selected text.":"No se ha podido copiar. Pulse Ctrl+C para copiar el texto seleccionado.",
"Delete browsing data":"Borrar datos de navegación",
"Last hour":"Última hora",
"Select all":"Seleccionar todo",
"0 selected":"0 seleccionados",
"Search settings":"Buscar en los ajustes",
"General":"General",
"Appearance":"Apariencia",
"Bookmarks bar":"Barra de marcadores",
"Reading list":"Lista de lectura",
"Isolated tab":"Pestaña aislada",
"Try again":"Reintentar",
"No downloads yet":"Todavía no hay descargas",
"Nothing found for “<1></1>”":"No se ha encontrado nada para «<1></1>»",
"View two tabs side by side (Ctrl+\\)":"Ver dos pestañas una al lado de la otra (Ctrl+\\)",
"Press <1/>+<2/>+<3/> on a page to save it here.":"Pulse <1/>+<2/>+<3/> en una página para guardarla aquí.",
"<1/>Find someone":"<1/>Buscar a alguien",
"Try another word, or look through <1>all pages</1> or <2>Settings</2>.":"Pruebe con otra palabra o mire en <1>todas las páginas</1> o en <2>Ajustes</2>.",
)HXI18N",
nullptr};

} // namespace horeyeus::ui_i18n_data
