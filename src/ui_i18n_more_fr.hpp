#pragma once
// French beyond the generated dictionary. kMore_: page texts (table kN1Texts10b), kNative_: texts the browser draws
// (kN1Native10b), both in tests/test_n1_10b_texts.inc. One entry per line: "English":"French",  (comma also after the last).
// Key byte for byte, no key twice in an array. Keep every <1> </1> <1/> with the same numbers, well nested; they may move.
// In kNative_ a <1/> is a value put in as it is (name, count). Escape " as \" and \ as \\. Write & as &amp;, a literal < as &lt;.
// A piece is at most 12 KB: after about 50 lines close it with )HXI18N", and open the next with R"HXI18N( . Never </script.
// Leave out of kMore_ (never matched): texts with a.example, "2.8.0", "all 0 websites?"; * texts are in ui_i18n_fr_extra.hpp. UPPER CASE stays upper case.
// Keep the entries already there as they are: the tests compare some of them word for word.
// Tone: "vous". Quotes « … », space before : ; ? !. Names stay: PEROW, Driftline, Tor, goudp, horeyeus.com, Ctrl.
// Terms: Paramètres, onglet, onglet isolé, onglet Tor, fenêtre, favoris, barre des favoris, liste de lecture, Historique,
//   Téléchargements, barre d'adresse, page d'accueil, extensions, raccourcis, mode lecture, fenêtres pop-up, marché.

namespace horeyeus::ui_i18n_data {

inline const char* const kMore_fr[] = {
R"HXI18N(
"About PEROW":"À propos de PEROW",
"Check for updates":"Rechercher des mises à jour",
"Copying did not work. Press Ctrl+C to copy the selected text.":"La copie a échoué. Appuyez sur Ctrl+C pour copier le texte sélectionné.",
"Delete browsing data":"Supprimer les données de navigation",
"Last hour":"Dernière heure",
"Select all":"Tout sélectionner",
"0 selected":"0 sélectionné",
"Search settings":"Rechercher dans les paramètres",
"General":"Général",
"Appearance":"Apparence",
"Bookmarks bar":"Barre des favoris",
"Reading list":"Liste de lecture",
"Isolated tab":"Onglet isolé",
"Try again":"Réessayer",
"No downloads yet":"Aucun téléchargement pour le moment",
"Nothing found for “<1></1>”":"Aucun résultat pour « <1></1> »",
"View two tabs side by side (Ctrl+\\)":"Afficher deux onglets côte à côte (Ctrl+\\)",
"Press <1/>+<2/>+<3/> on a page to save it here.":"Appuyez sur <1/>+<2/>+<3/> sur une page pour l’enregistrer ici.",
"<1/>Find someone":"<1/>Trouver quelqu’un",
"Try another word, or look through <1>all pages</1> or <2>Settings</2>.":"Essayez un autre mot, ou parcourez <1>toutes les pages</1> ou les <2>Paramètres</2>.",
)HXI18N",
nullptr};

inline const char* const kNative_fr[] = {
R"HXI18N(
"TAB PINNED":"ONGLET ÉPINGLÉ",
"Restored <1/> tabs":"<1/> onglets restaurés",
"Stay signed in on <1/>":"Rester connecté sur <1/>",
"<1/> wants to use your camera":"<1/> veut utiliser votre caméra",
"Checking &amp; downloading PEROW updates...":"Recherche et téléchargement des mises à jour de PEROW...",
"Add search keyword \"<1/>\" for <2/>? Then type \"<3/> words\" in the address bar.":"Ajouter le mot-clé « <1/> » pour <2/> ? Saisissez ensuite « <3/> mots » dans la barre d’adresse.",
"<1/> of <2/>":"<1/> sur <2/>",
"Forget <1/>?":"Oublier <1/> ?",
"Remember for this site":"Mémoriser pour ce site",
"Paste and go":"Coller et ouvrir",
"Match case":"Respecter la casse",
"Forgot <1/>: <2/> history entries removed.":"<1/> oublié : <2/> entrées d’historique supprimées.",
"PEROW is up to date.":"PEROW est à jour.",
)HXI18N",
nullptr};

} // namespace horeyeus::ui_i18n_data
