#include "settings_accessibility.hpp"

#include <atomic>
#include <mutex>
#include <unordered_map>

namespace graphics_ui::example::win32 {
namespace {
struct WindowsNode {
    SemanticNode node;
    std::wstring name, text;
    UiaRect bounds;
    bool offscreen{};
};
struct View { std::vector<WindowsNode> nodes; Integer save_count{}; };
struct Request { ComponentHandle target; SemanticAction action; SemanticValue value; };
std::atomic<UINT_PTR> next_request{1};

CONTROLTYPEID controlType(SemanticRole role) noexcept {
    switch (role) {
    case SemanticRole::window: return UIA_WindowControlTypeId;
    case SemanticRole::label: return UIA_TextControlTypeId;
    case SemanticRole::slider: return UIA_SliderControlTypeId;
    case SemanticRole::toggle: return UIA_CheckBoxControlTypeId;
    case SemanticRole::combo: return UIA_ComboBoxControlTypeId;
    case SemanticRole::edit: return UIA_EditControlTypeId;
    case SemanticRole::button: return UIA_ButtonControlTypeId;
    }
    return 0;
}

void boolean(VARIANT& out, bool value) noexcept { out.vt = VT_BOOL; out.boolVal = value ? VARIANT_TRUE : VARIANT_FALSE; }
void integer(VARIANT& out, LONG value) noexcept { out.vt = VT_I4; out.lVal = value; }
void number(VARIANT& out, double value) noexcept { out.vt = VT_R8; out.dblVal = value; }
HRESULT string(std::wstring_view value, BSTR* out) noexcept {
    *out = SysAllocStringLen(value.data(), static_cast<UINT>(value.size()));
    return *out ? S_OK : E_OUTOFMEMORY;
}
HRESULT string(std::wstring_view value, VARIANT& out) noexcept {
    const auto result = string(value, &out.bstrVal);
    if (SUCCEEDED(result)) out.vt = VT_BSTR;
    return result;
}

const WindowsNode* find(const View& view, ComponentHandle target) noexcept {
    const auto found = std::ranges::find_if(view.nodes, [target](const auto& n) { return n.node.target == target; });
    return found == view.nodes.end() ? nullptr : &*found;
}
} // namespace

struct AccessibilityState {
    explicit AccessibilityState(HWND window) : window(window) {}
    const HWND window;
    std::atomic<std::shared_ptr<const View>> view;
    std::shared_ptr<const View> announced;
    std::mutex requests_lock;
    std::unordered_map<UINT_PTR, Request> requests;
    bool events_requested{};
};

namespace {
class Provider final : public IRawElementProviderSimple, public IRawElementProviderFragment,
                       public IRawElementProviderFragmentRoot, public IValueProvider, public IInvokeProvider,
                       public IToggleProvider, public IRangeValueProvider {
    std::atomic<ULONG> references_{1};
    std::weak_ptr<AccessibilityState> state_;
    const ComponentHandle target_;
    const SemanticRole role_;

    struct Reading {
        std::shared_ptr<const View> view;
        const WindowsNode* node{};
    };
    Reading read() const noexcept {
        const auto state = state_.lock();
        auto view = state ? state->view.load() : nullptr;
        const auto node = view ? find(*view, target_) : nullptr;
        return {std::move(view), node};
    }
    template<class Interface>
    HRESULT make(const WindowsNode* node, Interface** out) const noexcept {
        *out = nullptr;
        if (!node) return S_OK;
        auto* provider = new (std::nothrow) Provider(state_, node->node);
        if (!provider) return E_OUTOFMEMORY;
        *out = static_cast<Interface*>(provider);
        return S_OK;
    }
    bool root() const noexcept { return role_ == SemanticRole::window; }
    bool textValue() const noexcept { return role_ == SemanticRole::edit || role_ == SemanticRole::combo; }

    HRESULT request(SemanticAction action, SemanticValue value = {}) noexcept try {
        const auto state = state_.lock();
        const auto snapshot = state ? state->view.load() : nullptr;
        const auto node = snapshot ? find(*snapshot, target_) : nullptr;
        if (!node) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!node->node.enabled) return UIA_E_ELEMENTNOTENABLED;
        if (action == SemanticAction::focus && !node->node.focusable) return UIA_E_NOTSUPPORTED;
        const auto id = next_request.fetch_add(1, std::memory_order_relaxed);
        {
            const std::lock_guard lock(state->requests_lock);
            if (!state->requests.emplace(id, Request{target_, action, std::move(value)}).second) return E_FAIL;
        }
        // The owner resolves a token from its own queue. Window messages never carry a pointer to caller memory.
        const auto result = SendMessageW(state->window, accessibility_action_message, id, 0);
        {
            const std::lock_guard lock(state->requests_lock);
            if (state->requests.erase(id)) return UIA_E_ELEMENTNOTAVAILABLE;
        }
        return static_cast<HRESULT>(result);
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
      catch (...) { return E_FAIL; }

public:
    Provider(std::weak_ptr<AccessibilityState> state, const SemanticNode& node)
        : state_(std::move(state)), target_(node.target), role_(node.role) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (iid == IID_IUnknown || iid == __uuidof(IRawElementProviderSimple)) *out = static_cast<IRawElementProviderSimple*>(this);
        else if (iid == __uuidof(IRawElementProviderFragment)) *out = static_cast<IRawElementProviderFragment*>(this);
        else if (iid == __uuidof(IRawElementProviderFragmentRoot) && root()) *out = static_cast<IRawElementProviderFragmentRoot*>(this);
        else if (iid == __uuidof(IValueProvider) && textValue()) *out = static_cast<IValueProvider*>(this);
        else if (iid == __uuidof(IInvokeProvider) && role_ == SemanticRole::button) *out = static_cast<IInvokeProvider*>(this);
        else if (iid == __uuidof(IToggleProvider) && role_ == SemanticRole::toggle) *out = static_cast<IToggleProvider*>(this);
        else if (iid == __uuidof(IRangeValueProvider) && role_ == SemanticRole::slider) *out = static_cast<IRangeValueProvider*>(this);
        else return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() noexcept override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() noexcept override {
        const auto count = --references_;
        if (!count) delete this;
        return count;
    }

    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* out) noexcept override {
        if (!out) return E_POINTER;
        *out = ProviderOptions_ServerSideProvider;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID id, IUnknown** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (!read().node) return UIA_E_ELEMENTNOTAVAILABLE;
        switch (id) {
        case UIA_ValuePatternId: if (textValue()) *out = static_cast<IValueProvider*>(this); break;
        case UIA_InvokePatternId: if (role_ == SemanticRole::button) *out = static_cast<IInvokeProvider*>(this); break;
        case UIA_TogglePatternId: if (role_ == SemanticRole::toggle) *out = static_cast<IToggleProvider*>(this); break;
        case UIA_RangeValuePatternId: if (role_ == SemanticRole::slider) *out = static_cast<IRangeValueProvider*>(this); break;
        }
        if (*out) AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID id, VARIANT* out) noexcept override {
        if (!out) return E_POINTER;
        VariantInit(out);
        const auto current = read();
        if (!current.node) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto& element = *current.node;
        switch (id) {
        case UIA_NamePropertyId: return string(element.name, *out);
        case UIA_FrameworkIdPropertyId: return string(L"GraphicsUI", *out);
        case UIA_ControlTypePropertyId: integer(*out, controlType(role_)); break;
        case UIA_IsEnabledPropertyId: boolean(*out, element.node.enabled); break;
        case UIA_IsKeyboardFocusablePropertyId: boolean(*out, element.node.focusable); break;
        case UIA_HasKeyboardFocusPropertyId: boolean(*out, element.node.focused); break;
        case UIA_IsOffscreenPropertyId: boolean(*out, element.offscreen); break;
        case UIA_IsControlElementPropertyId:
        case UIA_IsContentElementPropertyId: boolean(*out, true); break;
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        const auto state = state_.lock();
        if (!state || !read().node) return UIA_E_ELEMENTNOTAVAILABLE;
        return root() ? UiaHostProviderFromHwnd(state->window, out) : S_OK;
    }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction, IRawElementProviderFragment** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        const auto [view, node] = read();
        if (!node) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto& nodes = view->nodes;
        const auto current = nodes.begin() + (node - nodes.data());
        const auto child = [&](const auto& candidate) { return candidate.node.parent == target_; };
        const auto sibling = [&](const auto& candidate) { return candidate.node.parent == node->node.parent; };
        const WindowsNode* selected{};
        switch (direction) {
        case NavigateDirection_Parent:
            if (node->node.parent) selected = find(*view, *node->node.parent);
            break;
        case NavigateDirection_FirstChild:
            if (const auto it = std::find_if(current + 1, nodes.end(), child); it != nodes.end()) selected = &*it;
            break;
        case NavigateDirection_LastChild:
            for (auto it = current + 1; it != nodes.end(); ++it) if (child(*it)) selected = &*it;
            break;
        case NavigateDirection_NextSibling:
            if (const auto it = std::find_if(current + 1, nodes.end(), sibling); it != nodes.end()) selected = &*it;
            break;
        case NavigateDirection_PreviousSibling:
            for (auto it = nodes.begin(); it != current; ++it) if (sibling(*it)) selected = &*it;
            break;
        }
        return make(selected, out);
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (!read().node) return UIA_E_ELEMENTNOTAVAILABLE;
        if (root()) return S_OK;
        auto* array = SafeArrayCreateVector(VT_I4, 0, 3);
        if (!array) return E_OUTOFMEMORY;
        const auto generation = target_.generation();
        LONG keys[] = {UiaAppendRuntimeId, static_cast<LONG>(generation), static_cast<LONG>(generation >> 32)};
        for (LONG index = 0; index < 3; ++index) {
            const auto result = SafeArrayPutElement(array, &index, &keys[index]);
            if (FAILED(result)) { SafeArrayDestroy(array); return result; }
        }
        *out = array;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* out) noexcept override {
        if (!out) return E_POINTER;
        *out = {};
        const auto current = read();
        if (!current.node) return UIA_E_ELEMENTNOTAVAILABLE;
        *out = current.node->bounds;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        return read().node ? S_OK : UIA_E_ELEMENTNOTAVAILABLE;
    }
    HRESULT STDMETHODCALLTYPE SetFocus() noexcept override { return request(SemanticAction::focus); }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        const auto current = read();
        return current.node ? make(&current.view->nodes.front(), out) : UIA_E_ELEMENTNOTAVAILABLE;
    }
    HRESULT STDMETHODCALLTYPE ElementProviderFromPoint(double x, double y, IRawElementProviderFragment** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        const auto current = read();
        if (!current.node) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!std::isfinite(x) || !std::isfinite(y)) return E_INVALIDARG;
        for (auto it = current.view->nodes.rbegin(); it != current.view->nodes.rend(); ++it) {
            const auto b = it->bounds;
            if (!it->offscreen && x >= b.left && x < b.left + b.width && y >= b.top && y < b.top + b.height)
                return make(&*it, out);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetFocus(IRawElementProviderFragment** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        const auto current = read();
        if (!current.node) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto& nodes = current.view->nodes;
        const auto target = std::ranges::find_if(nodes, [](const auto& item) { return item.node.focused; });
        return make(target == nodes.end() ? nullptr : &*target, out);
    }

    HRESULT STDMETHODCALLTYPE Invoke() noexcept override { return request(SemanticAction::invoke); }
    HRESULT STDMETHODCALLTYPE Toggle() noexcept override { return request(SemanticAction::toggle); }
    HRESULT STDMETHODCALLTYPE get_ToggleState(ToggleState* out) noexcept override {
        if (!out) return E_POINTER;
        *out = ToggleState_Off;
        const auto current = read();
        if (!current.node) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto* value = std::get_if<bool>(&current.node->node.value);
        if (!value) return UIA_E_NOTSUPPORTED;
        *out = *value ? ToggleState_On : ToggleState_Off;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetValue(LPCWSTR value) noexcept override try {
        if (!read().node) return UIA_E_ELEMENTNOTAVAILABLE;
        if (role_ != SemanticRole::edit) return UIA_E_NOTSUPPORTED;
        if (!value) return E_INVALIDARG;
        std::size_t units = 0;
        while (units <= name_max_bytes && value[units]) ++units;
        if (units > name_max_bytes) return E_INVALIDARG;
        auto utf8 = clipboardUtf8(std::wstring_view(value, units));
        if (!utf8) return E_INVALIDARG;
        return request(SemanticAction::set_text, SemanticValue{std::move(*utf8)});
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
      catch (...) { return E_FAIL; }
    HRESULT STDMETHODCALLTYPE get_Value(BSTR* out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        const auto current = read();
        if (!current.node) return UIA_E_ELEMENTNOTAVAILABLE;
        return textValue() ? string(current.node->text, out) : UIA_E_NOTSUPPORTED;
    }
    HRESULT STDMETHODCALLTYPE get_IsReadOnly(BOOL* out) noexcept override {
        if (!out) return E_POINTER;
        *out = role_ == SemanticRole::combo;
        return read().node ? S_OK : UIA_E_ELEMENTNOTAVAILABLE;
    }
    HRESULT STDMETHODCALLTYPE SetValue(double value) noexcept override { return request(SemanticAction::set_number, value); }
    HRESULT STDMETHODCALLTYPE get_Value(double* out) noexcept override {
        if (!out) return E_POINTER;
        *out = 0;
        const auto current = read();
        if (!current.node) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto* value = std::get_if<double>(&current.node->node.value);
        if (!value) return UIA_E_NOTSUPPORTED;
        *out = *value;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_Maximum(double* out) noexcept override { return rangeProperty(out, volume_range.maximum); }
    HRESULT STDMETHODCALLTYPE get_Minimum(double* out) noexcept override { return rangeProperty(out, volume_range.minimum); }
    HRESULT STDMETHODCALLTYPE get_LargeChange(double* out) noexcept override { return rangeProperty(out, volume_range.step); }
    HRESULT STDMETHODCALLTYPE get_SmallChange(double* out) noexcept override { return rangeProperty(out, volume_range.step); }

private:
    HRESULT rangeProperty(double* out, double value) noexcept {
        if (!out) return E_POINTER;
        *out = 0;
        if (!read().node) return UIA_E_ELEMENTNOTAVAILABLE;
        *out = value;
        return S_OK;
    }
};

void propertyChanged(Provider& provider, PROPERTYID property, auto old_value, auto new_value, auto encode) noexcept {
    if (old_value == new_value) return;
    VARIANT before{}, after{};
    const auto old_result = encode(before, old_value);
    const auto new_result = encode(after, new_value);
    if (SUCCEEDED(old_result) && SUCCEEDED(new_result)) UiaRaiseAutomationPropertyChangedEvent(&provider, property, before, after);
    VariantClear(&before);
    VariantClear(&after);
}
} // namespace

SettingsAccessibility::SettingsAccessibility(HWND window) : state_(std::make_shared<AccessibilityState>(window)) {}

SettingsAccessibility::~SettingsAccessibility() {
    state_->view.store(nullptr);
    if (root_) {
        if (IsWindow(state_->window)) UiaReturnRawElementProvider(state_->window, 0, 0, nullptr);
        if (InSendMessageEx(nullptr) == ISMEX_NOSEND) UiaDisconnectProvider(root_.Get());
    }
}

void SettingsAccessibility::refresh(const Settings& settings, double scale) {
    RECT client{};
    POINT origin{};
    const auto hwnd = state_->window;
    if (scale <= 0 || !GetClientRect(hwnd, &client) || !ClientToScreen(hwnd, &origin)) return;
    const bool window_offscreen = !IsWindowVisible(hwnd) || IsIconic(hwnd);
    auto view = std::make_shared<View>();
    view->save_count = settings.saveCount();
    for (auto& semantics : settings.semantics()) {
        const auto bounds = semantics.bounds;
        const auto left = std::clamp(bounds.x * scale, 0.0, static_cast<double>(client.right));
        const auto top = std::clamp(bounds.y * scale, 0.0, static_cast<double>(client.bottom));
        const auto right = std::clamp((bounds.x + bounds.width) * scale, left, static_cast<double>(client.right));
        const auto bottom = std::clamp((bounds.y + bounds.height) * scale, top, static_cast<double>(client.bottom));
        auto name = checked(nameUtf16(semantics.name), "convert UIA name");
        std::wstring text;
        if (const auto* value = std::get_if<std::string>(&semantics.value)) text = checked(nameUtf16(*value), "convert UIA value");
        view->nodes.push_back({std::move(semantics), std::move(name), std::move(text),
            {origin.x + left, origin.y + top, right - left, bottom - top}, window_offscreen || left == right || top == bottom});
    }
    if (!root_ && !view->nodes.empty()) root_.Attach(new Provider(state_, view->nodes.front().node));
    state_->view.store(view);
    if (!root_ || !UiaClientsAreListening()) {
        state_->announced = std::move(view);
    } else if (!state_->events_requested) {
        state_->events_requested = PostMessageW(hwnd, accessibility_events_message, 0, 0) != FALSE;
    }
}

void SettingsAccessibility::announce() noexcept {
    state_->events_requested = false;
    const auto view = state_->view.load();
    const auto prior = std::exchange(state_->announced, view);
    if (!view || !prior || !root_ || !UiaClientsAreListening()) return;
    const auto to_bool = [](VARIANT& out, bool val) { boolean(out, val); return S_OK; };
    const auto to_string = [](VARIANT& out, std::wstring_view val) { return string(val, out); };
    const auto to_number = [](VARIANT& out, double val) { number(out, val); return S_OK; };
    const auto to_toggle = [](VARIANT& out, bool val) { integer(out, val ? ToggleState_On : ToggleState_Off); return S_OK; };
    if (!std::ranges::equal(view->nodes, prior->nodes, {}, [](const auto& n) { return n.node.target; },
                           [](const auto& n) { return n.node.target; }))
        UiaRaiseStructureChangedEvent(root_.Get(), StructureChangeType_ChildrenInvalidated, nullptr, 0);
    for (const auto& node : view->nodes) {
        const auto* old = find(*prior, node.node.target);
        if (!old) continue;
        const bool invoked = node.node.control == Control::save && prior->save_count != view->save_count;
        if (!invoked && old->node.enabled == node.node.enabled && old->node.focusable == node.node.focusable &&
            old->node.focused == node.node.focused && old->offscreen == node.offscreen &&
            old->name == node.name && old->node.value == node.node.value) continue;
        // UIA may retain the provider after an event has been raised.
        auto* raw = new (std::nothrow) Provider(state_, node.node);
        if (!raw) continue;
        Microsoft::WRL::ComPtr<Provider> provider;
        provider.Attach(raw);
        propertyChanged(*raw, UIA_IsEnabledPropertyId, old->node.enabled, node.node.enabled, to_bool);
        propertyChanged(*raw, UIA_IsKeyboardFocusablePropertyId, old->node.focusable, node.node.focusable, to_bool);
        propertyChanged(*raw, UIA_HasKeyboardFocusPropertyId, old->node.focused, node.node.focused, to_bool);
        propertyChanged(*raw, UIA_NamePropertyId, std::wstring_view(old->name), std::wstring_view(node.name), to_string);
        propertyChanged(*raw, UIA_IsOffscreenPropertyId, old->offscreen, node.offscreen, to_bool);
        if (!old->node.focused && node.node.focused) UiaRaiseAutomationEvent(raw, UIA_AutomationFocusChangedEventId);
        if (invoked) UiaRaiseAutomationEvent(raw, UIA_Invoke_InvokedEventId);
        if (const auto* on = std::get_if<bool>(&node.node.value))
            propertyChanged(*raw, UIA_ToggleToggleStatePropertyId, std::get<bool>(old->node.value), *on, to_toggle);
        if (const auto* range = std::get_if<double>(&node.node.value))
            propertyChanged(*raw, UIA_RangeValueValuePropertyId, std::get<double>(old->node.value), *range, to_number);
        propertyChanged(*raw, UIA_ValueValuePropertyId, std::wstring_view(old->text), std::wstring_view(node.text), to_string);
    }
}

LRESULT SettingsAccessibility::getObject(WPARAM key, LPARAM object) noexcept {
    return root_ ? UiaReturnRawElementProvider(state_->window, key, object, root_.Get()) : 0;
}

HRESULT SettingsAccessibility::dispatch(WPARAM id, const std::function<HRESULT(ComponentHandle, SemanticAction, const SemanticValue&)>& act) {
    Request request;
    {
        const std::lock_guard lock(state_->requests_lock);
        const auto found = state_->requests.find(id);
        if (found == state_->requests.end()) return UIA_E_ELEMENTNOTAVAILABLE;
        request = std::move(found->second);
        state_->requests.erase(found);
    }
    const auto view = state_->view.load();
    const auto* current = view ? find(*view, request.target) : nullptr;
    if (!current) return UIA_E_ELEMENTNOTAVAILABLE;
    if (!current->node.enabled) return UIA_E_ELEMENTNOTENABLED;
    return act(request.target, request.action, request.value);
}
} // namespace graphics_ui::example::win32
