# PEROW Linux beta releases

## beta-2.9.0-1 (2026-12-31)

New
- Secure connections only: a switch in Settings under Privacy and security. PEROW opens websites with https and asks before it opens one without protection. You can allow a website once or always.
- PEROW offers to save your passwords: after you sign in, a bar offers "Save" and "Never for this site", or "Update" when a password has changed. It asks only when the form belongs to the page itself, never in isolated or Tor tabs.
- More say about your privacy: PEROW tells websites not to sell or share your data, can hide cookie banners, and can switch the blocking off for a single website that needs it.
- Camera, microphone and screen in use: a bar shows which website is using them, with Pause and Stop. "Block" in Page info ends it at once.
- Highlights: mark text on a page with Ctrl+Alt+G, add a note and a colour, and find everything again on one page. The marks are still there after a restart.
- Reading aids for websites: stronger contrast, more space, underlined links, a clear keyboard frame, less motion and a reading line. Single websites can be left alone.
- Video and pictures: fill the tab with a video (Ctrl+Alt+V), repeat it or save a picture of it. "Pictures on this page" saves the ones you tick.
- Find with a list: Ctrl+Alt+J shows every match with its sentence. Click one to jump there.

Fixed
- Privacy and permissions: "Block" now really blocks messages, also after a one-time "Allow" and in other windows. "Strict third-party tracker blocking" works on Linux now, pop-ups always show their present address, and "Not secure" is red.
- Settings, languages and safety: a change in one window counts in all of them. German, Spanish, French, Russian and Chinese now cover menus, bars, messages and pages. Your settings survive a power cut, and PEROW no longer closes at the start when the accessibility service of the system does not answer.

## beta-2.8.0-1 (2026-12-27)

New
- PEROW is the new name of Prowseir: your data and old addresses carry over. Bookmarks, history, settings and saved logins move to the new name at the first start, and links that begin with horeyeus:// or prowseir:// still open.
- Windows and macOS catch up: both now include the features that the 2.7.0 update brought to Linux, for example saved sessions, settings for single sites and the cookies page. Several of the other new things in this list are for Linux first.
- Stay signed in on the sites you choose: "Stay signed in on ..." in the menu keeps the cookies of that website after closing. All other cookies are forgotten, as before.
- Links open beside their page, and closing a tab leads back: tabs opened from a page stand right next to it. "All open tabs" can also be sorted by site, with one button to close a whole group.
- Page info where you can decide: the connection in plain words, and choices for camera, microphone, location, notifications, pop-ups, zoom and reader mode of this site.
- The shortcuts you know: Ctrl+O opens a file, Alt+Home the home page and Ctrl+Shift+O the bookmarks. More everyday commands are in Quick find and can get a key of their own.
- Reader mode that stays the way you set it: text size, line width, font and colours, with a sample in Settings > Tabs and browsing.
- What is stored on this computer: one page shows every kind of data and its size. The cookies page says in plain words which websites remember you.
- Easier to find: "Where is it?" lists the names you know from Chrome and Firefox, and "Settings you changed" takes back one setting at a time.
- A page that did not load comes back by itself: PEROW notices when the network or the website is there again and loads the page once.

Easier to use
- Extensions: a switch for each one, plain words about where it runs, and a question before one is removed. The code is in a part for developers.
- Reading list: "To read" and "Read", one clear button for each page, and Undo after removing one.

Fixed
- Windows no longer undo each other's changes: settings, shortcuts, site settings and the reading list keep what you changed in any open window.
- Reading list with the keyboard: Return on a title opens the page. Before, it only marked the page as read.

## beta-2.6.4-2 (2026-12-26)

New
- Several pages at start-up: mail, calendar and news open by themselves, each in its own tab. The list is kept on your computer and needs no account.
- Email and phone links open the right program: a click on an email address starts a message instead of an error page. PEROW asks before another program opens; email links can also open in Gmail or another web mail.
- Find what you selected: Ctrl+F searches for the selected words, and F3 or Ctrl+G jumps to the next match while you read.
- Name and folder right when you bookmark: the star opens a small window with both. Pressing it again no longer deletes the bookmark.
- A question before closing while files are downloading: a large download is not lost by closing the window.
- See and tidy up saved sessions: tabs, number and age of each session. Rename or replace a session, remove one tab or open just one.
- Keep your history for as long as you say: 7, 30 or 90 days, 1 year, or up to 5000 pages. The pages you visit are forgotten when you close PEROW, unless you choose a time.
- What is new: the About page and the start page tell you what an update brought, and bug reports name the beta release.
- Bookmarks that do not get lost: two windows no longer overwrite each other, and daily backups can be restored from the bookmarks page.
- The sites you really use on the start page: visited sites are ordered by how often you use them, and you choose which sites are shown and how many.

Easier to use
- Downloads page: a click on the file name opens the file, each file has one clear button, and the rest is under "More".
- Keyboard shortcuts: groups and a search, messages right at the shortcut you change, and a question before all shortcuts are replaced.
- Editing a bookmark: one form for name, address, folder and keyword, and mistakes are shown before it closes.

## beta-2.6.4-1 (2026-12-26)

New
- Your own sites on the start page: add, edit, order and keep your own tiles.
- Answers while you type: sums, percentages and unit conversions in the address bar and on the start page, worked out on your computer.
- More search engines in one click: Google, Bing, Ecosia, Qwant and Mojeek without typing an address. DuckDuckGo stays the default.
- "Did you mean" for mistyped addresses: the error page offers the right website or PEROW page, and `perow://pages/` lists every built-in page.
- Privacy check-up: one card in Settings > Privacy says what is on, what is off and what each choice costs, with a button per line.
- About page: version and details on a real page, with one button that copies safe details for a bug report.
- All open tabs on one page: search, close many, close duplicates, copy addresses and save tabs as bookmarks.
- Keep the downloads list: finished and failed downloads are still listed, and can be retried, after a restart. Off by default.
- Never ask me for this: refuse notification, location, camera or microphone requests for all sites at once.
- Manage many bookmarks at once: select, move, open and delete them; rename or remove a folder.

Easier to use
- History page: titles and times instead of raw addresses, and clearing the history asks first.
- Delete browsing data: useful choices are ticked from the start, the consequences are in plain words, and you see the result.
- Site settings: one readable card per site instead of a wide table.

## Before beta-2.6.4-1

- Sharper rendering on Windows scaled displays and macOS Retina screens.
- Import of bookmarks, history and passwords (CSV) from Chrome, Firefox and other browsers; more browsers and their real profile names are found.
- "Switching from another browser?" and "Set up PEROW" cards on the start page.
- An 8-step setup walkthrough.
- Keyboard shortcut presets.
- PEROW can be registered as the default browser on Windows and macOS.
- The window reopens at its last size and place.
- The password vault on Windows and macOS.
- Shortcut labels that match your system.

Earlier: about 200 smaller improvements to tabs, pages and settings (Linux beta).
