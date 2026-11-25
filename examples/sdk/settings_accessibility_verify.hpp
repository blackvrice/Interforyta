#pragma once

#include "settings_accessibility.hpp"

#include <thread>
#include <wrl/implements.h>

namespace graphics_ui::example::win32 {

class AutomationApartment {
public:
    explicit AutomationApartment(DWORD type) { require(SUCCEEDED(CoInitializeEx(nullptr, type)), "initialize UI Automation COM"); }
    ~AutomationApartment() { CoUninitialize(); }
    AutomationApartment(const AutomationApartment&) = delete;
};

class AutomationDesktop {
public:
    AutomationDesktop() {
        const auto name = L"GraphicsUI.Accessibility." + std::to_wstring(GetCurrentProcessId());
        current = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
        require(current, "create an isolated accessibility test desktop");
        if (!SetThreadDesktop(current)) {
            CloseDesktop(current);
            throw std::runtime_error("attach isolated accessibility test desktop");
        }
    }
    ~AutomationDesktop() { SetThreadDesktop(previous); CloseDesktop(current); }
    AutomationDesktop(const AutomationDesktop&) = delete;
    const HDESK previous = GetThreadDesktop(GetCurrentThreadId());
    HDESK current{};
};

inline void checkAutomation(HRESULT status, std::string_view context) {
    if (FAILED(status)) throw std::runtime_error(std::string(context) + " HRESULT=" + std::to_string(static_cast<unsigned long>(status)));
}

namespace accessibility_test {
using Microsoft::WRL::ComPtr;

struct Signal {
    Signal() : event(CreateEventW(nullptr, FALSE, FALSE, nullptr)) { require(event, "create accessibility test event"); }
    ~Signal() { CloseHandle(event); }
    Signal(const Signal&) = delete;
    void send() const noexcept { SetEvent(event); }
    HANDLE event;
};

struct Text {
    BSTR data{};
    ~Text() { SysFreeString(data); }
    std::wstring_view view() const noexcept { return data ? std::wstring_view(data, SysStringLen(data)) : std::wstring_view{}; }
};

inline std::vector<LONG> runtimeId(IUIAutomationElement& element) {
    struct Array { SAFEARRAY* data{}; ~Array() { if (data) SafeArrayDestroy(data); } } array;
    checkAutomation(element.GetRuntimeId(&array.data), "read native UIA runtime identity");
    require(array.data && SafeArrayGetDim(array.data) == 1, "invalid native UIA runtime identity");
    LONG first{}, last{};
    checkAutomation(SafeArrayGetLBound(array.data, 1, &first), "read runtime ID lower bound");
    checkAutomation(SafeArrayGetUBound(array.data, 1, &last), "read runtime ID upper bound");
    std::vector<LONG> result;
    for (auto index = first; index <= last; ++index) {
        LONG value{};
        checkAutomation(SafeArrayGetElement(array.data, &index, &value), "read runtime ID segment");
        result.push_back(value);
    }
    require(!result.empty(), "native UIA runtime identity is empty");
    return result;
}

class ValueEvents final : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                                                            IUIAutomationPropertyChangedEventHandler> {
public:
    HRESULT STDMETHODCALLTYPE HandlePropertyChangedEvent(IUIAutomationElement*, PROPERTYID property, VARIANT update) noexcept override {
        if (property == UIA_ValueValuePropertyId && update.vt == VT_BSTR && update.bstrVal &&
            std::wstring_view(update.bstrVal, SysStringLen(update.bstrVal)) == L"\xd55c\xd83d\xde42") changed.send();
        return S_OK;
    }
    Signal changed;
};

class InvokeEvents final : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                                                             IUIAutomationEventHandler> {
public:
    HRESULT STDMETHODCALLTYPE HandleAutomationEvent(IUIAutomationElement*, EVENTID event) noexcept override {
        if (event == UIA_Invoke_InvokedEventId) invoked.send();
        return S_OK;
    }
    Signal invoked;
};

inline void clientChecks(HWND window, const Signal& request_remount, const Signal& remounted) {
    ComPtr<IUIAutomation2> client;
    checkAutomation(CoCreateInstance(__uuidof(CUIAutomation8), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&client)), "create UIA client");
    // By default the client issues a separate focus request before many pattern actions.
    checkAutomation(client->put_AutoSetFocus(FALSE), "exercise pattern actions independently of focus");
    ComPtr<IUIAutomationElement> root;
    checkAutomation(client->ElementFromHandle(window, &root), "locate UIA HWND root");
    require(root, "UIA window root absent");
    Text framework;
    checkAutomation(root->get_CurrentFrameworkId(&framework.data), "read UIA framework");
    require(framework.view() == L"GraphicsUI", "WM_GETOBJECT did not return the Settings provider");
    ComPtr<IUIAutomationTreeWalker> walker;
    checkAutomation(client->get_RawViewWalker(&walker), "create native UIA walker");

    const auto find = [&](std::wstring_view name, CONTROLTYPEID role) {
        ComPtr<IUIAutomationElement> element;
        checkAutomation(walker->GetFirstChildElement(root.Get(), &element), "navigate UIA root first child");
        while (element) {
            Text label;
            checkAutomation(element->get_CurrentName(&label.data), "read UIA child name");
            if (label.view() == name) {
                CONTROLTYPEID actual{};
                checkAutomation(element->get_CurrentControlType(&actual), "read native UIA control type");
                require(actual == role, "incorrect Windows accessibility role");
                return element;
            }
            ComPtr<IUIAutomationElement> sibling;
            checkAutomation(walker->GetNextSiblingElement(element.Get(), &sibling), "navigate UIA sibling");
            element = std::move(sibling);
        }
        throw std::runtime_error("named UIA element not found");
    };
    const auto name = find(L"Name", UIA_EditControlTypeId);
    const auto volume = find(L"Volume", UIA_SliderControlTypeId);
    const auto notifications = find(L"Notifications", UIA_CheckBoxControlTypeId);
    const auto language = find(L"Language", UIA_ComboBoxControlTypeId);
    const auto save = find(L"Save", UIA_ButtonControlTypeId);
    const auto original_id = runtimeId(*save.Get());
    RECT bounds{};
    BOOL focus{}, focusable{};
    checkAutomation(name->get_CurrentBoundingRectangle(&bounds), "read UIA screen bounds");
    checkAutomation(name->get_CurrentIsKeyboardFocusable(&focusable), "read UIA focus eligibility");
    checkAutomation(volume->get_CurrentHasKeyboardFocus(&focus), "read UIA keyboard focus");
    require(bounds.right > bounds.left && bounds.bottom > bounds.top && focusable && focus,
            "UIA bounds, focus eligibility or keyboard focus were incorrect");

    ComPtr<IUIAutomationValuePattern> value, selected_language;
    ComPtr<IUIAutomationRangeValuePattern> range;
    ComPtr<IUIAutomationTogglePattern> toggle;
    ComPtr<IUIAutomationInvokePattern> invoke;
    checkAutomation(name->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&value)), "read editable Value pattern");
    checkAutomation(language->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&selected_language)), "read language Value pattern");
    checkAutomation(volume->GetCurrentPatternAs(UIA_RangeValuePatternId, IID_PPV_ARGS(&range)), "read volume RangeValue pattern");
    checkAutomation(notifications->GetCurrentPatternAs(UIA_TogglePatternId, IID_PPV_ARGS(&toggle)), "read Notifications Toggle pattern");
    checkAutomation(save->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&invoke)), "read Save Invoke pattern");
    require(value && selected_language && range && toggle && invoke, "UIA pattern omitted");
    Text initial, language_value;
    BOOL read_only{};
    checkAutomation(value->get_CurrentValue(&initial.data), "read initial editable value");
    checkAutomation(selected_language->get_CurrentValue(&language_value.data), "read selected language");
    checkAutomation(selected_language->get_CurrentIsReadOnly(&read_only), "read language protection");
    require(initial.view() == L"Guest" && language_value.view() == L"English" && read_only, "UIA value projection mismatch");
    const auto setName = [&](PCWSTR incoming) {
        Text text{SysAllocString(incoming)};
        require(text.data, "allocate UIA test text");
        return value->SetValue(text.data);
    };

    auto changes = Microsoft::WRL::Make<ValueEvents>();
    require(changes, "create UIA event callback");
    PROPERTYID property = UIA_ValueValuePropertyId;
    checkAutomation(client->AddPropertyChangedEventHandlerNativeArray(name.Get(), TreeScope_Element, nullptr,
        changes.Get(), &property, 1), "subscribe to native UIA Value property change");
    struct Subscription {
        IUIAutomation* client;
        IUIAutomationElement* element;
        IUIAutomationPropertyChangedEventHandler* handler;
        ~Subscription() { client->RemovePropertyChangedEventHandler(element, handler); }
    } subscription{client.Get(), name.Get(), changes.Get()};

    checkAutomation(setName(L"\xd55c\xd83d\xde42"), "write UIA text value");
    require(WaitForSingleObject(changes->changed.event, 6000) == WAIT_OBJECT_0, "UIA Value event was not delivered");
    require(FAILED(setName(L"invalid\nname")), "UIA accepted multiline Settings name");
    checkAutomation(volume->get_CurrentHasKeyboardFocus(&focus), "verify UIA text edit preserves focus");
    require(focus, "UIA Value action moved keyboard focus");
    checkAutomation(name->SetFocus(), "move focus from a UIA client");
    checkAutomation(name->get_CurrentHasKeyboardFocus(&focus), "verify UIA focus action");
    require(focus, "UIA focus action did not reach the dispatcher");
    checkAutomation(range->SetValue(75), "set UIA numerical value");
    require(FAILED(range->SetValue(101)), "UIA accepted an out-of-range volume");
    checkAutomation(toggle->Toggle(), "execute UIA toggle action");
    double volume_value{};
    ToggleState toggle_value{};
    checkAutomation(range->get_CurrentValue(&volume_value), "read updated UIA numerical value");
    checkAutomation(toggle->get_CurrentToggleState(&toggle_value), "read updated UIA toggle value");
    require(volume_value == 75 && toggle_value == ToggleState_Off, "UIA did not expose updated range and toggle state");
    {
        auto events = Microsoft::WRL::Make<InvokeEvents>();
        require(events, "create UIA Invoke callback");
        checkAutomation(client->AddAutomationEventHandler(UIA_Invoke_InvokedEventId, save.Get(), TreeScope_Element,
            nullptr, events.Get()), "subscribe to UIA Save invocation");
        struct InvokeSubscription {
            IUIAutomation* client;
            IUIAutomationElement* element;
            IUIAutomationEventHandler* handler;
            ~InvokeSubscription() { client->RemoveAutomationEventHandler(UIA_Invoke_InvokedEventId, element, handler); }
        } save_subscription{client.Get(), save.Get(), events.Get()};
        checkAutomation(invoke->Invoke(), "execute UIA Save action");
        require(WaitForSingleObject(events->invoked.event, 6000) == WAIT_OBJECT_0, "UIA Save invocation event was not delivered");
    }
    checkAutomation(setName(L""), "clear UIA text value");
    BOOL enabled{};
    checkAutomation(save->get_CurrentIsEnabled(&enabled), "read UIA disabled Save state");
    require(!enabled && invoke->Invoke() == UIA_E_ELEMENTNOTENABLED, "UIA activated disabled Save");
    checkAutomation(setName(L"Restored"), "restore UIA text value");
    request_remount.send();
    require(WaitForSingleObject(remounted.event, 6000) == WAIT_OBJECT_0, "UIA Save remount timed out");
    require(invoke->Invoke() == UIA_E_ELEMENTNOTAVAILABLE, "stale native provider invoked remounted Save");
    const auto replacement = find(L"Save", UIA_ButtonControlTypeId);
    require(original_id != runtimeId(*replacement.Get()), "remounted Save reused native runtime identity");
}
} // namespace accessibility_test

inline void verifyFromAutomationClient(HDESK desktop, HWND window, auto remount) {
    using namespace accessibility_test;
    Signal done, request_remount, remounted;
    std::exception_ptr error;
    std::jthread worker([&] {
        try {
            require(SetThreadDesktop(desktop), "attach MTA UIA client to isolated desktop");
            AutomationApartment com(COINIT_MULTITHREADED);
            clientChecks(window, request_remount, remounted);
        } catch (...) { error = std::current_exception(); }
        done.send();
    });
    HANDLE signals[]{done.event, request_remount.event};
    for (;;) {
        const auto result = MsgWaitForMultipleObjects(2, signals, FALSE, INFINITE, QS_ALLINPUT);
        if (result == WAIT_OBJECT_0) break;
        if (result == WAIT_OBJECT_0 + 1) { remount(); remounted.send(); continue; }
        require(result == WAIT_OBJECT_0 + 2, "wait for native UIA client");
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
    }
    worker.join();
    if (error) std::rethrow_exception(error);
}
} // namespace graphics_ui::example::win32
