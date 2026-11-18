#pragma once

#include "automation.hpp"
#include <functional>

namespace graphics_ui::platform_input {

using ImeReader = std::function<std::optional<std::u16string>(HWND, DWORD)>;
std::optional<std::u16string> read_imm_text(HWND hwnd, DWORD index);

struct MessageCounts {
    unsigned gained_focus{}, lost_focus{}, capture_changed{}, ime_start{}, ime_update{}, ime_result{}, ime_end{},
        ime_rejected{}, automation_requests{};
};

class Window {
    HWND hwnd_{};
    Input model_;
    std::shared_ptr<Automation> automation_ = std::make_shared<Automation>();
    ImeReader reader_;
    std::optional<ImeTicket> ticket_;
    char16_t high_surrogate_{};
    bool dispatch_failed_{};
    MessageCounts counts_;

    void sync_capture();
    void sync_input();
    void ime_change(LPARAM flags);
    void character(char16_t unit);
    LRESULT handle(UINT msg, WPARAM w, LPARAM l);
    static LRESULT CALLBACK procedure(HWND hwnd, UINT msg, WPARAM w, LPARAM l) noexcept;

public:
    Window(std::vector<Node> nodes, ImeReader reader = read_imm_text);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    HWND hwnd() const { return hwnd_; }
    const Input& model() const { return model_; }
    const MessageCounts& counts() const { return counts_; }
    const std::shared_ptr<Automation>& automation() const { return automation_; }
    bool dispatch_failed() const { return dispatch_failed_; }
    void replace(std::vector<Node> nodes);
};

} // namespace graphics_ui::platform_input
