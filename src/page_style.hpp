#pragma once
// PEROW shared stylesheet for the built-in perow:// pages (by roman a. s. arco).
//
// page_vars_css(pal)  - only the CSS variables (for pages with their own dense layout, e.g. Notes)
// page_base_css(pal)  - variables + shared components: .page .page-head .section .card .row .switch
//                       .segmented .btn .btn-primary .btn-ghost .input .pill .tile
//
// Design tokens: Inter (fallback Cantarell, Noto Sans, DejaVu Sans, system-ui); type 13 caption / 14 body / 16 card+section titles / 24 page title / 40 home greeting; weights 400/500/600, 700 for h1 and h2; 4px grid (--s1..--s8); radii 8 rows, 12 popups, 16 cards, 999 buttons, fields and pills; motion 120ms hover, 160-180ms enter, only under prefers-reduced-motion:no-preference. Colours always come from the active palette.
//
// Corner styles (corner_style.hpp) are injected after this sheet with !important and target the class
// name patterns btn / card / pill / chip / tile plus button/input/select/textarea, so those names are
// kept for every shared component.

#include "config.hpp"
#include "page_art.hpp"

#include <algorithm>
#include <string>

namespace horeyeus {

// ==================== FONT AND VARIABLES ====================
inline const char* page_font_stack() {
    return "Inter,Cantarell,'Noto Sans','DejaVu Sans',system-ui,sans-serif";
}

inline std::string page_vars_css(const ThemePalette& in) {
    const ThemePalette p = with_derived_colors(in);
    std::string c = ":root{--bg:" + p.bg + ";--bar:" + p.bar + ";--panel:" + p.panel + ";--card:" + p.card + ";--fg:" + p.fg +
                    ";--muted:" + p.muted + ";--border:" + p.border + ";--strong:" + p.strong + ";--accent:" + p.accent +
                    ";--accent-fg:" + p.accent_fg + ";--ok:" + p.ok + ";--on-ok:" + p.on_ok + ";--info:" + p.info +
                    ";--danger:" + p.danger + ";--on-danger:" + p.on_danger + ";--tor:" + p.tor +
                    ";--strip:" + p.strip + ";--on-strip:" + p.on_strip + ";--field:" + p.field + ";--tile:" + p.tile +
                    ";--tile-fg:" + p.tile_fg + ";--circle:" + p.circle + ";--halo:" + p.halo + ";--accent-text:" + p.accent_text +
                    ";--focus:" + p.focus +
                    ";--font:" + page_font_stack() + ";--r-ctl:8px;--r-card:12px;--r-pill:999px;--ease-hover:120ms;--ease-pop:160ms;--s1:4px;--s2:8px;--s3:12px;--s4:16px;--s5:24px;--s6:32px;--s7:48px;--s8:64px;--t-cap:13px;--t-body:14px;--t-lead:16px;--t-h3:20px;--t-h2:24px;--t-h1:32px;--t-hero:40px;--r-sm:8px;--r-md:12px;--r-lg:16px;--e1:0 1px 2px color-mix(in srgb,var(--strong) 30%,transparent);--e2:0 8px 24px color-mix(in srgb,var(--strong) 28%,transparent);--m-fast:120ms;--m-base:180ms;--m-slow:240ms;--ease-out:cubic-bezier(.2,.8,.2,1);--ease-in:cubic-bezier(.4,0,1,1);--glow:color-mix(in srgb,var(--accent) 24%,transparent);" +
                    "color-scheme:" + (p.is_light ? "light" : "dark") + "}";
    return c;
}

// ==================== MOTION ====================
// Motion for every built-in page: page enter, section fade, 120ms hover/press transitions, 160ms switch knob.
// Wrapped in prefers-reduced-motion:no-preference so reduced-motion users get none. Pages with their own
// dense layout (Notes) append it after page_vars_css.
inline const char* page_motion_css() {
    return R"CSS(
@media (prefers-reduced-motion:no-preference){
@keyframes hy-in{from{opacity:0;transform:translateY(4px)}to{opacity:1;transform:none}}
body{animation:hy-in 180ms ease-out}
.sec.active{animation:hy-in 160ms ease-out}
html.hy-noenter body,html.hy-noenter .sec.active{animation:none}
@keyframes hy-fade{from{opacity:0}to{opacity:1}}
.dlp:not([hidden]){animation:hy-fade 160ms ease-out}
.dlp:not([hidden]) .dlp-card{animation:hy-in 160ms ease-out}
.btn,.btn-sm,.tile,.tile-icon,.tile-label,.card,.row,.item,.navlink,.theme-tile,.ext-item,.segmented>*,.pill,.badge,input,select,textarea,.switch .track{transition:background-color 120ms ease-out,color 120ms ease-out,border-color 120ms ease-out,transform 120ms ease-out,box-shadow 120ms ease-out,opacity 120ms ease-out}
.switch .track::after{transition:transform 160ms ease-out,background-color 120ms ease-out}
.btn:active,.tile:active{transform:scale(.98)}
@keyframes hy-pop{from{opacity:0;transform:scale(.92)}to{opacity:1;transform:none}}
.hy-pop{animation:hy-pop var(--m-slow) var(--ease-out) both}
.btn-primary:hover,.go:hover{box-shadow:0 0 0 4px var(--glow)}
.toast:not([hidden]){animation:hy-in 180ms ease-out}
}
)CSS";
}

// ==================== COLOUR MATHS ====================
// Contrast helpers for the page colours (used by the tests).
namespace outline_detail {
inline int hex_digit(char x) {
    if (x >= '0' && x <= '9') return x - '0';
    if (x >= 'A' && x <= 'F') return x - 'A' + 10;
    if (x >= 'a' && x <= 'f') return x - 'a' + 10;
    return 0;
}

// Channel c (0..2) of a #RRGGBB colour; a malformed colour counts as black.
inline double hex_channel(const std::string& hex, std::size_t c) {
    if (hex.size() != 7 || hex[0] != '#') return 0.0;
    const std::size_t i = 1 + 2 * c;
    return hex_digit(hex[i]) * 16 + hex_digit(hex[i + 1]);
}

// fg at alpha a over bg, as #RRGGBB.
inline std::string mix_hex(const std::string& fg, const std::string& bg, double a) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out = "#";
    for (std::size_t c = 0; c < 3; ++c) {
        const int v = static_cast<int>(hex_channel(fg, c) * a + hex_channel(bg, c) * (1.0 - a) + 0.5);
        out.push_back(kHex[(v >> 4) & 0xF]);
        out.push_back(kHex[v & 0xF]);
    }
    return out;
}

// WCAG contrast ratio between two colours (hex_rel_luminance tolerates malformed input).
inline double contrast_ratio(const std::string& a, const std::string& b) {
    const double la = hex_rel_luminance(a), lb = hex_rel_luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}
}  // namespace outline_detail

// Appended by pages that paint their own artwork or picture behind the page: nothing else is drawn behind them.
inline const char* page_outline_off_css() { return "html::before{content:none}"; }

// ==================== BASE COMPONENT CSS ====================
inline std::string page_base_css(const ThemePalette& pal) {
    std::string css = page_vars_css(pal);
    css += R"CSS(
*{box-sizing:border-box}
html{scroll-behavior:auto}
body{margin:0;background:var(--bg);color:var(--fg);font:400 14px/1.5 var(--font);-webkit-font-smoothing:antialiased}
a{color:var(--accent-text)}
code,kbd{font:13px ui-monospace,'DejaVu Sans Mono',monospace}
kbd{border-radius:4px;padding:0 4px;background:var(--card)}
h1,h2{margin:0;font-weight:700}
h3{margin:0;font-weight:600}
:focus-visible{outline:2px solid var(--focus);outline-offset:2px}
[hidden]{display:none!important}
.sr-only{position:absolute;width:1px;height:1px;padding:0;margin:-1px;overflow:hidden;clip:rect(0,0,0,0);white-space:nowrap;border:0}
.muted{color:var(--muted);font-size:13px}
p.muted{line-height:1.5}
.page,.wrap{max-width:960px;margin:0 auto;padding:32px}
.page-head,.top{display:flex;justify-content:space-between;align-items:center;flex-wrap:wrap;gap:16px;margin-bottom:24px}
.page-head h1,.top h1{font-size:24px;line-height:1.2;font-weight:700}
.page-head p,.page-head .muted,.top .muted{margin:4px 0 0;font-size:13px;color:var(--muted)}
.brand{display:flex;align-items:center;gap:16px;min-width:0;flex:1 1 320px}.brand>div{min-width:0}.brand .art{flex:none;width:112px}
.eyebrow{font-size:13px;color:var(--muted)}
.actions{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
.section{margin-top:24px}
.section>h2,.section-title{font-size:16px;font-weight:700;line-height:1.3;margin:0 0 12px}
.card{background:var(--panel);border:0;border-radius:var(--r-lg);padding:24px;margin-bottom:24px}
.card .card,.row .card{background:var(--card)}
.card>h2,.card>.card-title{font-size:16px;font-weight:700;line-height:1.3;margin:0 0 12px;color:var(--fg)}
.card>h2+.muted,.card>.card-title+.muted{margin:-8px 0 12px}
details.card>summary{cursor:pointer;font-size:16px;font-weight:600;list-style-position:inside}
details.card[open]>summary{margin-bottom:12px}
details.card>summary::marker{font-size:.7em;color:var(--muted)}
.row{display:flex;align-items:center;justify-content:space-between;gap:16px;padding:12px 0;min-height:64px}
.row>div:first-child,.row-text{min-width:0;flex:1 1 220px}
.row strong,.row-title{font-size:14px;font-weight:500}
.row-title,.row-desc{display:block}
.row-desc{font-size:13px;color:var(--muted)}
.row-ctl{display:flex;gap:8px;flex-wrap:wrap;align-items:center;justify-content:flex-end}
.grid-2{display:grid;grid-template-columns:repeat(auto-fit,minmax(260px,1fr));gap:16px}
.switch{position:relative;display:inline-block;width:40px;height:24px;flex:none;vertical-align:middle}
.switch input{position:absolute;inset:0;width:100%;height:100%;margin:0;opacity:0;cursor:pointer;z-index:1}
.switch .track{position:absolute;inset:0;border-radius:999px;background:transparent;border:2px solid var(--muted)}
.switch .track::after{content:"";position:absolute;top:3px;left:3px;width:14px;height:14px;border-radius:50%;background:var(--muted);transform:translateX(0)}
.switch input:checked+.track{background:var(--accent);border-color:var(--accent)}
.switch input:checked+.track::after{transform:translateX(16px);background:var(--accent-fg)}
.switch input:focus-visible+.track{outline:2px solid var(--focus);outline-offset:2px}
.switch input:disabled{cursor:not-allowed}.switch input:disabled+.track{opacity:.5}
.segmented{display:inline-flex;flex-wrap:wrap;gap:2px;padding:2px;border:0;border-radius:999px;background:var(--field)}
.segmented>button,.segmented>label,.segmented>a{display:inline-flex;align-items:center;justify-content:center;min-height:36px;padding:0 12px;border:0;border-radius:999px;background:transparent;color:var(--fg);font:500 14px var(--font);cursor:pointer;text-decoration:none;position:relative}
.segmented>label input{position:absolute;opacity:0;pointer-events:none}
.segmented>.on,.segmented>[aria-pressed=true],.segmented>[aria-current=true],.segmented>label:has(input:checked){background:var(--accent);color:var(--accent-fg)}
.segmented>label:has(input:focus-visible){outline:2px solid var(--focus);outline-offset:2px}
.btn{display:inline-flex;align-items:center;justify-content:center;gap:8px;min-height:40px;padding:0 16px;border:0;border-radius:var(--r-pill);background:var(--card);color:var(--fg);font:500 14px var(--font);text-decoration:none;cursor:pointer;white-space:nowrap}
.btn:hover{background:color-mix(in srgb,var(--fg) 8%,var(--card))}
.btn:disabled,.btn[aria-disabled=true]{cursor:default;opacity:.6}
.btn-primary,.btn-gold,.btn-accent,.btn.on{background:var(--accent);border-color:var(--accent);color:var(--accent-fg)}
.btn-primary:hover,.btn-gold:hover,.btn-accent:hover,.btn.on:hover{background:var(--accent);border-color:var(--accent);filter:brightness(1.08)}
.btn-ghost{background:transparent}
.btn-ghost:hover{background:var(--card)}
.btn-ok{color:var(--ok)}
.btn-ok:hover{background:var(--ok);color:var(--on-ok);border-color:var(--ok)}
.btn-del,.btn-danger{color:var(--danger)}
.btn-del:hover,.btn-danger:hover{background:var(--danger);color:var(--on-danger);border-color:var(--danger)}
.btn-del:disabled,.btn-danger:disabled{background:var(--card);color:var(--fg)}
.btn-sm{min-height:32px;padding:0 12px;font-size:13px}
.input,input[type=text],input[type=search],input[type=password],input[type=url],input[type=number],input:not([type]),select,textarea{width:100%;min-height:40px;padding:8px 12px;border:0;border-radius:var(--r-pill);background:var(--field);color:var(--fg);font:400 14px var(--font)}
select{appearance:none;-webkit-appearance:none;width:auto;max-width:100%;padding:0 36px 0 12px;line-height:40px;cursor:pointer;background-image:linear-gradient(45deg,transparent 50%,var(--muted) 50%),linear-gradient(135deg,var(--muted) 50%,transparent 50%);background-position:calc(100% - 19px) 50%,calc(100% - 14px) 50%;background-size:5px 5px,5px 5px;background-repeat:no-repeat}select:hover{background-color:color-mix(in srgb,var(--fg) 4%,var(--field))}.field select{width:100%}
.ni{flex:none}
.input{font-size:16px;min-height:40px}
::placeholder{color:var(--muted);opacity:1}
textarea{min-height:92px;border-radius:var(--r-md);resize:vertical;font:13px ui-monospace,'DejaVu Sans Mono',monospace}
.input:focus,input:focus,select:focus,textarea:focus{outline:none;box-shadow:0 0 0 2px var(--focus)}
input[type=checkbox],input[type=radio]{accent-color:var(--accent);width:16px;height:16px;margin:0}
input[type=color]{width:36px;height:36px;padding:2px;border:1px solid var(--border);border-radius:var(--r-ctl);background:var(--bg)}
.pill,.badge{display:inline-flex;align-items:center;gap:4px;min-height:20px;padding:0 8px;border:0;border-radius:999px;background:var(--card);color:var(--muted);font-size:13px;font-weight:500}
.pill.ok,.badge-ok{color:var(--fg)}.pill.ok::before,.badge-ok::before{content:"";width:6px;height:6px;border-radius:50%;background:var(--ok)}
.pill.accent,.badge-acc{color:var(--accent-text)}
.pill.danger{color:var(--danger)}
.tile{display:flex;flex-direction:column;align-items:center;gap:8px;width:80px;color:var(--fg);text-decoration:none;font-size:13px}
.tile-icon{display:grid;place-items:center;width:64px;height:64px;border-radius:50%;background:var(--tile);border:0;color:var(--tile-fg);font-size:24px;font-weight:600}
.tile-label{max-width:80px;display:-webkit-box;-webkit-box-orient:vertical;-webkit-line-clamp:2;line-clamp:2;overflow:hidden;text-overflow:ellipsis;overflow-wrap:anywhere;text-align:center;color:var(--muted)}
.hl .tile-icon{border-radius:var(--r-card)}
.tile:hover .tile-icon{box-shadow:0 0 0 2px var(--accent)}
.pbar{height:8px;width:100%;background:var(--field);border-radius:999px;overflow:hidden;margin:8px 0 4px}
.pfill{height:100%;background:var(--accent)}
footer{margin-top:32px;padding-top:16px;display:flex;justify-content:space-between;flex-wrap:wrap;gap:8px;font-size:13px;color:var(--muted)}
.creator-arch{height:auto;opacity:.75;width:150px;max-width:100%;shape-rendering:auto}
.empty{display:flex;flex-direction:column;align-items:center;gap:8px;padding:48px 16px;text-align:center;border-radius:var(--r-card)}.empty-title{margin:0;font-size:16px;font-weight:600;color:var(--fg)}.empty .muted{margin:0;max-width:48ch}.art{display:block;max-width:100%;height:auto;pointer-events:none;user-select:none}.ki{flex:none;width:20px;height:20px}.h-ico{display:flex;align-items:center;gap:8px}.h-ico .ki{color:var(--accent-text)}.art-split{display:flex;align-items:center;gap:24px}.art-split>.art{flex:none;width:180px}.art-split>div{flex:1;min-width:0}
.toast{position:fixed;right:24px;bottom:24px;z-index:50;display:flex;align-items:center;gap:8px;min-height:40px;padding:8px 16px;background:var(--panel);color:var(--fg);border:0;border-radius:var(--r-card);box-shadow:var(--e2);font:500 14px var(--font)}.toast .tick{color:var(--ok);font-weight:600}
@media(max-width:640px){.page,.wrap{padding:16px}.brand .art{width:72px}.art-split{flex-direction:column;align-items:stretch}.art-split>.art{align-self:center}}
)CSS";
    const ThemePalette p = with_derived_colors(pal);
    if (p.is_light) css += ".card{box-shadow:0 1px 3px rgba(27,24,48,.08)}\n";
    // High contrast of the desktop: inputs and cards get an edge. Last, so that it wins over the shadow above.
    css += "@media (prefers-contrast:more){.input,input,textarea,select,.card{box-shadow:inset 0 0 0 1px var(--muted)}}\n";
    css += page_motion_css();
    return css;
}

// A question in a row (".confirm.show"): Tab and Shift+Tab stay on its buttons. Escape is each page's own.
// WebKitGTK names Shift+Tab "Unidentified"; its keyCode is 9.
inline const char* question_keys_js() {
    return "document.addEventListener('keydown',function(e){"
           "if((e.key!=='Tab'&&e.keyCode!==9)||e.ctrlKey||e.altKey||e.metaKey||!e.target.closest)return;var c=e.target.closest('.confirm.show');if(!c)return;"
           "var b=Array.prototype.filter.call(c.querySelectorAll('button,input,select,a[href]'),function(x){return !x.disabled&&x.offsetParent;});"
           "if(b.length<2)return;e.preventDefault();b[(b.indexOf(e.target)+(e.shiftKey?b.length-1:1))%b.length].focus({focusVisible:true});});";
}

} // namespace horeyeus
