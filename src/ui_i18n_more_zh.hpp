#pragma once
// Simplified Chinese beyond the generated dictionary. kMore_: page texts (table kN1Texts10b), kNative_: texts the browser draws
// (kN1Native10b), both in tests/test_n1_10b_texts.inc. One entry per line: "English":"Simplified Chinese",  (comma also after the last).
// Key byte for byte, no key twice in an array. Keep every <1> </1> <1/> with the same numbers, well nested; they may move.
// In kNative_ a <1/> is a value put in as it is (name, count). Escape " as \" and \ as \\. Write & as &amp;, a literal < as &lt;.
// A piece is at most 12 KB: after about 50 lines close it with )HXI18N", and open the next with R"HXI18N( . Never </script.
// Leave out of kMore_ (never matched): texts with a.example, "2.8.0", "all 0 websites?". UPPER CASE stays upper case.
// Keep the entries already there as they are: the tests compare some of them word for word.
// Tone: short and plain. Quotes “…”, full-width punctuation. Names stay: PEROW, Driftline, Tor, goudp, horeyeus.com, Ctrl.
// Terms: 设置, 标签页, 隔离标签页, Tor 标签页, 窗口, 书签, 书签栏, 阅读列表, 历史记录, 下载, 地址栏, 起始页, 扩展, 快捷键,
//   阅读模式, 弹窗, 默认浏览器, 跟踪器, 过滤列表, 缓存, Cookie, 密码, 市场, 换肤 (reskin), 删除, 取消, 保存.

namespace horeyeus::ui_i18n_data {

inline const char* const kMore_zh[] = {
R"HXI18N(
"About PEROW":"关于 PEROW",
"Check for updates":"检查更新",
"Copying did not work. Press Ctrl+C to copy the selected text.":"复制失败。请按 Ctrl+C 复制所选文字。",
"Delete browsing data":"删除浏览数据",
"Last hour":"过去一小时",
"Select all":"全选",
"0 selected":"已选 0 项",
"Search settings":"搜索设置",
"General":"常规",
"Appearance":"外观",
"Bookmarks bar":"书签栏",
"Reading list":"阅读列表",
"Isolated tab":"隔离标签页",
"Try again":"重试",
"No downloads yet":"还没有下载内容",
"Nothing found for “<1></1>”":"找不到与“<1></1>”相关的内容",
"View two tabs side by side (Ctrl+\\)":"并排查看两个标签页 (Ctrl+\\)",
"Press <1/>+<2/>+<3/> on a page to save it here.":"在网页上按 <1/>+<2/>+<3/> 即可保存到这里。",
"<1/>Find someone":"<1/>查找联系人",
"Try another word, or look through <1>all pages</1> or <2>Settings</2>.":"换个词试试，或查看<1>全部页面</1>或<2>设置</2>。",
)HXI18N",
nullptr};

inline const char* const kNative_zh[] = {
R"HXI18N(
"TAB PINNED":"标签页已固定",
"Restored <1/> tabs":"已恢复 <1/> 个标签页",
"Stay signed in on <1/>":"在 <1/> 上保持登录",
"<1/> wants to use your camera":"<1/> 想使用你的摄像头",
"Checking &amp; downloading PEROW updates...":"正在检查并下载 PEROW 更新...",
"Add search keyword \"<1/>\" for <2/>? Then type \"<3/> words\" in the address bar.":"为 <2/> 添加搜索关键字“<1/>”？之后在地址栏输入“<3/> 关键词”即可。",
"<1/> of <2/>":"第 <1/> 项，共 <2/> 项",
"Forget <1/>?":"忘记 <1/>？",
"Remember for this site":"记住此网站的选择",
"Paste and go":"粘贴并访问",
"Match case":"区分大小写",
"Forgot <1/>: <2/> history entries removed.":"已忘记 <1/>：删除了 <2/> 条历史记录。",
"PEROW is up to date.":"PEROW 已是最新版本。",
)HXI18N",
nullptr};

} // namespace horeyeus::ui_i18n_data
