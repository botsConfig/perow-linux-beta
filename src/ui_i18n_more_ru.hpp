#pragma once
// Russian beyond the generated dictionary. kMore_: page texts (table kN1Texts10b), kNative_: texts the browser draws
// (kN1Native10b), both in tests/test_n1_10b_texts.inc. One entry per line: "English":"Russian",  (comma also after the last).
// Key byte for byte, no key twice in an array. Keep every <1> </1> <1/> with the same numbers, well nested; they may move.
// In kNative_ a <1/> is a value put in as it is (name, count). Escape " as \" and \ as \\. Write & as &amp;, a literal < as &lt;.
// A piece is at most 12 KB: after about 50 lines close it with )HXI18N", and open the next with R"HXI18N( . Never </script.
// Leave out of kMore_ (never matched): texts with a.example, "2.8.0", "all 0 websites?". UPPER CASE stays upper case.
// Keep the entries already there as they are: the tests compare some of them word for word.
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

inline const char* const kNative_ru[] = {
R"HXI18N(
"TAB PINNED":"ВКЛАДКА ЗАКРЕПЛЕНА",
"Restored <1/> tabs":"Восстановлено вкладок: <1/>",
"Stay signed in on <1/>":"Не выходить из учётной записи на <1/>",
"<1/> wants to use your camera":"<1/> запрашивает доступ к вашей камере",
"Checking &amp; downloading PEROW updates...":"Поиск и загрузка обновлений PEROW...",
"Add search keyword \"<1/>\" for <2/>? Then type \"<3/> words\" in the address bar.":"Добавить поисковое сокращение «<1/>» для <2/>? Затем вводите «<3/> слова» в адресной строке.",
"<1/> of <2/>":"<1/> из <2/>",
"Forget <1/>?":"Забыть <1/>?",
"Remember for this site":"Запомнить для этого сайта",
"Paste and go":"Вставить и перейти",
"Match case":"С учётом регистра",
"Forgot <1/>: <2/> history entries removed.":"Сайт <1/> забыт, удалено записей истории: <2/>.",
"PEROW is up to date.":"Установлена последняя версия PEROW.",
)HXI18N",
nullptr};

} // namespace horeyeus::ui_i18n_data
