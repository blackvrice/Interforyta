#include "allocation_observer.hpp"
#include <atomic>
#include <cstdlib>
#include <limits>
#include <malloc.h>
#include <new>
#include <ostream>
#include <windows.h>

namespace graphics_ui::allocation_study {
namespace {
struct Slot {void* pointer{};std::uint64_t id{},bytes{},epoch{};Kind kind{};unsigned state{};};
struct Event {bool allocation{};std::uint64_t id{},bytes{},hint{};std::size_t alignment{};int operation{};Kind kind{};bool sized{};};
struct Session {
    bool running{};DWORD thread{};std::uint64_t epoch{},faults{},next_id{1},allocated{},freed{},live{},peak{},allocations{},frees{};
    std::size_t blocks{},high_water{},event_count{},dropped{},slot_limit{},event_limit{},excluded_allocations{},excluded_frees{},null_deletes{};
    std::size_t failed_attempts{},reentrant_calls{},thread_violations{},out_of_scope_frees{};
    const char* operations[64]{};int operation_count{},current{-1};
};
struct Storage {
    std::atomic_flag lock=ATOMIC_FLAG_INIT;
    Slot slots[ledger_capacity]{};Event events[event_capacity]{};Session session{};
    std::uint64_t epoch{};unsigned fail_attempts{};bool inject_reentry{};
    void* reuse_pointer{};bool reuse_busy{};
};
constinit Storage storage;
thread_local bool inside_hook=false;
struct Lock {Lock(){while(storage.lock.test_and_set(std::memory_order_acquire)){};}~Lock(){storage.lock.clear(std::memory_order_release);}};
struct Hook {Hook(){inside_hook=true;}~Hook(){inside_hook=false;}};
bool aligned(Kind kind){return kind==Kind::aligned_scalar||kind==Kind::aligned_array;}
const char* kind_name(Kind kind){switch(kind){case Kind::scalar:return "scalar";case Kind::array:return "array";case Kind::aligned_scalar:return "aligned-scalar";case Kind::aligned_array:return "aligned-array";}return "invalid";}
std::size_t bucket(void* pointer){return (reinterpret_cast<std::uintptr_t>(pointer)>>4)%ledger_capacity;}
Slot* find(void* pointer) {
    Slot* dead=nullptr;const auto start=bucket(pointer);
    for(std::size_t i=0;i<ledger_capacity;++i){auto& slot=storage.slots[(start+i)%ledger_capacity];if(!slot.state)break;
        if(slot.pointer==pointer){if(slot.state==1)return &slot;if(slot.state==2)dead=&slot;}}
    return dead;
}
Slot* insert(void* pointer) {
    Slot* reusable=nullptr;const auto start=bucket(pointer);
    for(std::size_t i=0;i<ledger_capacity;++i){auto& slot=storage.slots[(start+i)%ledger_capacity];
        if(slot.state==2&&!reusable)reusable=&slot;
        if(!slot.state)return reusable?reusable:&slot;}
    return reusable;
}
bool add(std::uint64_t& destination,std::uint64_t value) {
    if(value>std::numeric_limits<std::uint64_t>::max()-destination){storage.session.faults|=counter_overflow;return false;}
    destination+=value;return true;
}
void check_thread(){auto& s=storage.session;if(GetCurrentThreadId()!=s.thread){s.faults|=thread_violation;++s.thread_violations;}}
void event(Event value) {
    auto& s=storage.session;
    if(s.event_count>=s.event_limit||s.event_count>=event_capacity){s.faults|=event_overflow;++s.dropped;return;}
    storage.events[s.event_count++]=value;
}
void* raw_allocate(std::size_t bytes,std::size_t alignment) {
    const auto amount=bytes?bytes:1;
    return alignment?_aligned_malloc(amount,alignment<sizeof(void*)?sizeof(void*):alignment):std::malloc(amount);
}
void raw_free(void* pointer,bool is_aligned){if(is_aligned)_aligned_free(pointer);else std::free(pointer);}
void* backing(std::size_t bytes,std::size_t alignment) {
    if(storage.reuse_pointer&&!alignment&&bytes<=32&&!storage.reuse_busy){storage.reuse_busy=true;return storage.reuse_pointer;}
    return raw_allocate(bytes,alignment);
}
void release_backing(void* pointer,bool is_aligned){if(pointer==storage.reuse_pointer)storage.reuse_busy=false;else raw_free(pointer,is_aligned);}
bool release_check(Slot* slot,Kind kind) {
    auto& s=storage.session;
    if(!slot){s.faults|=unknown_free;return false;}
    if(slot->state!=1){s.faults|=double_free;return false;}
    if(slot->kind!=kind){s.faults|=family_mismatch;return false;}
    return true;
}
}

void* allocate(std::size_t bytes,Kind kind,std::size_t alignment) {
    if(inside_hook){++storage.session.reentrant_calls;storage.session.faults|=reentrancy;auto* pointer=raw_allocate(bytes,alignment);if(!pointer)throw std::bad_alloc();return pointer;}
    Hook hook;
    for(;;) {
        {
            Lock lock;auto& s=storage.session;const bool observed=s.running&&s.current>=0;
            if(observed)check_thread();
            void* pointer=nullptr;
            if(storage.fail_attempts&&observed)--storage.fail_attempts;
            else pointer=backing(bytes,alignment);
            if(pointer) {
                auto* slot=insert(pointer);
                if(!slot){if(s.running)s.faults|=ledger_overflow;release_backing(pointer,aligned(kind));throw std::bad_alloc();}
                *slot=Slot{pointer,0,bytes,0,kind,1};
                if(observed) {
                    if(s.blocks>=s.slot_limit)s.faults|=ledger_overflow;
                    slot->id=s.next_id;if(s.next_id==std::numeric_limits<std::uint64_t>::max())s.faults|=counter_overflow;else ++s.next_id;
                    slot->epoch=s.epoch;add(s.allocated,bytes);add(s.live,bytes);++s.allocations;++s.blocks;
                    if(s.live>s.peak)s.peak=s.live;if(s.blocks>s.high_water)s.high_water=s.blocks;
                    event(Event{true,slot->id,bytes,0,alignment,s.current,kind,false});
                    if(storage.inject_reentry){storage.inject_reentry=false;auto* nested=::operator new(9);::operator delete(nested);}
                } else if(s.running)++s.excluded_allocations;
                return pointer;
            }
            if(observed){s.faults|=failed_allocation;++s.failed_attempts;}
        }
        auto handler=std::get_new_handler();if(!handler)throw std::bad_alloc();
        // User new_handler code is outside the observer's critical section and
        // may allocate normally. It is not an observer-recursion fault.
        inside_hook=false;
        try{handler();}catch(...){inside_hook=true;throw;}
        inside_hook=true;
    }
}
void deallocate(void* pointer,Kind kind,bool sized,std::size_t hint) noexcept {
    if(inside_hook){++storage.session.reentrant_calls;storage.session.faults|=reentrancy;raw_free(pointer,aligned(kind));return;}
    Hook hook;Lock lock;auto& s=storage.session;
    if(!pointer){if(s.running)++s.null_deletes;return;}
    auto* slot=find(pointer);
    if(!slot){if(s.running)release_check(slot,kind);raw_free(pointer,aligned(kind));return;}
    if(slot->state!=1){if(s.running)release_check(slot,kind);return;}
    const auto actual_kind=slot->kind;
    if(s.running&&slot->kind!=kind)s.faults|=family_mismatch;
    if(s.running&&slot->epoch==s.epoch&&slot->id) {
        check_thread();if(s.current<0){s.faults|=out_of_scope_free;++s.out_of_scope_frees;}
        add(s.freed,slot->bytes);if(s.live<slot->bytes||!s.blocks)s.faults|=counter_overflow;else{s.live-=slot->bytes;--s.blocks;}
        ++s.frees;event(Event{false,slot->id,slot->bytes,hint,0,s.current,kind,sized});
    } else if(s.running)++s.excluded_frees;
    slot->state=2;release_backing(pointer,aligned(actual_kind));
}
void begin(std::size_t slots,std::size_t events) {
    Lock lock;auto& s=storage.session;
    if(s.running||!slots||slots>ledger_capacity||!events||events>event_capacity)std::abort();
    for(const auto& slot:storage.slots)if(slot.state==1&&slot.id)std::abort();
    s=Session{};s.running=true;s.thread=GetCurrentThreadId();s.epoch=++storage.epoch;s.slot_limit=slots;s.event_limit=events;
    storage.fail_attempts=0;storage.inject_reentry=false;
}
void enter(const char* name){Lock lock;auto& s=storage.session;if(!s.running||s.current>=0||s.operation_count==64){s.faults|=operation_error;return;}check_thread();s.current=s.operation_count;s.operations[s.operation_count++]=name;}
void leave(){Lock lock;auto& s=storage.session;if(s.current<0)s.faults|=operation_error;s.current=-1;}
void finish(){Lock lock;auto& s=storage.session;if(s.current>=0)s.faults|=operation_error;if(s.blocks||s.live||s.allocated!=s.freed)s.faults|=unbalanced;s.running=false;}
std::uint64_t faults(){Lock lock;return storage.session.faults;}
std::size_t live_blocks(){Lock lock;return storage.session.blocks;}
void fail_next_attempts(unsigned count){Lock lock;storage.fail_attempts=count;}
void inject_reentry_once(){Lock lock;storage.inject_reentry=true;}
void test_release_attempt(void* pointer,Kind kind){Lock lock;release_check(find(pointer),kind);}
void test_counter_overflow(){Lock lock;auto value=std::numeric_limits<std::uint64_t>::max();(void)add(value,1);}
void enable_reuse_backing(){Lock lock;if(storage.reuse_pointer)std::abort();storage.reuse_pointer=std::malloc(32);if(!storage.reuse_pointer)std::abort();storage.reuse_busy=false;}
void disable_reuse_backing(){Lock lock;if(storage.reuse_busy)std::abort();std::free(storage.reuse_pointer);storage.reuse_pointer=nullptr;}
void emit(std::ostream& out) {
    const auto& s=storage.session;if(s.running)std::abort();
    out<<"{\"fault_mask\":"<<s.faults<<",\"allocated_bytes\":"<<s.allocated<<",\"freed_bytes\":"<<s.freed<<",\"live_requested_bytes\":"<<s.live
        <<",\"peak_live_requested_bytes\":"<<s.peak<<",\"total_allocations\":"<<s.allocations<<",\"total_frees\":"<<s.frees<<",\"live_blocks\":"<<s.blocks
        <<",\"max_live_blocks\":"<<s.high_water<<",\"ledger_capacity\":"<<s.slot_limit<<",\"event_capacity\":"<<s.event_limit
        <<",\"physical_ledger_capacity\":"<<ledger_capacity<<",\"physical_event_capacity\":"<<event_capacity<<",\"observer_static_bytes\":"<<sizeof(Storage)
        <<",\"dropped_events\":"<<s.dropped<<",\"failed_attempts\":"<<s.failed_attempts<<",\"reentrant_calls\":"<<s.reentrant_calls
        <<",\"thread_violations\":"<<s.thread_violations<<",\"out_of_scope_frees\":"<<s.out_of_scope_frees<<",\"excluded_allocations\":"<<s.excluded_allocations
        <<",\"excluded_frees\":"<<s.excluded_frees<<",\"null_deletes\":"<<s.null_deletes<<",\"records\":[";
    for(int op=0;op<s.operation_count;++op){if(op)out<<',';out<<"{\"operation\":\""<<s.operations[op]<<"\",\"events\":[";bool first=true;
        for(std::size_t i=0;i<s.event_count;++i){const auto& e=storage.events[i];if(e.operation!=op)continue;if(!first)out<<',';first=false;
            out<<"{\"event\":\""<<(e.allocation?"allocate":"free")<<"\",\"id\":"<<e.id<<",\"kind\":\""<<kind_name(e.kind)<<'"';
            if(e.allocation){out<<",\"bytes\":"<<e.bytes<<",\"alignment\":";if(e.alignment)out<<e.alignment;else out<<"null";}
            else {out<<",\"supplied_size\":";if(e.sized)out<<e.hint;else out<<"null";}out<<'}';}
        out<<"]}";}
    // Invalid out-of-scope events are explicit; never silently attributed to a valid operation.
    out<<"],\"out_of_scope_events\":[";bool first=true;for(std::size_t i=0;i<s.event_count;++i){const auto& e=storage.events[i];if(e.operation>=0)continue;if(!first)out<<',';first=false;out<<"{\"event\":\"free\",\"id\":"<<e.id<<"}";}out<<"]}";
}
}

using graphics_ui::allocation_study::Kind;
void* operator new(std::size_t n){return graphics_ui::allocation_study::allocate(n,Kind::scalar,0);}
void* operator new[](std::size_t n){return graphics_ui::allocation_study::allocate(n,Kind::array,0);}
void* operator new(std::size_t n,std::align_val_t a){return graphics_ui::allocation_study::allocate(n,Kind::aligned_scalar,static_cast<std::size_t>(a));}
void* operator new[](std::size_t n,std::align_val_t a){return graphics_ui::allocation_study::allocate(n,Kind::aligned_array,static_cast<std::size_t>(a));}
#define GUI_NOTHROW_NEW(signature, expression) void* operator new signature noexcept {try{return expression;}catch(...){return nullptr;}}
GUI_NOTHROW_NEW((std::size_t n,const std::nothrow_t&),::operator new(n))
void* operator new[](std::size_t n,const std::nothrow_t&) noexcept {try{return ::operator new[](n);}catch(...){return nullptr;}}
GUI_NOTHROW_NEW((std::size_t n,std::align_val_t a,const std::nothrow_t&),::operator new(n,a))
void* operator new[](std::size_t n,std::align_val_t a,const std::nothrow_t&) noexcept {try{return ::operator new[](n,a);}catch(...){return nullptr;}}
#undef GUI_NOTHROW_NEW
#define GUI_DELETE(signature,kind,sized,hint) void operator delete signature noexcept {graphics_ui::allocation_study::deallocate(p,Kind::kind,sized,hint);}
GUI_DELETE((void* p),scalar,false,0)
void operator delete[](void* p) noexcept {graphics_ui::allocation_study::deallocate(p,Kind::array,false,0);}
GUI_DELETE((void* p,std::size_t n),scalar,true,n)
void operator delete[](void* p,std::size_t n) noexcept {graphics_ui::allocation_study::deallocate(p,Kind::array,true,n);}
GUI_DELETE((void* p,std::align_val_t),aligned_scalar,false,0)
void operator delete[](void* p,std::align_val_t) noexcept {graphics_ui::allocation_study::deallocate(p,Kind::aligned_array,false,0);}
GUI_DELETE((void* p,std::size_t n,std::align_val_t),aligned_scalar,true,n)
void operator delete[](void* p,std::size_t n,std::align_val_t) noexcept {graphics_ui::allocation_study::deallocate(p,Kind::aligned_array,true,n);}
GUI_DELETE((void* p,const std::nothrow_t&),scalar,false,0)
void operator delete[](void* p,const std::nothrow_t&) noexcept {graphics_ui::allocation_study::deallocate(p,Kind::array,false,0);}
GUI_DELETE((void* p,std::align_val_t,const std::nothrow_t&),aligned_scalar,false,0)
void operator delete[](void* p,std::align_val_t,const std::nothrow_t&) noexcept {graphics_ui::allocation_study::deallocate(p,Kind::aligned_array,false,0);}
#undef GUI_DELETE
