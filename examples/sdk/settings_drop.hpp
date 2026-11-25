#pragma once

#include "settings_text.hpp"

#include <ole2.h>
#include <wrl/implements.h>

namespace graphics_ui::example::win32 {

class OleApartment {
public:
    OleApartment() { require(SUCCEEDED(OleInitialize(nullptr)), "Initialize Settings OLE apartment"); }
    ~OleApartment() { OleUninitialize(); }
    OleApartment(const OleApartment&) = delete;
};

class NameDropTarget final : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IDropTarget> {
public:
    NameDropTarget(std::function<bool(POINTL)> hit, std::function<bool(std::string_view)> commit)
        : hit_(std::move(hit)), commit_(std::move(commit)) {}

    void retire() noexcept {
        entered_ = false;
        hit_ = {};
        commit_ = {};
    }

    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* data, DWORD, POINTL point, DWORD* effect) noexcept override try {
        entered_ = false;
        if (!effect) return E_POINTER;
        auto format = unicodeText();
        entered_ = hit_ && data && data->QueryGetData(&format) == S_OK && hit_;
        return DragOver(0, point, effect);
    } catch (...) { *effect = DROPEFFECT_NONE; return E_FAIL; }

    HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL point, DWORD* effect) noexcept override try {
        if (!effect) return E_POINTER;
        const bool copy = (*effect & DROPEFFECT_COPY) != 0;
        *effect = DROPEFFECT_NONE;
        if (copy && entered_ && hit_ && hit_(point)) *effect = DROPEFFECT_COPY;
        return S_OK;
    } catch (...) { *effect = DROPEFFECT_NONE; return E_FAIL; }

    HRESULT STDMETHODCALLTYPE DragLeave() noexcept override { entered_ = false; return S_OK; }

    HRESULT STDMETHODCALLTYPE Drop(IDataObject* data, DWORD, POINTL point, DWORD* effect) noexcept override try {
        const bool entered = std::exchange(entered_, false);
        if (!effect) return E_POINTER;
        const bool copy = (*effect & DROPEFFECT_COPY) != 0;
        *effect = DROPEFFECT_NONE;
        if (!data || !copy || !entered || !hit_ || !hit_(point)) return S_OK;
        auto format = unicodeText();
        STGMEDIUM medium{};
        if (FAILED(data->GetData(&format, &medium))) return S_OK;
        struct Release { STGMEDIUM& medium; ~Release() { ReleaseStgMedium(&medium); } } release{medium};
        if (medium.tymed != TYMED_HGLOBAL) return S_OK;
        auto text = readNameText(medium.hGlobal);
        // OLE can dispatch window messages during GetData. Recheck the target before committing.
        if (text && !text->empty() && hit_ && hit_(point) && commit_ && commit_(*text)) *effect = DROPEFFECT_COPY;
        return S_OK;
    } catch (const std::bad_alloc&) { *effect = DROPEFFECT_NONE; return E_OUTOFMEMORY; }
      catch (...) { *effect = DROPEFFECT_NONE; return E_FAIL; }

private:
    static FORMATETC unicodeText() noexcept { return {CF_UNICODETEXT, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL}; }
    std::function<bool(POINTL)> hit_;
    std::function<bool(std::string_view)> commit_;
    bool entered_{};
};

class NameDropRegistration {
public:
    NameDropRegistration(HWND window, std::function<bool(POINTL)> hit, std::function<bool(std::string_view)> commit)
        : window_(window), target_(Microsoft::WRL::Make<NameDropTarget>(std::move(hit), std::move(commit))) {
        require(target_ && SUCCEEDED(RegisterDragDrop(window_, target_.Get())), "Register Settings OLE text drop target");
    }
    ~NameDropRegistration() {
        target_->retire();
        RevokeDragDrop(window_);
    }
    NameDropRegistration(const NameDropRegistration&) = delete;
    IDropTarget& target() const noexcept { return *target_.Get(); }

private:
    HWND window_;
    Microsoft::WRL::ComPtr<NameDropTarget> target_;
};

} // namespace graphics_ui::example::win32
