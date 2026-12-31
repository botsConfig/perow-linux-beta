#pragma once
// French page texts beyond the generated dictionary. Keys: the texts in tests/test_n1_10b_texts.inc, byte for byte.
// One entry per line in a piece: "English":"French",  (comma also after the last one). No key twice.
// Keep every <1> </1> <1/> with the same numbers, well nested; they may move. Escape " as \" and \ as \\.
// Write & as &amp; and a literal < as &lt;. No line break inside a text; never </script or )HXI18N.
// A piece is at most 12 KB: after about 50 lines close it with )HXI18N", and open the next with R"HXI18N(
// Leave out (never matched): texts with a.example, "2.8.0", "all 0 websites?"; * texts are in ui_i18n_fr_extra.hpp.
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

} // namespace horeyeus::ui_i18n_data
