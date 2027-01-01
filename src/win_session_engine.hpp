#pragma once
// Windows: notes the processes of the WebView2 engine while it still answers (see win_session_data.hpp).
#if defined(_WIN32)

#include "win_session_data.hpp"

#include <WebView2.h>
#include <wrl.h>

namespace horeyeus::win_session {

inline void note_environment(ICoreWebView2Environment* env) {
    using Microsoft::WRL::ComPtr;
    ComPtr<ICoreWebView2Environment> base(env);
    ComPtr<ICoreWebView2Environment8> with_list;
    ComPtr<ICoreWebView2ProcessInfoCollection> list;
    if (!env || FAILED(base.As(&with_list)) || !with_list || FAILED(with_list->GetProcessInfos(&list)) || !list) return;
    UINT count = 0;
    list->get_Count(&count);
    for (UINT i = 0; i < count; ++i) {
        ComPtr<ICoreWebView2ProcessInfo> info;
        INT32 pid = 0;
        if (SUCCEEDED(list->GetValueAtIndex(i, &info)) && info && SUCCEEDED(info->get_ProcessId(&pid)) && pid > 0)
            engine().add(static_cast<DWORD>(pid));
    }
}

inline void note_view(ICoreWebView2* view) {
    UINT32 pid = 0;
    if (view && SUCCEEDED(view->get_BrowserProcessId(&pid))) engine().add(pid);
}

} // namespace horeyeus::win_session

#endif // defined(_WIN32)
