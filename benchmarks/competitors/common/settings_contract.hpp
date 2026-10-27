#pragma once
#include "settings_style.hpp"
#include "settings_fixture.hpp"
#include <cmath>
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <string>
#include <vector>

namespace experiment {
using Model = graphics_ui::research::SettingsModel;
enum class Control { volume, notifications, language, username, dark, save };
enum class Key { down, enter, tab, space, select_all, backspace };
inline constexpr const char* names[]={"volume","notifications","language","username","dark","save"};
inline constexpr style::Rect reference[]={style::volume,style::notifications,style::language,style::username,style::dark,style::save};
inline bool same(const Model& a,const Model& b) {
    return a.volume==b.volume && a.notifications==b.notifications && a.language==b.language &&
        a.username==b.username && a.dark==b.dark && a.save_count==b.save_count;
}
struct Check { std::string id, detail; bool passed; };
struct SettingsContract {
    std::vector<Check> checks;
    std::vector<style::Rect> bounds;
    std::string prefix, framework;
    bool complete=false;
    int stage=0;
    SettingsContract(std::string path,std::string name):prefix(std::move(path)),framework(std::move(name)) {}
    void check(bool pass,std::string id,std::string detail) {
        checks.push_back({std::move(id),std::move(detail),pass});
        if(!pass) throw std::runtime_error(checks.back().id+": "+checks.back().detail);
    }
    void write() const {
        std::ofstream f(prefix+"-checks.json");
        f<<"{\"schema_version\":1,\"framework\":"<<std::quoted(framework)<<",\"presentation_revision\":"<<style::revision
         <<",\"complete\":"<<(complete?"true":"false")<<",\"stage\":"<<stage
         <<",\"injection\":\"framework pointer/key/text APIs; not OS input or IME\",\"native_widget_skins_equal\":false,\"checks\":[";
        for(std::size_t i=0;i<checks.size();++i) {
            const auto& c=checks[i]; f<<(i?",":"")<<"{\"id\":"<<std::quoted(c.id)<<",\"passed\":"<<(c.passed?"true":"false")<<",\"detail\":"<<std::quoted(c.detail)<<"}";
        }
        f<<"],\"control_bounds\":[";
        for(std::size_t i=0;i<bounds.size();++i) { auto r=bounds[i]; f<<(i?",":"")<<"{\"id\":"<<std::quoted(names[i])<<",\"x\":"<<r.x<<",\"y\":"<<r.y<<",\"width\":"<<r.w<<",\"height\":"<<r.h<<"}"; }
        f<<"]}\n";
        if(!f) throw std::runtime_error("Cannot write Settings checks");
    }
    template<class Driver> void advance(Driver& d) {
        try {
            switch(stage) {
            case 0: {
                check(same(d.model(),graphics_ui::research::fixture_case::initial()),"S.initial","All initial model fields match JSON");
                for(int i=0;i<6;++i) {
                    auto r=d.rect(static_cast<Control>(i)), e=reference[i]; bounds.push_back(r);
                    bool toggle=i==1||i==4;
                    check(std::abs(r.x-e.x)<=1 && std::abs((r.y+r.h/2)-(e.y+e.h/2))<=1 &&
                        (toggle?(r.w>=18 && r.w<=e.w+1 && r.h>=18):std::abs(r.w-e.w)<=1 && std::abs(r.h-e.h)<=1),
                        std::string("S.geometry.")+names[i],"Observed logical control bounds match the presentation fixture");
                }
                d.capture(prefix+"-dark"); break;
            }
            case 1: { auto m=graphics_ui::research::fixture_case::initial(); m.volume=33; m.notifications=false; m.language="日本語"; m.username="From C++"; d.set_model(m); break; }
            case 2: { auto m=d.view(); check(m.volume==33 && !m.notifications && m.language=="日本語" && m.username=="From C++","S.model-to-view","C++ changes reach actual control values"); d.set_model(graphics_ui::research::fixture_case::initial()); break; }
            case 3: d.slider(75); break;
            case 4: check(d.model().volume==75,"S.slider-input","Pointer interaction updates volume to 75; observed="+std::to_string(d.model().volume)); d.click(Control::notifications); break;
            case 5: check(!d.model().notifications,"S.toggle-input","Pointer toggle updates C++-visible model"); d.click(Control::language); break;
            case 6: d.key(Key::down); break;
            case 7: d.key(Key::enter); break;
            case 8: check(d.model().language=="한국어","S.combo-input","Popup keyboard selection updates language"); d.click(Control::username); break;
            case 9: d.key(Key::select_all); break;
            case 10: d.key(Key::backspace); break;
            case 11: check(d.model().username.empty(),"S.text-delete","Ctrl+A and Backspace clear username"); d.click(Control::save); break;
            case 12: check(d.invalid() && d.model().save_count==0,"S.validation-empty","Empty username rejects pointer Save and displays error"); d.click(Control::username); break;
            case 13: d.text(std::string(33,'x')); break;
            case 14: d.click(Control::save); break;
            case 15: check(d.invalid() && d.model().save_count==0,"S.validation-limit","33 code points reject Save"); d.click(Control::username); break;
            case 16: d.key(Key::select_all); break;
            case 17: d.key(Key::backspace); break;
            case 18: d.text("홍길동"); break;
            case 19: check(d.model().username=="홍길동" && d.focused(Control::username),"S.unicode-input-focus","Committed UTF-8 text input updates model while input holds focus"); d.key(Key::tab); break;
            case 20: check(d.focused(Control::dark),"S.tab-to-toggle","Tab moves from username to theme toggle"); d.key(Key::space); break;
            case 21: check(!d.model().dark,"S.theme-keyboard","Space toggles Light theme"); d.key(Key::tab); break;
            case 22: check(d.focused(Control::save),"S.tab-to-save","Tab moves to Save button"); d.key(Key::space); break;
            case 23: check(!d.invalid() && same(d.model(),graphics_ui::research::fixture_case::expected()),"S.final-keyboard-save","Keyboard Save produces every expected JSON field and clears validation"); break;
            case 24: d.capture(prefix+"-light"); complete=true; write(); break;
            default: break;
            }
            ++stage;
        } catch(...) { write(); throw; }
    }
};
}
