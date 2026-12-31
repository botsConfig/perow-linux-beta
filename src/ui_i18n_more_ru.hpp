#pragma once
// Russian page texts beyond the generated dictionary. Keys: the texts in tests/test_n1_10b_texts.inc, byte for byte.
// One entry per line in a piece: "English":"Russian",  (comma also after the last one). No key twice.
// Keep every <1> </1> <1/> with the same numbers, well nested; they may move. Escape " as \" and \ as \\.
// Write & as &amp; and a literal < as &lt;. No line break inside a text; never </script or )HXI18N.
// A piece is at most 12 KB: after about 50 lines close it with )HXI18N", and open the next with R"HXI18N(
// Leave out (never matched): texts with a.example, "2.8.0", "all 0 websites?".
// Tone: formal ("вы"). Quotes «…». Names stay: PEROW, Driftline, Tor, goudp, horeyeus.com, Ctrl, Shift.
// Terms: Настройки, вкладка, изолированная вкладка, вкладка Tor, окно, закладки, панель закладок, список чтения, История,
//   Загрузки, адресная строка, начальная страница, расширения, сочетания клавиш, режим чтения, всплывающие окна, магазин.

namespace horeyeus::ui_i18n_data {

inline const char* const kMore_ru[] = {
R"HXI18N(
"About PEROW":"О PEROW",
"Check for updates":"Проверить обновления",
"Copying did not work. Press Ctrl+C to copy the selected text.":"Не удалось скопировать. Нажмите Ctrl+C, чтобы скопировать выделенный текст.",
"Delete browsing data":"Удаление данных просмотров",
"Last hour":"За последний час",
"Select all":"Выбрать все",
"0 selected":"Выбрано: 0",
"Search settings":"Поиск по настройкам",
"General":"Общие",
"Appearance":"Внешний вид",
"Bookmarks bar":"Панель закладок",
"Reading list":"Список чтения",
"Isolated tab":"Изолированная вкладка",
"Try again":"Повторить",
"No downloads yet":"Загрузок пока нет",
"Nothing found for “<1></1>”":"Ничего не найдено по запросу «<1></1>»",
"View two tabs side by side (Ctrl+\\)":"Показать две вкладки рядом (Ctrl+\\)",
"Press <1/>+<2/>+<3/> on a page to save it here.":"Нажмите <1/>+<2/>+<3/> на странице, чтобы сохранить её здесь.",
"<1/>Find someone":"<1/>Найти пользователя",
"Try another word, or look through <1>all pages</1> or <2>Settings</2>.":"Попробуйте другое слово или посмотрите <1>все страницы</1> или <2>Настройки</2>.",
)HXI18N",
nullptr};

} // namespace horeyeus::ui_i18n_data
