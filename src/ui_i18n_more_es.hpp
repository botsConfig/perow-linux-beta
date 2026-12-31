#pragma once
// Spanish beyond the generated dictionary. kMore_: page texts (table kN1Texts10b), kNative_: texts the browser draws
// (kN1Native10b), both in tests/test_n1_10b_texts.inc. One entry per line: "English":"Spanish",  (comma also after the last).
// Key byte for byte, no key twice in an array. Keep every <1> </1> <1/> with the same numbers, well nested; they may move.
// In kNative_ a <1/> is a value put in as it is (name, count). Escape " as \" and \ as \\. Write & as &amp;, a literal < as &lt;.
// A piece is at most 12 KB: after about 50 lines close it with )HXI18N", and open the next with R"HXI18N( . Never </script.
// Leave out of kMore_ (never matched): texts with a.example, "2.8.0", "all 0 websites?". UPPER CASE stays upper case.
// Keep the entries already there as they are: the tests compare some of them word for word.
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

inline const char* const kNative_es[] = {
R"HXI18N(
"TAB PINNED":"PESTAÑA FIJADA",
"Restored <1/> tabs":"<1/> pestañas restauradas",
"Stay signed in on <1/>":"Mantener la sesión en <1/>",
"<1/> wants to use your camera":"<1/> quiere usar su cámara",
"Checking &amp; downloading PEROW updates...":"Buscando y descargando actualizaciones de PEROW...",
"Add search keyword \"<1/>\" for <2/>? Then type \"<3/> words\" in the address bar.":"¿Añadir la palabra clave «<1/>» para <2/>? Después escriba «<3/> palabras» en la barra de direcciones.",
"<1/> of <2/>":"<1/> de <2/>",
"Forget <1/>?":"¿Olvidar <1/>?",
"Remember for this site":"Recordar para este sitio",
"Paste and go":"Pegar e ir",
"Match case":"Distinguir mayúsculas y minúsculas",
"Forgot <1/>: <2/> history entries removed.":"<1/> olvidado: <2/> entradas del historial eliminadas.",
"PEROW is up to date.":"PEROW está actualizado.",
)HXI18N",
nullptr};

} // namespace horeyeus::ui_i18n_data
