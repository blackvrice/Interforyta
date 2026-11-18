#include "win32.hpp"
#include "recording.hpp"
#include <algorithm>
#include <exception>
#include <imm.h>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <wrl/client.h>

namespace graphics_ui::platform_input {
namespace {
using Microsoft::WRL::ComPtr;
using Cases = std::vector<std::string_view>;
constexpr std::u16string_view initial = u"\ucd08\uae30:";
constexpr std::u16string_view korean = u"\ud55c\uae00";
constexpr std::u16string_view final_value = u"\ucd08\uae30:\ud55c\uae00\U0001f642";

void check(bool pass, std::string_view label) {
    if (!pass) throw std::runtime_error(std::string(label));
}
void check_hr(HRESULT hr, std::string_view label) {
    if (FAILED(hr)) throw std::runtime_error(std::string(label) + " HRESULT=" + std::to_string(hr));
}
void check_win(bool pass, std::string_view label) {
    if (!pass) throw std::runtime_error(std::string(label) + " GetLastError=" + std::to_string(GetLastError()));
}

std::vector<Node> fixture() {
    return {
        {1, 0, Role::window, {0, 0, 240, 160}, u"GraphicsUI input"},
        {2, 1, Role::group, {10, 10, 150, 120}, u"Controls"},
        {3, 2, Role::edit, {15, 15, 116, 38}, u"\uc774\ub984", std::u16string(initial), true, true, true},
        {4, 2, Role::button, {85, 22, 105, 38}, u"Drag", {}, true, true, true, true},
        {5, 2, Role::group, {15, 65, 62, 35}, u"Disabled", {}, true, false},
        {6, 5, Role::button, {20, 70, 30, 20}, u"Disabled child", {}, true, true, true},
        {7, 2, Role::group, {80, 65, 60, 20}, u"Hidden", {}, false},
        {8, 7, Role::edit, {82, 65, 40, 20}, u"Hidden child", {}, true, true, true},
        {9, 1, Role::label, {175, 70, 45, 30}, u"Status"},
        {10, 2, Role::edit, {100, 101, 48, 18}, u"Second", {}, true, true, true},
    };
}
std::vector<Node> without_edit() {
    auto nodes = fixture();
    nodes.erase(nodes.begin() + 2);
    return nodes;
}
std::u16string value(const Input& input) {
    for (const auto& item : input.semantics()) if (item.element.id == 3) return item.value.value();
    throw std::runtime_error("Missing edit value");
}
int id(std::optional<Element> element) { return element ? element->id : 0; }
void route(const Input& input, Event event, int receiver, int x = 0, int y = 0, int key = 0) {
    const std::vector<Visit> expected{
        {event, Phase::capture, 1, receiver, x, y, key}, {event, Phase::capture, 2, receiver, x, y, key},
        {event, Phase::target, receiver, receiver, x, y, key}, {event, Phase::bubble, 2, receiver, x, y, key},
        {event, Phase::bubble, 1, receiver, x, y, key},
    };
    check(input.last_route() == expected, "Unexpected capture / target / bubble route");
}

Cases core_cases() {
    Input input;
    input.replace(fixture());
    check(!input.pointer(Event::press, 93, 30) && !input.focus(3), "Inactive window excludes input");
    input.activate(true);
    check(input.pointer(Event::press, 93, 30) && id(input.capture()) == 4 && id(input.focus()) == 4, "Reverse hit order");
    route(input, Event::press, 4, 93, 30);
    check(input.pointer(Event::move, -13, 180), "Captured move outside");
    route(input, Event::move, 4, -13, 180);
    check(input.pointer(Event::release, -13, 180) && !input.capture(), "Captured release outside");
    route(input, Event::release, 4, -13, 180);
    input.pointer(Event::move, 159, 34);
    route(input, Event::move, 4, 159, 34);
    input.pointer(Event::move, 160, 34);
    check(input.last_route() == std::vector{Visit{Event::move, Phase::target, 1, 1, 160, 34, 0}}, "Ancestor clips button");

    check(input.tab(false) && id(input.focus()) == 10 && input.tab(false) && id(input.focus()) == 3,
          "Forward focus wraps and skips hidden and disabled");
    check(input.tab(true) && id(input.focus()) == 10 && input.tab(true) && id(input.focus()) == 4,
          "Reverse focus wraps");
    check(!input.focus(6) && !input.focus(8) && input.key('R'), "Key routes to eligible focus");
    route(input, Event::key, 4, 0, 0, 'R');
    input.pointer(Event::press, 93, 30);
    input.cancel_mode();
    check(!input.capture() && id(input.focus()) == 4, "Cancel releases capture");

    check(input.focus(3), "Focus edit");
    const auto ticket = input.start().value();
    check(input.update(ticket, korean) && input.composition()->pending == korean && value(input) == initial,
          "Pending Unicode is separate from edit value");
    const std::u16string invalid(1, 0xd800);
    check(!input.update(ticket, invalid) && !input.commit(ticket, invalid) && !input.type(u"ordinary") &&
          input.composition()->pending == korean, "Reject malformed Unicode and typing during composition");
    auto duplicate = fixture();
    duplicate.push_back(duplicate.back());
    bool rejected = false;
    try { input.replace(std::move(duplicate)); } catch (const std::invalid_argument&) { rejected = true; }
    check(rejected && input.focus() == ticket.target && input.composition()->pending == korean, "Invalid tree rollback");
    check(input.commit(ticket, u"\ud55c\uae00\U0001f642") && value(input) == final_value &&
          !input.commit(ticket, korean) && !input.end(ticket), "Commit once with a supplementary character");
    const auto cancelled = input.start().value();
    check(input.update(cancelled, u"cancel") && input.end(cancelled) && value(input) == final_value, "End discards pending text");
    const auto full = input.start().value();
    check(!input.commit(full, std::u16string(4096, u'x')) && value(input) == final_value, "Capacity failure preserves checked value");

    Input second;
    second.replace(fixture());
    second.activate(true);
    second.focus(3);
    const auto foreign = second.start().value();
    check(foreign.target != full.target && !second.commit(full, korean) && !input.update(foreign, korean), "Cross-window ticket isolation");
    auto renamed = input.nodes();
    renamed[2].name = u"Renamed";
    input.replace(std::move(renamed));
    check(input.focus() == full.target && input.composition()->ticket == full && value(input) == final_value, "Surviving identity across replace");
    input.replace(without_edit());
    check(!input.focus() && !input.composition() && !input.commit(full, korean), "Removed edit revokes focus and composition");
    input.replace(fixture());
    input.focus(3);
    check(input.focus() != full.target, "Reused id receives a new identity");
    input.pointer(Event::press, 93, 30);
    auto disabled = fixture();
    disabled[1].enabled = false;
    input.replace(disabled);
    check(!input.focus() && !input.capture(), "Disabled ancestor invalidates focus and capture");
    auto semantics = input.semantics();
    std::vector<int> visible;
    for (const auto& item : semantics) visible.push_back(item.element.id);
    const auto& edit = semantics.at(2);
    const auto& button = semantics.at(3);
    check(visible == std::vector{1, 2, 3, 4, 5, 6, 10, 9} &&
          edit.parent == 2 && edit.role == Role::edit && edit.name == u"\uc774\ub984" && edit.value == initial &&
          button.role == Role::button && button.name == u"Drag" && !button.value && button.bounds == Rect{85, 22, 75, 38} &&
          !edit.enabled && !edit.focusable && !edit.focused, "Semantic hierarchy and effective properties");
    return {"pointer-route-and-clip", "focus-key-and-wrap", "capture-outside-and-cancel", "ime-unicode-and-lifetime",
            "tree-replace-and-window-isolation", "semantic-snapshot"};
}

struct Desktop {
    HDESK previous = GetThreadDesktop(GetCurrentThreadId());
    HDESK native{};
    Desktop() {
        const auto name = L"GraphicsUI.Input." + std::to_wstring(GetCurrentProcessId());
        native = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
        check_win(native != nullptr, "Create isolated desktop");
        if (!SetThreadDesktop(native)) {
            const auto error = GetLastError();
            CloseDesktop(native);
            throw std::runtime_error("Set isolated desktop GetLastError=" + std::to_string(error));
        }
    }
    ~Desktop() { SetThreadDesktop(previous); CloseDesktop(native); }
};
struct Apartment {
    explicit Apartment(DWORD model) { check_hr(CoInitializeEx(nullptr, model), "Initialize COM"); }
    ~Apartment() { CoUninitialize(); }
};
struct String {
    BSTR data{};
    ~String() { SysFreeString(data); }
    std::u16string value() const { return data ? std::u16string(data, data + SysStringLen(data)) : std::u16string{}; }
};
struct Array {
    SAFEARRAY* data{};
    ~Array() { if (data) SafeArrayDestroy(data); }
};

void client_check(HWND native) {
    ComPtr<IUIAutomation> client;
    check_hr(CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&client)), "Create UIA client");
    ComPtr<IUIAutomationElement> root;
    check_hr(client->ElementFromHandle(native, &root), "UIA ElementFromHandle");
    check(root != nullptr, "UIA root returned");
    String framework, root_name;
    check_hr(root->get_CurrentFrameworkId(&framework.data), "UIA root framework");
    check_hr(root->get_CurrentName(&root_name.data), "UIA root name");
    check(framework.value() == u"GraphicsUI" && root_name.value() == u"GraphicsUI input", "Custom HWND provider reached");

    ComPtr<IUIAutomationTreeWalker> walker;
    ComPtr<IUIAutomationElement> group, edit, button, disabled, child, second;
    check_hr(client->get_RawViewWalker(&walker), "UIA raw walker");
    check_hr(walker->GetFirstChildElement(root.Get(), &group), "UIA first group");
    check(group != nullptr, "UIA group returned");
    check_hr(walker->GetFirstChildElement(group.Get(), &edit), "UIA first edit");
    check(edit != nullptr, "UIA edit returned");
    check_hr(walker->GetNextSiblingElement(edit.Get(), &button), "UIA next button");
    check(button != nullptr, "UIA button returned");
    check_hr(walker->GetNextSiblingElement(button.Get(), &disabled), "UIA disabled group");
    check(disabled != nullptr, "UIA disabled group returned");
    check_hr(walker->GetFirstChildElement(disabled.Get(), &child), "UIA disabled child");
    check_hr(walker->GetNextSiblingElement(disabled.Get(), &second), "UIA skips hidden group");
    check(child != nullptr && second != nullptr, "UIA additional controls returned");
    CONTROLTYPEID edit_role{}, button_role{};
    RECT bounds{};
    BOOL focus{}, read_only{}, enabled{}, focusable{};
    String edit_name, button_name, edit_value, second_name;
    check_hr(edit->get_CurrentControlType(&edit_role), "UIA edit role");
    check_hr(edit->get_CurrentName(&edit_name.data), "UIA edit name");
    check_hr(edit->get_CurrentHasKeyboardFocus(&focus), "UIA edit focus");
    check_hr(button->get_CurrentControlType(&button_role), "UIA button role");
    check_hr(button->get_CurrentName(&button_name.data), "UIA button name");
    check_hr(button->get_CurrentBoundingRectangle(&bounds), "UIA button bounds");
    check_hr(child->get_CurrentIsEnabled(&enabled), "UIA inherited disabled flag");
    check_hr(child->get_CurrentIsKeyboardFocusable(&focusable), "UIA inherited focus eligibility");
    check_hr(second->get_CurrentName(&second_name.data), "UIA next visible name");
    ComPtr<IUIAutomationValuePattern> pattern;
    check_hr(edit->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&pattern)), "UIA Value pattern");
    check(pattern != nullptr, "UIA Value pattern returned");
    check_hr(pattern->get_CurrentValue(&edit_value.data), "UIA edit value");
    check_hr(pattern->get_CurrentIsReadOnly(&read_only), "UIA edit read-only flag");
    check(edit_role == UIA_EditControlTypeId && button_role == UIA_ButtonControlTypeId &&
          edit_name.value() == u"\uc774\ub984" && button_name.value() == u"Drag" && focus && read_only &&
          !enabled && !focusable && second_name.value() == u"Second" &&
          edit_value.value() == final_value && bounds.right - bounds.left == 75 && bounds.bottom - bounds.top == 38,
          "UIA role, localized name, committed value, focus and clipped bounds");
}

void inspect_from_client(HDESK desktop, HWND hwnd) {
    struct EventHandle {
        HANDLE handle = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        ~EventHandle() { if (handle) CloseHandle(handle); }
    } done;
    check_win(done.handle != nullptr, "Create UIA client completion event");
    std::exception_ptr error;
    {
        std::jthread worker([&] {
            try {
                check_win(SetThreadDesktop(desktop) != FALSE, "Attach UIA client thread to isolated desktop");
                Apartment apartment(COINIT_MULTITHREADED);
                client_check(hwnd);
            } catch (...) { error = std::current_exception(); }
            SetEvent(done.handle);
        });
        for (;;) {
            const DWORD state = MsgWaitForMultipleObjects(1, &done.handle, FALSE, INFINITE, QS_ALLINPUT);
            if (state == WAIT_OBJECT_0) break;
            check_win(state == WAIT_OBJECT_0 + 1, "Wait for UIA client");
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        }
    }
    if (error) std::rethrow_exception(error);
}

void retained_provider_check(Window& host) {
    ComPtr<IRawElementProviderSimple> root;
    ComPtr<IRawElementProviderFragment> root_fragment, group, edit;
    ComPtr<IValueProvider> edit_value;
    check_hr(automation_root(host.automation(), &root), "Retain provider root");
    check_hr(root.As(&root_fragment), "Root fragment interface");
    check_hr(root_fragment->Navigate(NavigateDirection_FirstChild, &group), "Retain group fragment");
    check(group != nullptr, "Group fragment returned");
    check_hr(group->Navigate(NavigateDirection_FirstChild, &edit), "Retain edit fragment");
    check(edit != nullptr, "Edit fragment returned");
    check_hr(edit.As(&edit_value), "Retain edit Value interface");
    Array before, after;
    check_hr(edit->GetRuntimeId(&before.data), "Original edit runtime id");
    const auto generation = [](SAFEARRAY* runtime_id) {
        check(runtime_id != nullptr, "Edit runtime id returned");
        LONG index = 2, value{};
        check_hr(SafeArrayGetElement(runtime_id, &index, &value), "Read runtime generation");
        return value;
    };
    check(edit_value->SetValue(L"unexpected") == UIA_E_NOTSUPPORTED && value(host.model()) == final_value,
          "Read-only provider rejects write");
    host.replace(without_edit());
    host.replace(fixture());
    String removed;
    check(edit_value->get_Value(&removed.data) == UIA_E_ELEMENTNOTAVAILABLE && !removed.data,
          "Retained provider becomes unavailable across id reuse");
    edit.Reset();
    check_hr(group->Navigate(NavigateDirection_FirstChild, &edit), "Find reinserted edit");
    check(edit != nullptr, "Reinserted edit returned");
    check_hr(edit->GetRuntimeId(&after.data), "Reinserted edit runtime id");
    check(generation(before.data) != generation(after.data), "Native runtime identity changes across reuse");
}

struct NativeResult {
    Cases cases;
    MessageCounts counts;
    std::u16string committed;
};
NativeResult native_cases() {
    Desktop desktop;
    check(GetThreadDesktop(GetCurrentThreadId()) != desktop.previous, "Isolated desktop is distinct");
    Apartment apartment(COINIT_APARTMENTTHREADED);
    std::u16string pending = u"\ud55c", result(korean);
    Window host(fixture(), [&](HWND, DWORD flag) -> std::optional<std::u16string> {
        return flag == GCS_COMPSTR ? pending : result;
    });
    Window other(fixture());
    const auto hwnd = host.hwnd();
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    ShowWindow(other.hwnd(), SW_SHOWNOACTIVATE);
    SetFocus(hwnd);
    check(GetFocus() == hwnd && host.counts().gained_focus != 0, "User32 delivers WM_SETFOCUS");
    auto message = [&](UINT msg, WPARAM w = 0, LPARAM l = 0) { SendMessageW(hwnd, msg, w, l); };
    auto mouse = [&](UINT msg, int x, int y) { message(msg, 0, MAKELPARAM(static_cast<WORD>(x), static_cast<WORD>(y))); };
    mouse(WM_LBUTTONDOWN, 93, 30);
    check(GetCapture() == hwnd && id(host.model().capture()) == 4, "User32 capture acquired");
    mouse(WM_MOUSEMOVE, -15, 190);
    route(host.model(), Event::move, 4, -15, 190);
    mouse(WM_LBUTTONUP, -15, 190);
    route(host.model(), Event::release, 4, -15, 190);
    check(!GetCapture() && !host.model().capture(), "User32 and logical capture released");
    mouse(WM_LBUTTONDOWN, 93, 30);
    SetCapture(other.hwnd());
    check(GetCapture() == other.hwnd() && !host.model().capture() && host.counts().capture_changed >= 2, "User32 capture stolen");
    check_win(ReleaseCapture() != FALSE, "Release other native capture");
    mouse(WM_LBUTTONDOWN, 93, 30);
    message(WM_CANCELMODE);
    check(!GetCapture() && !host.model().capture(), "WM_CANCELMODE releases native and logical capture");
    mouse(WM_LBUTTONDOWN, 93, 30);
    auto disabled = fixture();
    disabled[3].enabled = false;
    host.replace(std::move(disabled));
    check(!GetCapture() && !host.model().capture() && !host.model().focus(), "Replaced native target revokes capture and focus");
    host.replace(fixture());

    mouse(WM_LBUTTONDOWN, 24, 27);
    message(WM_KEYDOWN, VK_TAB);
    check(id(host.model().focus()) == 4, "Native Tab advances focus");
    route(host.model(), Event::key, 3, 0, 0, VK_TAB);
    mouse(WM_LBUTTONDOWN, 24, 27);
    message(WM_IME_STARTCOMPOSITION);
    message(WM_IME_COMPOSITION, 0, GCS_COMPSTR);
    check(host.model().composition() && host.model().composition()->pending == pending && value(host.model()) == initial,
          "WM_IME_COMPOSITION buffers preedit");
    pending = u"next";
    message(WM_IME_COMPOSITION, 0, GCS_RESULTSTR | GCS_COMPSTR);
    check(host.model().composition() && host.model().composition()->pending == pending, "Result and new preedit in one message");
    message(WM_IME_COMPOSITION);
    check(!host.model().composition(), "Empty flags cancel composition");
    message(WM_IME_COMPOSITION, 0, GCS_RESULTSTR);
    message(WM_IME_ENDCOMPOSITION);
    message(WM_IME_CHAR, 0xd55c);
    message(WM_CHAR, 0xd83d);
    message(WM_CHAR, 0xde42);
    check(value(host.model()) == final_value, "No duplicate IME result and valid WM_CHAR surrogate pair");

    message(WM_IME_STARTCOMPOSITION);
    message(WM_IME_COMPOSITION, 0, GCS_COMPSTR);
    SetFocus(other.hwnd());
    check(GetFocus() == other.hwnd() && host.counts().lost_focus != 0 && !host.model().focus() &&
          !host.model().composition() && !other.model().focus(), "User32 focus transfer clears pending composition");
    message(WM_IME_COMPOSITION, 0, GCS_RESULTSTR);
    message(WM_IME_ENDCOMPOSITION);
    check(value(host.model()) == final_value && value(other.model()) == initial, "Late native IME result cannot cross windows");
    SetFocus(hwnd);
    mouse(WM_LBUTTONDOWN, 24, 27);

    // The operating-system context is idle here. It must not supply committed user text.
    const auto idle_imm = read_imm_text(other.hwnd(), GCS_RESULTSTR);
    check(!idle_imm || idle_imm->empty(), "Idle IMM32 lookup preserves empty result");
    inspect_from_client(desktop.native, hwnd);
    check(host.counts().automation_requests != 0, "Client invoked native WM_GETOBJECT");
    const NativeResult proof{
        {"isolated-desktop", "user32-focus-and-key", "user32-capture-and-loss", "wndproc-ime-and-utf16",
         "idle-imm32-result", "uia-client-role-name-value", "uia-retained-fragment-unavailable"},
        host.counts(), value(host.model()),
    };
    retained_provider_check(host);
    check(!host.dispatch_failed() && !other.dispatch_failed(), "No unhandled native dispatch failure");
    return proof;
}

std::string utf8(std::u16string_view value) {
    const std::wstring wide(value.begin(), value.end());
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    check_win(size > 0, "Size UTF-8 result");
    std::string bytes(size, '\0');
    check_win(WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), static_cast<int>(wide.size()),
                               bytes.data(), size, nullptr, nullptr) == size, "Encode UTF-8 result");
    return bytes;
}
} // namespace
} // namespace graphics_ui::platform_input

int main() {
    using namespace graphics_ui::platform_input;
    namespace json = graphics_ui::prototype_contract::detail;
    try {
        const auto core = core_cases();
        const auto native = native_cases();
        std::cout << "{\"schema_version\":1,\"core_cases\":";
        const auto item = [](std::string_view name) { json::string(std::cout, name); };
        json::array(std::cout, core, item);
        std::cout << ",\"native_cases\":";
        json::array(std::cout, native.cases, item);
        const auto& n = native.counts;
        std::cout << ",\"message_counts\":{\"gained_focus\":" << n.gained_focus << ",\"lost_focus\":" << n.lost_focus
                  << ",\"capture_changed\":" << n.capture_changed << ",\"ime_start\":" << n.ime_start
                  << ",\"ime_update\":" << n.ime_update << ",\"ime_result\":" << n.ime_result << ",\"ime_end\":" << n.ime_end
                  << ",\"ime_rejected\":" << n.ime_rejected << ",\"automation_requests\":" << n.automation_requests
                  << "},\"committed_value\":";
        json::string(std::cout, utf8(native.committed));
        std::cout << "}\n";
        return std::cout ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << "Platform input study failed: " << error.what() << '\n';
        return 1;
    }
}
