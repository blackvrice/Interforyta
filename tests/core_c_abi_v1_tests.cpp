// P34-01: C ABI v1 계약 보완 검증 (Owner Thread 검증 · 타 스레드 GUI_STATUS_WRONG_THREAD ·
// 호출자 버퍼/메모리 계약 · Windows DLL Export & GUI_C_CALL 동적 호출).

#include <graphics-ui/c_api/graphics_ui_c.h>

#include <cstring>
#include <iostream>
#include <string>
#include <thread>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    }
}

void testStaticCAbiContracts() {
    expect(gui_c_abi_version() == GUI_C_ABI_VERSION, "static: ABI version == 1");
    const char* ver = gui_c_version_string();
    expect(ver != nullptr && std::strlen(ver) >= 5, "static: version string non-empty");

    // NULL 인자 거부.
    expect(gui_theme_manager_create(nullptr) == GUI_STATUS_INVALID_ARGUMENT, "static: create(null) rejected");
    expect(gui_theme_manager_destroy_checked(nullptr) == GUI_STATUS_INVALID_ARGUMENT, "static: destroy_checked(null) rejected");
    gui_c_bytes_free(nullptr); // no-op 안전성.

    gui_theme_manager_t* mgr = nullptr;
    expect(gui_theme_manager_create(&mgr) == GUI_STATUS_OK && mgr != nullptr, "static: create succeeds");

    size_t count = 0;
    expect(gui_theme_manager_register_official_themes(mgr, &count) == GUI_STATUS_OK && count >= 50,
           "static: register_official_themes >= 50");
    expect(gui_theme_manager_set_theme(mgr, "nord.dark") == GUI_STATUS_OK, "static: set_theme(nord.dark)");
    expect(gui_theme_manager_set_theme(mgr, "") == GUI_STATUS_INVALID_ARGUMENT, "static: empty theme_id rejected");

    // 호출자 버퍼 크기 조회 계약.
    size_t needed = 0;
    expect(gui_theme_manager_active_theme_id(mgr, nullptr, 0, &needed) == GUI_STATUS_BUFFER_TOO_SMALL &&
               needed == std::strlen("nord.dark"),
           "static: active_theme_id size query reports BUFFER_TOO_SMALL + exact len");
    char small_buf[4]{};
    expect(gui_theme_manager_active_theme_id(mgr, small_buf, sizeof(small_buf), &needed) == GUI_STATUS_BUFFER_TOO_SMALL,
           "static: active_theme_id rejects undersized buffer");
    char buf[64]{};
    expect(gui_theme_manager_active_theme_id(mgr, buf, sizeof(buf), &needed) == GUI_STATUS_OK &&
               std::string(buf) == "nord.dark",
           "static: active_theme_id copies exact string");

    // AOT 내보내기 & 호출자 해제 계약.
    uint8_t* aot = nullptr;
    size_t aot_size = 0;
    expect(gui_theme_manager_export_active_aot(mgr, &aot, &aot_size) == GUI_STATUS_OK &&
               aot != nullptr && aot_size > 16,
           "static: export_active_aot succeeds");
    gui_c_bytes_free(aot);

    // 멀티스레드 Owner Thread 거부 회귀.
    gui_status_t st_reg = GUI_STATUS_OK;
    gui_status_t st_set = GUI_STATUS_OK;
    gui_status_t st_get = GUI_STATUS_OK;
    gui_status_t st_exp = GUI_STATUS_OK;
    gui_status_t st_des = GUI_STATUS_OK;
    std::thread worker([&]() {
        size_t c = 0;
        st_reg = gui_theme_manager_register_official_themes(mgr, &c);
        st_set = gui_theme_manager_set_theme(mgr, "fluent2.dark");
        char b[64]{};
        size_t l = 0;
        st_get = gui_theme_manager_active_theme_id(mgr, b, sizeof(b), &l);
        uint8_t* bytes = nullptr;
        size_t sz = 0;
        st_exp = gui_theme_manager_export_active_aot(mgr, &bytes, &sz);
        st_des = gui_theme_manager_destroy_checked(mgr);
        // void destroy도 타 스레드에서는 객체를 파괴하지 않아야 한다.
        gui_theme_manager_destroy(mgr);
    });
    worker.join();

    expect(st_reg == GUI_STATUS_WRONG_THREAD, "static: worker register_official_themes -> WRONG_THREAD");
    expect(st_set == GUI_STATUS_WRONG_THREAD, "static: worker set_theme -> WRONG_THREAD");
    expect(st_get == GUI_STATUS_WRONG_THREAD, "static: worker active_theme_id -> WRONG_THREAD");
    expect(st_exp == GUI_STATUS_WRONG_THREAD, "static: worker export_active_aot -> WRONG_THREAD");
    expect(st_des == GUI_STATUS_WRONG_THREAD, "static: worker destroy_checked -> WRONG_THREAD");

    // 소유 스레드에서 여전히 정상 동작 및 정상 해제.
    expect(gui_theme_manager_active_theme_id(mgr, buf, sizeof(buf), &needed) == GUI_STATUS_OK &&
               std::string(buf) == "nord.dark",
           "static: handle intact on owner thread after worker rejection");
    expect(gui_theme_manager_destroy_checked(mgr) == GUI_STATUS_OK, "static: owner destroy_checked succeeds");
}

#if defined(_WIN32)
void testSharedDllExports() {
    HMODULE dll = LoadLibraryW(L"InterforytaCApiShared.dll");
    expect(dll != nullptr, "dll: LoadLibraryW(InterforytaCApiShared.dll) succeeds");
    if (!dll) return;

    using FnAbiVer = uint32_t(GUI_C_CALL*)(void);
    using FnVerStr = const char*(GUI_C_CALL*)(void);
    using FnCreate = gui_status_t(GUI_C_CALL*)(gui_theme_manager_t**);
    using FnDestroy = void(GUI_C_CALL*)(gui_theme_manager_t*);
    using FnDestroyChk = gui_status_t(GUI_C_CALL*)(gui_theme_manager_t*);
    using FnReg = gui_status_t(GUI_C_CALL*)(gui_theme_manager_t*, size_t*);
    using FnSet = gui_status_t(GUI_C_CALL*)(gui_theme_manager_t*, const char*);
    using FnActive = gui_status_t(GUI_C_CALL*)(const gui_theme_manager_t*, char*, size_t, size_t*);
    using FnExport = gui_status_t(GUI_C_CALL*)(const gui_theme_manager_t*, uint8_t**, size_t*);
    using FnFree = void(GUI_C_CALL*)(uint8_t*);

    auto pAbiVer = reinterpret_cast<FnAbiVer>(GetProcAddress(dll, "gui_c_abi_version"));
    auto pVerStr = reinterpret_cast<FnVerStr>(GetProcAddress(dll, "gui_c_version_string"));
    auto pCreate = reinterpret_cast<FnCreate>(GetProcAddress(dll, "gui_theme_manager_create"));
    auto pDestroy = reinterpret_cast<FnDestroy>(GetProcAddress(dll, "gui_theme_manager_destroy"));
    auto pDestroyChk = reinterpret_cast<FnDestroyChk>(GetProcAddress(dll, "gui_theme_manager_destroy_checked"));
    auto pReg = reinterpret_cast<FnReg>(GetProcAddress(dll, "gui_theme_manager_register_official_themes"));
    auto pSet = reinterpret_cast<FnSet>(GetProcAddress(dll, "gui_theme_manager_set_theme"));
    auto pActive = reinterpret_cast<FnActive>(GetProcAddress(dll, "gui_theme_manager_active_theme_id"));
    auto pExport = reinterpret_cast<FnExport>(GetProcAddress(dll, "gui_theme_manager_export_active_aot"));
    auto pFree = reinterpret_cast<FnFree>(GetProcAddress(dll, "gui_c_bytes_free"));

    expect(pAbiVer && pVerStr && pCreate && pDestroy && pDestroyChk && pReg && pSet && pActive && pExport && pFree,
           "dll: all 10 C ABI v1 symbols exported");
    if (pAbiVer && pVerStr && pCreate && pDestroyChk && pReg && pSet && pActive && pExport && pFree) {
        expect(pAbiVer() == GUI_C_ABI_VERSION, "dll: gui_c_abi_version == 1");
        gui_theme_manager_t* dmgr = nullptr;
        expect(pCreate(&dmgr) == GUI_STATUS_OK && dmgr != nullptr, "dll: create succeeds");
        size_t cnt = 0;
        expect(pReg(dmgr, &cnt) == GUI_STATUS_OK && cnt >= 50, "dll: register_official_themes >= 50");
        expect(pSet(dmgr, "fluent2.dark") == GUI_STATUS_OK, "dll: set_theme(fluent2.dark)");
        char buf[64]{};
        size_t len = 0;
        expect(pActive(dmgr, buf, sizeof(buf), &len) == GUI_STATUS_OK && std::string(buf) == "fluent2.dark",
               "dll: active_theme_id == fluent2.dark");
        uint8_t* bytes = nullptr;
        size_t sz = 0;
        expect(pExport(dmgr, &bytes, &sz) == GUI_STATUS_OK && bytes != nullptr && sz > 16, "dll: export_active_aot");
        pFree(bytes);

        gui_status_t worker_st = GUI_STATUS_OK;
        std::thread t([&]() { worker_st = pSet(dmgr, "nord.dark"); });
        t.join();
        expect(worker_st == GUI_STATUS_WRONG_THREAD, "dll: cross-thread call returns WRONG_THREAD");
        expect(pDestroyChk(dmgr) == GUI_STATUS_OK, "dll: destroy_checked succeeds");
    }

    FreeLibrary(dll);
}
#endif

} // namespace

int main() {
    testStaticCAbiContracts();
#if defined(_WIN32)
    testSharedDllExports();
#endif
    if (g_failures == 0) {
        std::cout << "core_c_abi_v1_contracts PASS (owner_thread=true, buffer_contract=true, dll_exports=10/10)\n";
        return 0;
    }
    std::cerr << "core_c_abi_v1_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}
