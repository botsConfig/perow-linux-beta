#pragma once
// The flag that asynchronous callbacks test before they touch the app.

#include <atomic>
#include <memory>

namespace horeyeus {

inline std::shared_ptr<std::atomic<bool>>& app_alive_flag() {
    static auto* flag = new std::shared_ptr<std::atomic<bool>>(std::make_shared<std::atomic<bool>>(true));
    return *flag;
}

}  // namespace horeyeus
