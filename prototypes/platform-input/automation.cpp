#include "automation.hpp"
#include <algorithm>
#include <cmath>
#include <new>
#include <wrl/client.h>

namespace graphics_ui::platform_input {
namespace {

void boolean(VARIANT* out, bool value) {
    out->vt = VT_BOOL;
    out->boolVal = value ? VARIANT_TRUE : VARIANT_FALSE;
}
void number(VARIANT* out, LONG value) {
    out->vt = VT_I4;
    out->lVal = value;
}
HRESULT string(std::u16string_view value, BSTR* out) {
    *out = SysAllocStringLen(nullptr, static_cast<UINT>(value.size()));
    if (!*out) return E_OUTOFMEMORY;
    std::copy(value.begin(), value.end(), *out);
    return S_OK;
}
HRESULT string(std::u16string_view value, VARIANT* out) {
    BSTR result{};
    const HRESULT hr = string(value, &result);
    if (FAILED(hr)) return hr;
    out->vt = VT_BSTR;
    out->bstrVal = result;
    return S_OK;
}
LONG role(Role value) {
    switch (value) {
    case Role::window: return UIA_WindowControlTypeId;
    case Role::group: return UIA_GroupControlTypeId;
    case Role::edit: return UIA_EditControlTypeId;
    case Role::button: return UIA_ButtonControlTypeId;
    case Role::label: return UIA_TextControlTypeId;
    }
    return 0;
}

class Provider final : public IRawElementProviderSimple, public IRawElementProviderFragment,
                       public IRawElementProviderFragmentRoot, public IValueProvider {
    std::atomic<ULONG> references_{1};
    std::weak_ptr<Automation> bridge_;
    Element element_;
    bool root_, edit_;

    struct Reading {
        std::shared_ptr<const AutomationView> view;
        const Semantic* node{};
    };
    Reading read() const {
        const auto state = bridge_.lock();
        auto view = state ? state->current.load() : nullptr;
        if (!view) return {};
        auto found = std::find_if(view->elements.begin(), view->elements.end(), [&](const auto& n) { return n.element == element_; });
        if (found == view->elements.end()) return {};
        return {std::move(view), &*found};
    }
    template<class Interface>
    HRESULT make(const Semantic* n, Interface** result) const noexcept {
        *result = nullptr;
        if (!n) return S_OK;
        auto* provider = new (std::nothrow) Provider(bridge_, *n);
        if (!provider) return E_OUTOFMEMORY;
        *result = static_cast<Interface*>(provider);
        return S_OK;
    }

public:
    Provider(std::weak_ptr<Automation> bridge, const Semantic& n)
        : bridge_(std::move(bridge)), element_(n.element), root_(n.parent == 0), edit_(n.role == Role::edit) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (iid == IID_IUnknown || iid == __uuidof(IRawElementProviderSimple)) *out = static_cast<IRawElementProviderSimple*>(this);
        else if (iid == __uuidof(IRawElementProviderFragment)) *out = static_cast<IRawElementProviderFragment*>(this);
        else if (iid == __uuidof(IRawElementProviderFragmentRoot) && root_) *out = static_cast<IRawElementProviderFragmentRoot*>(this);
        else if (iid == __uuidof(IValueProvider) && edit_) *out = static_cast<IValueProvider*>(this);
        else return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() noexcept override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() noexcept override {
        const ULONG count = --references_;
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
        if (edit_ && id == UIA_ValuePatternId) {
            *out = static_cast<IValueProvider*>(this);
            AddRef();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID id, VARIANT* out) noexcept override {
        if (!out) return E_POINTER;
        VariantInit(out);
        const auto [view, n] = read();
        if (!n) return UIA_E_ELEMENTNOTAVAILABLE;
        switch (id) {
        case UIA_NamePropertyId: return string(n->name, out);
        case UIA_ControlTypePropertyId: number(out, role(n->role)); break;
        case UIA_IsEnabledPropertyId: boolean(out, n->enabled); break;
        case UIA_IsKeyboardFocusablePropertyId: boolean(out, n->focusable); break;
        case UIA_HasKeyboardFocusPropertyId: boolean(out, n->focused); break;
        case UIA_IsControlElementPropertyId:
        case UIA_IsContentElementPropertyId: boolean(out, true); break;
        case UIA_IsOffscreenPropertyId: boolean(out, view->offscreen || n->bounds.width == 0 || n->bounds.height == 0); break;
        case UIA_FrameworkIdPropertyId: return string(u"GraphicsUI", out);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        const auto [view, n] = read();
        if (!n) return UIA_E_ELEMENTNOTAVAILABLE;
        return root_ ? UiaHostProviderFromHwnd(view->window, out) : S_OK;
    }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction, IRawElementProviderFragment** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        const auto [view, n] = read();
        if (!n) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto& all = view->elements;
        const auto current = all.begin() + (n - all.data());
        auto found = all.end();
        switch (direction) {
        case NavigateDirection_Parent:
            found = std::find_if(all.begin(), all.end(), [&](const auto& e) { return e.element.id == n->parent; });
            break;
        case NavigateDirection_FirstChild:
            found = std::find_if(current + 1, all.end(), [&](const auto& e) { return e.parent == n->element.id; });
            break;
        case NavigateDirection_LastChild:
            for (auto it = current + 1; it != all.end(); ++it) if (it->parent == n->element.id) found = it;
            break;
        case NavigateDirection_NextSibling:
            if (!root_) found = std::find_if(current + 1, all.end(), [&](const auto& e) { return e.parent == n->parent; });
            break;
        case NavigateDirection_PreviousSibling:
            if (!root_) for (auto it = all.begin(); it != current; ++it) if (it->parent == n->parent) found = it;
            break;
        }
        return make(found == all.end() ? nullptr : &*found, out);
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (!read().node) return UIA_E_ELEMENTNOTAVAILABLE;
        if (root_) return S_OK;
        auto* array = SafeArrayCreateVector(VT_I4, 0, 3);
        if (!array) return E_OUTOFMEMORY;
        LONG key[] = {UiaAppendRuntimeId, element_.id, static_cast<LONG>(element_.generation)};
        for (LONG i = 0; i < 3; ++i) {
            const HRESULT hr = SafeArrayPutElement(array, &i, &key[i]);
            if (FAILED(hr)) { SafeArrayDestroy(array); return hr; }
        }
        *out = array;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* out) noexcept override {
        if (!out) return E_POINTER;
        *out = {};
        const auto r = read();
        if (!r.node) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto b = r.node->bounds;
        *out = {double(b.x), double(b.y), double(b.width), double(b.height)};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        return read().node ? S_OK : UIA_E_ELEMENTNOTAVAILABLE;
    }
    HRESULT STDMETHODCALLTYPE SetFocus() noexcept override { return read().node ? UIA_E_NOTSUPPORTED : UIA_E_ELEMENTNOTAVAILABLE; }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        const auto r = read();
        if (!r.node) return UIA_E_ELEMENTNOTAVAILABLE;
        return make(&r.view->elements.front(), out);
    }
    HRESULT STDMETHODCALLTYPE ElementProviderFromPoint(double x, double y, IRawElementProviderFragment** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        const auto r = read();
        if (!r.node) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!std::isfinite(x) || !std::isfinite(y)) return E_INVALIDARG;
        for (auto it = r.view->elements.rbegin(); it != r.view->elements.rend(); ++it) {
            const auto b = it->bounds;
            if (x >= b.x && x < b.x + b.width && y >= b.y && y < b.y + b.height) return make(&*it, out);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetFocus(IRawElementProviderFragment** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        const auto r = read();
        if (!r.node) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto& range = r.view->elements;
        auto found = std::find_if(range.begin(), range.end(), [](const auto& e) { return e.focused; });
        return make(found == range.end() ? nullptr : &*found, out);
    }
    HRESULT STDMETHODCALLTYPE SetValue(LPCWSTR) noexcept override { return read().node ? UIA_E_NOTSUPPORTED : UIA_E_ELEMENTNOTAVAILABLE; }
    HRESULT STDMETHODCALLTYPE get_IsReadOnly(BOOL* out) noexcept override {
        if (!out) return E_POINTER;
        *out = TRUE;
        return read().node ? S_OK : UIA_E_ELEMENTNOTAVAILABLE;
    }
    HRESULT STDMETHODCALLTYPE get_Value(BSTR* out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        const auto r = read();
        if (!r.node) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!r.node->value) return UIA_E_NOTSUPPORTED;
        return string(*r.node->value, out);
    }
};
}

void publish(const std::shared_ptr<Automation>& bridge, HWND hwnd, const Input& model) {
    auto snapshot = std::make_shared<AutomationView>();
    snapshot->window = hwnd;
    snapshot->offscreen = !IsWindowVisible(hwnd);
    snapshot->elements = model.semantics();
    POINT origin{};
    if (!ClientToScreen(hwnd, &origin)) return;
    for (auto& e : snapshot->elements) {
        e.bounds.x += origin.x;
        e.bounds.y += origin.y;
    }
    if (snapshot->elements.empty()) bridge->current.store(nullptr);
    else bridge->current.store(std::move(snapshot));
}
HRESULT automation_root(const std::shared_ptr<Automation>& bridge, IRawElementProviderSimple** result) noexcept {
    if (!result) return E_POINTER;
    *result = nullptr;
    const auto view = bridge->current.load();
    if (!view) return UIA_E_ELEMENTNOTAVAILABLE;
    auto* provider = new (std::nothrow) Provider(bridge, view->elements.front());
    if (!provider) return E_OUTOFMEMORY;
    *result = provider;
    return S_OK;
}
} // namespace graphics_ui::platform_input
