#pragma once

#include "settings_drop.hpp"

namespace graphics_ui::example::win32 {

// A real IDataObject fixture for the registered OLE target. It can provide malformed transport data.
class DropTextFixture final : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IDataObject> {
public:
    explicit DropTextFixture(std::wstring text, bool supported = true, bool terminated = true)
        : value_(std::move(text)), supported_(supported), terminated_(terminated) {}

    HRESULT STDMETHODCALLTYPE QueryGetData(FORMATETC* format) noexcept override {
        if (!format) return E_POINTER;
        return supported_ && format->cfFormat == CF_UNICODETEXT && format->dwAspect == DVASPECT_CONTENT &&
            format->lindex == -1 && (format->tymed & TYMED_HGLOBAL) ? S_OK : DV_E_FORMATETC;
    }

    HRESULT STDMETHODCALLTYPE GetData(FORMATETC* format, STGMEDIUM* medium) noexcept override {
        if (!medium) return E_POINTER;
        *medium = {};
        const auto supported = QueryGetData(format);
        if (FAILED(supported)) return supported;
        auto memory = GlobalAlloc(GMEM_MOVEABLE, (value_.size() + 1) * sizeof(wchar_t));
        if (!memory) return E_OUTOFMEMORY;
        const auto storage = static_cast<wchar_t*>(GlobalLock(memory));
        if (!storage) { GlobalFree(memory); return E_OUTOFMEMORY; }
        const auto capacity = GlobalSize(memory) / sizeof(wchar_t);
        std::fill_n(storage, capacity, L'x');
        std::ranges::copy(value_, storage);
        if (terminated_) storage[value_.size()] = L'\0';
        GlobalUnlock(memory);
        medium->tymed = TYMED_HGLOBAL;
        medium->hGlobal = memory;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetDataHere(FORMATETC*, STGMEDIUM*) noexcept override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetCanonicalFormatEtc(FORMATETC*, FORMATETC* out) noexcept override {
        if (out) out->ptd = nullptr;
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE SetData(FORMATETC*, STGMEDIUM*, BOOL) noexcept override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE EnumFormatEtc(DWORD, IEnumFORMATETC**) noexcept override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE DAdvise(FORMATETC*, DWORD, IAdviseSink*, DWORD*) noexcept override { return OLE_E_ADVISENOTSUPPORTED; }
    HRESULT STDMETHODCALLTYPE DUnadvise(DWORD) noexcept override { return OLE_E_ADVISENOTSUPPORTED; }
    HRESULT STDMETHODCALLTYPE EnumDAdvise(IEnumSTATDATA**) noexcept override { return OLE_E_ADVISENOTSUPPORTED; }

private:
    const std::wstring value_;
    const bool supported_, terminated_;
};

} // namespace graphics_ui::example::win32
