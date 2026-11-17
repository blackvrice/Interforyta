#include "allocation_observer.hpp"
#include <array>
#include <iostream>
#include <memory>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include <windows.h>
#if defined(GUI_ROW_STAGING_COUNTS) || defined(GUI_MODEL_COPY_COUNTS) || defined(GUI_DSL_SCOPE_COUNTS)
#error "Allocation canaries must not contain copy/scope counters"
#endif
namespace a=graphics_ui::allocation_study;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
// Explicit calls through volatile function pointers prevent new-expression
// allocation elision from silently removing the overload reachability test.
__declspec(noinline) void* request(std::size_t bytes,a::Kind kind,bool nothrow=false) {
    if(kind==a::Kind::scalar){if(nothrow){void*(*volatile call)(std::size_t,const std::nothrow_t&) noexcept=&::operator new;return call(bytes,std::nothrow);}void*(*volatile call)(std::size_t)=&::operator new;return call(bytes);}
    if(kind==a::Kind::array){if(nothrow){void*(*volatile call)(std::size_t,const std::nothrow_t&) noexcept=&::operator new[];return call(bytes,std::nothrow);}void*(*volatile call)(std::size_t)=&::operator new[];return call(bytes);}
    if(kind==a::Kind::aligned_scalar){if(nothrow){void*(*volatile call)(std::size_t,std::align_val_t,const std::nothrow_t&) noexcept=&::operator new;return call(bytes,std::align_val_t{64},std::nothrow);}void*(*volatile call)(std::size_t,std::align_val_t)=&::operator new;return call(bytes,std::align_val_t{64});}
    if(nothrow){void*(*volatile call)(std::size_t,std::align_val_t,const std::nothrow_t&) noexcept=&::operator new[];return call(bytes,std::align_val_t{64},std::nothrow);}
    void*(*volatile call)(std::size_t,std::align_val_t)=&::operator new[];return call(bytes,std::align_val_t{64});
}
__declspec(noinline) void release(void* pointer,a::Kind kind,bool sized=false,std::size_t bytes=0) {
    if(kind==a::Kind::scalar){if(sized){void(*volatile call)(void*,std::size_t) noexcept=&::operator delete;call(pointer,bytes);}else{void(*volatile call)(void*) noexcept=&::operator delete;call(pointer);}return;}
    if(kind==a::Kind::array){if(sized){void(*volatile call)(void*,std::size_t) noexcept=&::operator delete[];call(pointer,bytes);}else{void(*volatile call)(void*) noexcept=&::operator delete[];call(pointer);}return;}
    if(kind==a::Kind::aligned_scalar){if(sized){void(*volatile call)(void*,std::size_t,std::align_val_t) noexcept=&::operator delete;call(pointer,bytes,std::align_val_t{64});}else{void(*volatile call)(void*,std::align_val_t) noexcept=&::operator delete;call(pointer,std::align_val_t{64});}return;}
    if(sized){void(*volatile call)(void*,std::size_t,std::align_val_t) noexcept=&::operator delete[];call(pointer,bytes,std::align_val_t{64});}else{void(*volatile call)(void*,std::align_val_t) noexcept=&::operator delete[];call(pointer,std::align_val_t{64});}
}
const std::array kinds={a::Kind::scalar,a::Kind::array,a::Kind::aligned_scalar,a::Kind::aligned_array};
bool first=true;
template<class F> void canary(const char* name,std::uint64_t expected,F work,std::size_t slots=a::ledger_capacity,std::size_t events=a::event_capacity) {
    if(!first)std::cout<<',';first=false;
    std::cout<<"{\"name\":\""<<name<<"\",\"expected_fault_mask\":"<<expected<<",\"injection\":"<<((expected||std::string_view(name)=="pointer-reuse")?"true":"false")<<",\"observer\":";
    a::begin(slots,events);work();a::finish();require(a::faults()==expected,"Unexpected native canary fault mask");a::emit(std::cout);std::cout<<'}';
}
struct Marker {};
struct Cookie {
    static inline int alive=0,fail_after=-1;
    int value=7;
    __declspec(noinline) Cookie(){require(a::live_blocks()>0,"Array allocation elided");if(fail_after==0)throw Marker{};if(fail_after>0)--fail_after;++alive;}
    __declspec(noinline) ~Cookie(){--alive;}
};
struct alignas(64) AlignedCookie : Cookie {char padding[64-sizeof(Cookie)]{};};
struct Throws {char value[8];__declspec(noinline) Throws(){require(a::live_blocks()>0,"Constructor allocation elided");throw Marker{};}};
struct alignas(64) AlignedThrows {char value[64];__declspec(noinline) AlignedThrows(){require(a::live_blocks()>0,"Aligned constructor allocation elided");throw Marker{};}};
unsigned handler_calls=0;
void retry_handler(){++handler_calls;auto* p=request(5,a::Kind::scalar);require(a::live_blocks()>0,"Handler allocation missing");release(p,a::Kind::scalar);}
void throw_handler(){++handler_calls;throw std::bad_alloc();}
DWORD WINAPI worker(void* data){auto* handles=static_cast<HANDLE*>(data);WaitForSingleObject(handles[0],INFINITE);auto* p=request(8,a::Kind::scalar);release(p,a::Kind::scalar);SetEvent(handles[1]);return 0;}
int main() try {
    std::cout<<"{\"schema_version\":1,\"case_id\":\"p2-native-allocation-observer-v1\",\"protocol_sha256\":\""<<GUI_ALLOCATION_OBSERVER_SHA
        <<"\",\"scope\":\"low-level-native-canaries\",\"origin\":\"native\",\"model_memory_observed\":false,\"process_memory_bytes\":null,\"timing_ms\":null,\"canaries\":[";
    canary("families",0,[]{a::Operation op("families");for(auto kind:kinds)for(bool nothrow:{false,true})for(bool sized:{false,true}){
        auto* p=request(24,kind,nothrow);require(p!=nullptr,"Family allocation failed");if(kind==a::Kind::aligned_scalar||kind==a::Kind::aligned_array)require(reinterpret_cast<std::uintptr_t>(p)%64==0,"Alignment differs");
        static_cast<unsigned char*>(p)[0]=42;release(p,kind,sized,24);}});
    canary("zero-null",0,[]{a::Operation op("zero-null");for(auto kind:kinds){auto* p=request(0,kind);require(p!=nullptr,"new(0) returned null");release(p,kind);release(nullptr,kind);}});
    canary("transient",0,[]{void *old=nullptr,*next=nullptr;{a::Operation op("construct");old=request(64,a::Kind::scalar);}
        {a::Operation op("mutate");next=request(32,a::Kind::aligned_array);release(old,a::Kind::scalar);}
        {a::Operation op("owner_release");}{a::Operation op("history_release");release(next,a::Kind::aligned_array,true,32);}});
    canary("array-expressions",0,[]{a::Operation op("array-expressions");
        auto* x=new Cookie[3];require(x[2].value==7&&Cookie::alive==3,"Array construction differs");delete[] x;
        x=new(std::nothrow) Cookie[3];require(x&&Cookie::alive==3,"Nothrow array differs");delete[] x;
        auto* y=new AlignedCookie[3];require(y[2].value==7&&reinterpret_cast<std::uintptr_t>(y)%64==0,"Aligned array differs");delete[] y;
        y=new(std::nothrow) AlignedCookie[3];require(y&&Cookie::alive==3,"Aligned nothrow array differs");delete[] y;
        unsigned caught=0;Cookie::fail_after=1;try{(void)new Cookie[3];}catch(const Marker&){++caught;}
        Cookie::fail_after=1;try{(void)new AlignedCookie[3];}catch(const Marker&){++caught;}Cookie::fail_after=-1;
        require(caught==2&&Cookie::alive==0&&a::live_blocks()==0,"Partial array cleanup differs");});
    canary("constructor-cleanup",0,[]{a::Operation op("constructor-cleanup");unsigned caught=0;
        try{(void)new Throws;}catch(const Marker&){++caught;}try{(void)new(std::nothrow) Throws;}catch(const Marker&){++caught;}
        try{(void)new AlignedThrows;}catch(const Marker&){++caught;}try{(void)new(std::nothrow) AlignedThrows;}catch(const Marker&){++caught;}
        require(caught==4&&a::live_blocks()==0,"Constructor cleanup differs");});
    canary("failure",a::failed_allocation,[]{a::Operation op("failure");auto old=std::set_new_handler(nullptr);for(auto kind:kinds){
        a::fail_next_attempts(1);require(request(16,kind,true)==nullptr,"Nothrow failure did not return null");a::fail_next_attempts(1);bool caught=false;
        try{(void)request(16,kind);}catch(const std::bad_alloc&){caught=true;}require(caught,"Throwing failure did not throw");}std::set_new_handler(old);});
    canary("handler-retry",a::failed_allocation,[]{a::Operation op("handler-retry");handler_calls=0;auto old=std::set_new_handler(retry_handler);a::fail_next_attempts(1);
        auto* p=request(12,a::Kind::scalar);release(p,a::Kind::scalar);std::set_new_handler(old);require(handler_calls==1,"Retry handler count differs");});
    canary("handler-throw",a::failed_allocation,[]{a::Operation op("handler-throw");handler_calls=0;auto old=std::set_new_handler(throw_handler);a::fail_next_attempts(1);
        require(request(12,a::Kind::scalar,true)==nullptr,"Nothrow did not contain handler exception");std::set_new_handler(old);require(handler_calls==1,"Throwing handler count differs");});
    a::enable_reuse_backing();
    canary("pointer-reuse",0,[]{a::Operation op("pointer-reuse");auto* p=request(16,a::Kind::scalar);const auto address=reinterpret_cast<std::uintptr_t>(p);release(p,a::Kind::scalar);
        auto* next=request(16,a::Kind::scalar);require(reinterpret_cast<std::uintptr_t>(next)==address,"Backing did not force pointer reuse");release(next,a::Kind::scalar);});
    a::disable_reuse_backing();
    canary("unknown-free",a::unknown_free,[]{a::Operation op("unknown-free");int stack=0;a::test_release_attempt(&stack,a::Kind::scalar);});
    canary("double-free",a::double_free,[]{a::Operation op("double-free");auto* p=request(8,a::Kind::scalar);const auto address=reinterpret_cast<std::uintptr_t>(p);release(p,a::Kind::scalar);a::test_release_attempt(reinterpret_cast<void*>(address),a::Kind::scalar);});
    canary("family-mismatch",a::family_mismatch,[]{a::Operation op("family-mismatch");auto* p=request(8,a::Kind::scalar);a::test_release_attempt(p,a::Kind::array);release(p,a::Kind::scalar);});
    canary("out-of-scope",a::out_of_scope_free,[]{void* p=nullptr;{a::Operation op("construct");p=request(8,a::Kind::scalar);}release(p,a::Kind::scalar);});
    canary("ledger-capacity",a::ledger_overflow,[]{a::Operation op("ledger-capacity");auto* p=request(8,a::Kind::scalar);auto* q=request(8,a::Kind::scalar);release(p,a::Kind::scalar);release(q,a::Kind::scalar);},1);
    canary("event-capacity",a::event_overflow,[]{a::Operation op("event-capacity");auto* p=request(8,a::Kind::scalar);release(p,a::Kind::scalar);},a::ledger_capacity,1);
    canary("reentry",a::reentrancy,[]{a::Operation op("reentry");a::inject_reentry_once();auto* p=request(8,a::Kind::scalar);release(p,a::Kind::scalar);});
    HANDLE handles[]={CreateEventW(nullptr,FALSE,FALSE,nullptr),CreateEventW(nullptr,FALSE,FALSE,nullptr)};require(handles[0]&&handles[1],"Thread events failed");
    HANDLE thread=CreateThread(nullptr,0,worker,handles,0,nullptr);require(thread!=nullptr,"Thread creation failed");
    canary("thread",a::thread_violation,[&]{a::Operation op("thread");SetEvent(handles[0]);require(WaitForSingleObject(handles[1],10000)==WAIT_OBJECT_0,"Thread canary timed out");});
    WaitForSingleObject(thread,10000);CloseHandle(thread);for(auto handle:handles)CloseHandle(handle);
    canary("counter-overflow",a::counter_overflow,[]{a::Operation op("counter-overflow");a::test_counter_overflow();});
    canary("stl-buffers",0,[]{std::optional<std::string> short_text,long_text;std::optional<std::vector<int>> vector;
        {a::Operation op("short_string");short_text.emplace("short");}{a::Operation op("long_utf8");long_text.emplace();for(int i=0;i<64;++i)long_text->append("가");require(long_text->size()==192,"UTF8 title bytes differ");}
        {a::Operation op("vector");vector.emplace(32,7);require(vector->back()==7,"Vector payload differs");}
        {a::Operation op("release");short_text.reset();long_text.reset();vector.reset();}});
    canary("shared-control-block",0,[]{std::shared_ptr<std::array<char,64>> strong;std::weak_ptr<std::array<char,64>> weak;
        {a::Operation op("construct");strong=std::make_shared<std::array<char,64>>();weak=strong;require(a::live_blocks()>0,"Shared block did not reach observer");}
        {a::Operation op("strong_release");strong.reset();require(weak.expired()&&a::live_blocks()>0,"Weak reference did not retain control block");}
        {a::Operation op("weak_release");weak.reset();require(a::live_blocks()==0,"Control block did not release");}});
    canary("exclusion",0,[]{auto* outside=request(32,a::Kind::scalar);{a::Operation op("measured");auto* inside=request(8,a::Kind::scalar);
        release(outside,a::Kind::scalar);release(inside,a::Kind::scalar);}});
    void* leaked=nullptr;canary("unbalanced",a::unbalanced,[&]{a::Operation op("unbalanced");leaked=request(8,a::Kind::scalar);});release(leaked,a::Kind::scalar);
    std::cout<<"]}\n";
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
