// The video tools on Windows (by roman a. s. arco): the video fills the tab, repeats, or gives its current picture.
// The page scripts and the checks on what they hand back are in video_tools.hpp. Members of BrowserApp::Impl,
// included inside it.
#pragma once

std::set<int> vt_filled;  // tabs whose video fills them, so that Escape knows there is something to take back

// One script of the video tools in their own world. `done` is not called once the tab or the window is gone.
void vt_eval(WinTab* t, const std::string& script, std::function<void(WinTab*, const std::string&)> done = {}) {
    if (!t || !t->webview || t->goudp_view) return;
    pt_worlds.run(t->webview.Get(), video_tools::kWorld, script,
                  [ia = alive, ta = t->alive, t, done](bool, std::string answer) {
                      if (*ia && *ta && done) done(t, answer);
                  });
}

// goudp:// and go:// pages and built-in pages get no script.
static bool vt_scripted(const WinTab& t) { return !t.goudp_view && !t.internal_doc && video_tools::offered(t.url); }

void vt_say(const std::string& text) {
    if (!text.empty()) set_toast(ui_i18n::say(text));
}

// Puts a video that fills its tab back. True when there was one.
bool vt_leave(WinTab* t) {
    if (!t || !vt_filled.erase(t->id)) return false;
    vt_eval(t, video_tools::unfill_script());
    return true;
}

// A new document or a closed tab: nothing fills it any more.
void vt_forget(const WinTab* t) { vt_filled.erase(t->id); }

bool vt_escape() { return cur && vt_leave(cur); }

// The three video actions (keybinds.hpp).
void vt_run(const std::string& action) {
    WinTab* t = cur;
    if (!t || !t->webview) return;
    if (!vt_scripted(*t)) { vt_say(video_tools::result_text("none")); return; }
    if (action == "video_frame") { vt_save_frame(t); return; }
    vt_eval(t, action == "video_fill" ? video_tools::fill_script() : video_tools::repeat_script(),
            [this](WinTab* x, const std::string& code) {
                if (code == "filled") vt_filled.insert(x->id);
                else if (code == "unfilled") vt_filled.erase(x->id);
                vt_say(video_tools::result_text(code));
            });
}

// ==================== THE PICTURE ====================
fs::path vt_picture_path(const std::string& url) const {
    std::tm when{};
    platform::local_time_safe(std::time(nullptr), when);
    return port::unique_download_path(config.download_folder(platform::downloads_dir()), port::screenshot_file_name(url, when));
}

void vt_save_frame(WinTab* t) {
    vt_eval(t, video_tools::frame_script(), [this, url = t->url](WinTab* x, const std::string& code) {
        video_tools::Rect rect;
        int view_width = 0;
        if (code.rfind("png:", 0) == 0) {
            const std::string bytes = video_tools::decode_png(code.substr(4));
            bool saved = false;
            fs::path dest;
            if (!bytes.empty()) {
                dest = vt_picture_path(url);
                std::ofstream out(dest, std::ios::binary);
                out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
                out.close();
                saved = !out.fail();
            }
            vt_say(saved ? "Picture saved: " + to_utf8(dest.filename().wstring()) : std::string("The picture could not be saved."));
        } else if (video_tools::parse_screen(code, rect, view_width)) {
            vt_save_from_screen(x, rect, view_width, url);
        } else {
            vt_say(video_tools::result_text(code));
        }
    });
}

// The part `page` (page pixels) of a PNG of the whole view, written as a PNG file.
static bool vt_cut_png(const std::string& png, const video_tools::Rect& page, int view_width, const std::wstring& path) {
    ComPtr<IWICImagingFactory> f = wic_factory();
    ComPtr<IWICStream> in, out;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    UINT width = 0, height = 0;
    if (!f || png.empty() || FAILED(f->CreateStream(&in)) ||
        FAILED(in->InitializeFromMemory(reinterpret_cast<BYTE*>(const_cast<char*>(png.data())), static_cast<DWORD>(png.size()))) ||
        FAILED(f->CreateDecoderFromStream(in.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&width, &height))) return false;
    const video_tools::Rect cut = video_tools::crop(page, static_cast<double>(width) / view_width,
                                                    static_cast<int>(width), static_cast<int>(height));
    if (cut.w <= 0 || cut.h <= 0) return false;
    const WICRect part{cut.x, cut.y, cut.w, cut.h};
    ComPtr<IWICBitmapClipper> clipper;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> target;
    if (FAILED(f->CreateBitmapClipper(&clipper)) || FAILED(clipper->Initialize(frame.Get(), &part)) ||
        FAILED(f->CreateStream(&out)) || FAILED(out->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) ||
        FAILED(f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
        FAILED(encoder->Initialize(out.Get(), WICBitmapEncoderNoCache)) ||
        FAILED(encoder->CreateNewFrame(&target, nullptr)) || FAILED(target->Initialize(nullptr))) return false;
    return SUCCEEDED(target->WriteSource(clipper.Get(), nullptr)) && SUCCEEDED(target->Commit()) && SUCCEEDED(encoder->Commit());
}

// The picture from the screen, for a video the site does not let a script read.
void vt_save_from_screen(WinTab* t, const video_tools::Rect& rect, int view_width, const std::string& url) {
    const std::string failed = "The picture could not be saved.";
    ComPtr<IStream> shot;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &shot)) || !shot) { vt_say(failed); return; }
    const HRESULT started = t->webview->CapturePreview(
        COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, shot.Get(),
        Callback<ICoreWebView2CapturePreviewCompletedHandler>(
            [this, ia = alive, shot, rect, view_width, url, failed](HRESULT hr) -> HRESULT {
                if (!*ia) return S_OK;
                const fs::path dest = vt_picture_path(url);
                if (SUCCEEDED(hr) && vt_cut_png(stream_bytes(shot.Get(), video_tools::kMaxPng), rect, view_width, dest.wstring())) {
                    vt_say("Picture saved in the size shown on the page: " + to_utf8(dest.filename().wstring()));
                } else {
                    std::error_code ec;
                    fs::remove(dest, ec);
                    vt_say(failed);
                }
                return S_OK;
            }).Get());
    if (FAILED(started)) vt_say(failed);
}
