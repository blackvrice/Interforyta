// P33-03: macOS AppKit ApplicationHost 구현체다.
// NSApplication + NSWindow + CAMetalLayer NSView + NSTextInputClient(IME 조합·확정·취소·후보창)
// + NSDraggingDestination + NSAccessibility(SemanticTree 연동)을 구현한다.

#include <graphics-ui/platform/appkit_host.hpp>

#if defined(__APPLE__)

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <QuartzCore/CAMetalLayer.h>

#include <deque>
#include <thread>
#include <unordered_map>

namespace graphics_ui::appkit {
struct HostBridge;
}

@interface GraphicsUIAppKitView : NSView <NSTextInputClient, NSDraggingDestination>
@property (nonatomic, assign) graphics_ui::appkit::HostBridge* bridge;
@property (nonatomic, assign) std::uint64_t windowKey;
@property (nonatomic, strong) NSMutableString* markedTextBuffer;
@property (nonatomic, assign) NSRange markedRangeValue;
@property (nonatomic, assign) NSRange selectedRangeValue;
@property (nonatomic, assign) NSRect logicalCaretRect;
@property (nonatomic, assign) const graphics_ui::core::SemanticTree* semanticTree;
@end

@interface GraphicsUIAppKitWindowDelegate : NSObject <NSWindowDelegate>
@property (nonatomic, assign) graphics_ui::appkit::HostBridge* bridge;
@property (nonatomic, assign) std::uint64_t windowKey;
@end

namespace graphics_ui::appkit {

struct AppKitWindowEntry {
    core::HostWindowHandle handle{};
    NSWindow* window{nil};
    GraphicsUIAppKitView* view{nil};
    GraphicsUIAppKitWindowDelegate* delegate{nil};
    CAMetalLayer* metal_layer{nil};
    double dpi_scale{1.0};
    std::optional<std::uint64_t> active_ime_token;
};

struct HostBridge {
    core::ApplicationHost* app{nullptr};
    std::unordered_map<std::uint64_t, AppKitWindowEntry>* windows{nullptr};
    std::deque<WindowEvent>* event_queue{nullptr};
};

namespace {

std::string fromNSString(NSString* s) {
    if (!s) return {};
    const char* u = [s UTF8String];
    return u ? std::string(u) : std::string{};
}

core::KeyCode mapMacKeyCode(unsigned short kc) {
    switch (kc) {
    case 53: return core::KeyCode::escape;
    case 51: return core::KeyCode::backspace;
    case 48: return core::KeyCode::tab;
    case 36:
    case 76: return core::KeyCode::enter;
    case 123: return core::KeyCode::left;
    case 124: return core::KeyCode::right;
    case 125: return core::KeyCode::down;
    case 126: return core::KeyCode::up;
    default: return core::KeyCode::character;
    }
}

core::KeyModifiers mapMacModifiers(NSEventModifierFlags flags) {
    core::KeyModifiers m{};
    if (flags & NSEventModifierFlagShift) m.shift = true;
    if (flags & NSEventModifierFlagControl) m.control = true;
    if (flags & NSEventModifierFlagOption) m.alt = true;
    if (flags & NSEventModifierFlagCommand) m.meta = true;
    return m;
}

} // namespace

} // namespace graphics_ui::appkit

@implementation GraphicsUIAppKitView

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        self.wantsLayer = YES;
        self.markedTextBuffer = [[NSMutableString alloc] init];
        self.markedRangeValue = NSMakeRange(NSNotFound, 0);
        self.selectedRangeValue = NSMakeRange(0, 0);
        self.logicalCaretRect = NSMakeRect(0, 0, 2, 18);
        [self registerForDraggedTypes:@[NSPasteboardTypeFileURL, NSPasteboardTypeString]];
    }
    return self;
}

- (CALayer*)makeBackingLayer {
    return [CAMetalLayer layer];
}

- (BOOL)wantsUpdateLayer { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)isFlipped { return YES; }

- (graphics_ui::appkit::AppKitWindowEntry*)findEntry {
    if (!self.bridge || !self.bridge->windows) return nullptr;
    auto it = self.bridge->windows->find(self.windowKey);
    return (it == self.bridge->windows->end()) ? nullptr : &it->second;
}

- (void)mouseDown:(NSEvent*)event {
    auto* entry = [self findEntry];
    if (!entry) return;
    NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    graphics_ui::core::PointerEvent ev{};
    ev.action = graphics_ui::core::PointerAction::press;
    ev.button = graphics_ui::core::PointerButton::primary;
    ev.position = {static_cast<double>(p.x), static_cast<double>(p.y)};
    const auto r = self.bridge->app->dispatchPointer(entry->handle, ev);
    self.bridge->event_queue->push_back({entry->handle, graphics_ui::appkit::EventKind::input, r.has_value()});
}

- (void)mouseUp:(NSEvent*)event {
    auto* entry = [self findEntry];
    if (!entry) return;
    NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    graphics_ui::core::PointerEvent ev{};
    ev.action = graphics_ui::core::PointerAction::release;
    ev.button = graphics_ui::core::PointerButton::primary;
    ev.position = {static_cast<double>(p.x), static_cast<double>(p.y)};
    const auto r = self.bridge->app->dispatchPointer(entry->handle, ev);
    self.bridge->event_queue->push_back({entry->handle, graphics_ui::appkit::EventKind::input, r.has_value()});
}

- (void)mouseMoved:(NSEvent*)event {
    auto* entry = [self findEntry];
    if (!entry) return;
    NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    graphics_ui::core::PointerEvent ev{};
    ev.action = graphics_ui::core::PointerAction::move;
    ev.position = {static_cast<double>(p.x), static_cast<double>(p.y)};
    const auto r = self.bridge->app->dispatchPointer(entry->handle, ev);
    self.bridge->event_queue->push_back({entry->handle, graphics_ui::appkit::EventKind::input, r.has_value()});
}

- (void)scrollWheel:(NSEvent*)event {
    auto* entry = [self findEntry];
    if (!entry) return;
    NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    graphics_ui::core::ScrollEvent ev{};
    ev.position = {static_cast<double>(p.x), static_cast<double>(p.y)};
    ev.delta_x = static_cast<double>(event.scrollingDeltaX);
    ev.delta_y = static_cast<double>(event.scrollingDeltaY);
    const auto r = self.bridge->app->dispatchScroll(entry->handle, ev);
    self.bridge->event_queue->push_back({entry->handle, graphics_ui::appkit::EventKind::input, r.has_value()});
}

- (void)keyDown:(NSEvent*)event {
    // NSTextInputContext로 먼저 전달해 한글/CJK IME 조합을 처리한다.
    if ([[self inputContext] handleEvent:event]) {
        return;
    }
    auto* entry = [self findEntry];
    if (!entry) return;
    graphics_ui::core::KeyEvent ev{};
    ev.action = graphics_ui::core::KeyAction::press;
    ev.chord.key = graphics_ui::appkit::mapMacKeyCode(event.keyCode);
    ev.chord.modifiers = graphics_ui::appkit::mapMacModifiers(event.modifierFlags);
    const auto r = self.bridge->app->dispatchKey(entry->handle, ev);
    self.bridge->event_queue->push_back({entry->handle, graphics_ui::appkit::EventKind::input, r.has_value()});
}

// ---------- NSTextInputClient (macOS 한글/CJK IME 조합, 확정, 취소, 후보창 배치) ----------

- (void)insertText:(id)string replacementRange:(NSRange)replacementRange {
    (void)replacementRange;
    NSString* text = [string isKindOfClass:[NSAttributedString class]]
        ? [(NSAttributedString*)string string]
        : (NSString*)string;
    [self.markedTextBuffer setString:@""];
    self.markedRangeValue = NSMakeRange(NSNotFound, 0);

    auto* entry = [self findEntry];
    if (!entry || !text) return;
    const std::string utf8 = graphics_ui::appkit::fromNSString(text);
    if (entry->active_ime_token) {
        (void)self.bridge->app->commitComposition(entry->handle, *entry->active_ime_token, utf8);
        entry->active_ime_token.reset();
    } else {
        graphics_ui::core::KeyEvent ev{};
        ev.action = graphics_ui::core::KeyAction::press;
        ev.chord.key = graphics_ui::core::KeyCode::character;
        ev.text_utf8 = utf8;
        (void)self.bridge->app->dispatchKey(entry->handle, ev);
    }
    self.bridge->event_queue->push_back({entry->handle, graphics_ui::appkit::EventKind::ime_composition, true});
}

- (void)setMarkedText:(id)string selectedRange:(NSRange)selectedRange replacementRange:(NSRange)replacementRange {
    (void)replacementRange;
    NSString* text = [string isKindOfClass:[NSAttributedString class]]
        ? [(NSAttributedString*)string string]
        : (NSString*)string;
    [self.markedTextBuffer setString:(text ? text : @"")];
    self.markedRangeValue = (self.markedTextBuffer.length > 0)
        ? NSMakeRange(0, self.markedTextBuffer.length)
        : NSMakeRange(NSNotFound, 0);
    self.selectedRangeValue = selectedRange;

    auto* entry = [self findEntry];
    if (!entry) return;
    const std::string utf8 = graphics_ui::appkit::fromNSString(self.markedTextBuffer);
    if (!entry->active_ime_token) {
        auto tok = self.bridge->app->beginComposition(entry->handle);
        if (tok.has_value()) entry->active_ime_token = *tok;
    }
    if (entry->active_ime_token) {
        (void)self.bridge->app->updateComposition(entry->handle, *entry->active_ime_token, utf8, utf8.size());
    }
    self.bridge->event_queue->push_back({entry->handle, graphics_ui::appkit::EventKind::ime_composition, true});
}

- (void)unmarkText {
    [self.markedTextBuffer setString:@""];
    self.markedRangeValue = NSMakeRange(NSNotFound, 0);
    auto* entry = [self findEntry];
    if (entry && entry->active_ime_token) {
        (void)self.bridge->app->cancelComposition(entry->handle, *entry->active_ime_token);
        entry->active_ime_token.reset();
        self.bridge->event_queue->push_back({entry->handle, graphics_ui::appkit::EventKind::ime_composition, true});
    }
}

- (NSRange)selectedRange { return self.selectedRangeValue; }
- (NSRange)markedRange { return self.markedRangeValue; }
- (BOOL)hasMarkedText { return self.markedRangeValue.location != NSNotFound; }
- (NSArray<NSAttributedStringKey>*)validAttributesForMarkedText { return @[]; }

- (NSAttributedString*)attributedSubstringForProposedRange:(NSRange)range actualRange:(NSRangePointer)actualRange {
    (void)range;
    if (actualRange) *actualRange = NSMakeRange(NSNotFound, 0);
    return nil;
}

- (NSUInteger)characterIndexForPoint:(NSPoint)point {
    (void)point;
    return 0;
}

- (NSRect)firstRectForCharacterRange:(NSRange)range actualRange:(NSRangePointer)actualRange {
    (void)range;
    if (actualRange) *actualRange = self.markedRangeValue;
    NSRect win_rect = [self convertRect:self.logicalCaretRect toView:nil];
    return self.window ? [self.window convertRectToScreen:win_rect] : win_rect;
}

- (void)doCommandBySelector:(SEL)selector { (void)selector; }

// ---------- NSDraggingDestination ----------

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender {
    (void)sender;
    return NSDragOperationCopy;
}

- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender {
    (void)sender;
    return YES;
}

// ---------- NSAccessibility <-> core::SemanticTree ----------

- (BOOL)isAccessibilityElement { return YES; }
- (NSAccessibilityRole)accessibilityRole { return NSAccessibilityGroupRole; }
- (NSString*)accessibilityLabel {
    if (self.semanticTree) {
        const auto snap = self.semanticTree->snapshot();
        if (!snap.nodes.empty() && !snap.nodes.front().label.empty()) {
            const auto& lbl = snap.nodes.front().label;
            return [[NSString alloc] initWithBytes:lbl.data() length:lbl.size() encoding:NSUTF8StringEncoding];
        }
    }
    return @"GraphicsUI Root";
}

@end

@implementation GraphicsUIAppKitWindowDelegate

- (graphics_ui::appkit::AppKitWindowEntry*)findEntry {
    if (!self.bridge || !self.bridge->windows) return nullptr;
    auto it = self.bridge->windows->find(self.windowKey);
    return (it == self.bridge->windows->end()) ? nullptr : &it->second;
}

- (void)windowDidResize:(NSNotification*)notification {
    (void)notification;
    auto* entry = [self findEntry];
    if (!entry) return;
    const NSSize sz = entry->window.contentView.bounds.size;
    entry->metal_layer.drawableSize = CGSizeMake(sz.width * entry->dpi_scale, sz.height * entry->dpi_scale);
    (void)self.bridge->app->resizeWindow(entry->handle, {static_cast<double>(sz.width), static_cast<double>(sz.height)});
    self.bridge->event_queue->push_back({entry->handle, graphics_ui::appkit::EventKind::resized, true});
}

- (void)windowDidChangeBackingProperties:(NSNotification*)notification {
    (void)notification;
    auto* entry = [self findEntry];
    if (!entry) return;
    const double scale = static_cast<double>(entry->window.backingScaleFactor);
    entry->dpi_scale = scale;
    entry->metal_layer.contentsScale = static_cast<CGFloat>(scale);
    const NSSize sz = entry->window.contentView.bounds.size;
    entry->metal_layer.drawableSize = CGSizeMake(sz.width * scale, sz.height * scale);
    (void)self.bridge->app->setDpiScale(entry->handle, scale);
    self.bridge->event_queue->push_back({entry->handle, graphics_ui::appkit::EventKind::dpi_changed, true});
}

- (void)windowDidBecomeKey:(NSNotification*)notification {
    (void)notification;
    auto* entry = [self findEntry];
    if (!entry) return;
    (void)self.bridge->app->setWindowFocus(entry->handle, true);
    self.bridge->event_queue->push_back({entry->handle, graphics_ui::appkit::EventKind::focus, true});
}

- (void)windowDidResignKey:(NSNotification*)notification {
    (void)notification;
    auto* entry = [self findEntry];
    if (!entry) return;
    if (entry->active_ime_token) {
        (void)self.bridge->app->cancelComposition(entry->handle, *entry->active_ime_token);
        entry->active_ime_token.reset();
    }
    (void)self.bridge->app->setWindowFocus(entry->handle, false);
    self.bridge->event_queue->push_back({entry->handle, graphics_ui::appkit::EventKind::focus, true});
}

- (BOOL)windowShouldClose:(NSWindow*)sender {
    (void)sender;
    auto* entry = [self findEntry];
    if (entry) {
        self.bridge->event_queue->push_back({entry->handle, graphics_ui::appkit::EventKind::close_requested, true});
    }
    return NO;
}

@end

namespace graphics_ui::appkit {

struct Host::Impl {
    std::unique_ptr<core::ApplicationHost> app;
    std::unordered_map<std::uint64_t, AppKitWindowEntry> windows;
    std::deque<WindowEvent> event_queue;
    HostBridge bridge{};
    bool closed{false};

    [[nodiscard]] core::Result<void> checkMainThread() const noexcept {
        if (![NSThread isMainThread]) return std::unexpected(core::ErrorCode::wrong_thread);
        if (closed) return std::unexpected(core::ErrorCode::closed);
        return {};
    }

    static std::uint64_t handleKey(core::HostWindowHandle h) noexcept {
        return (h.id << 16) ^ h.generation;
    }

    void closeAll() noexcept {
        @autoreleasepool {
            for (auto& [_, e] : windows) {
                if (e.window) {
                    e.window.delegate = nil;
                    [e.window close];
                }
            }
            windows.clear();
            closed = true;
        }
    }

    ~Impl() noexcept { closeAll(); }
};

Host::Host(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}
Host::~Host() noexcept = default;

core::Result<std::unique_ptr<Host>> Host::create(Options options) {
    @autoreleasepool {
        if (![NSThread isMainThread]) {
            return std::unexpected(core::ErrorCode::wrong_thread);
        }
        auto app_res = core::ApplicationHost::create();
        if (!app_res.has_value()) return std::unexpected(app_res.error());

        NSApplication* ns_app = [NSApplication sharedApplication];
        if (options.activate_application) {
            [ns_app setActivationPolicy:NSApplicationActivationPolicyRegular];
            [ns_app activateIgnoringOtherApps:YES];
        }

        auto impl = std::make_unique<Impl>();
        impl->app = std::move(*app_res);
        impl->bridge.app = impl->app.get();
        impl->bridge.windows = &impl->windows;
        impl->bridge.event_queue = &impl->event_queue;
        return std::unique_ptr<Host>(new Host(std::move(impl)));
    }
}

core::ApplicationHost& Host::application() noexcept { return *impl_->app; }

core::Result<core::HostWindowHandle> Host::openWindow(WindowDesc desc, core::HostWindowCallbacks callbacks) {
    if (auto ok = impl_->checkMainThread(); !ok.has_value()) return std::unexpected(ok.error());
    if (desc.width == 0 || desc.height == 0) return std::unexpected(core::ErrorCode::invalid_argument);

    @autoreleasepool {
        NSWindowStyleMask style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable;
        if (desc.resizable) style |= NSWindowStyleMaskResizable;
        NSRect rect = NSMakeRect(desc.x, desc.y, desc.width, desc.height);
        NSWindow* win = [[NSWindow alloc] initWithContentRect:rect
                                                    styleMask:style
                                                      backing:NSBackingStoreBuffered
                                                        defer:YES];
        if (!win) return std::unexpected(core::ErrorCode::evaluation_failed);
        if (!desc.title.empty()) {
            win.title = [[NSString alloc] initWithBytes:desc.title.data()
                                                 length:desc.title.size()
                                               encoding:NSUTF8StringEncoding];
        }

        const double dpi = static_cast<double>(win.backingScaleFactor);
        core::HostWindowSpec spec{};
        spec.viewport = {static_cast<double>(desc.width), static_cast<double>(desc.height)};
        spec.dpi_scale = dpi;
        auto h_res = impl_->app->createWindow(spec, std::move(callbacks));
        if (!h_res.has_value()) {
            [win close];
            return std::unexpected(h_res.error());
        }

        const auto h = *h_res;
        const std::uint64_t key = Impl::handleKey(h);

        GraphicsUIAppKitView* view = [[GraphicsUIAppKitView alloc] initWithFrame:NSMakeRect(0, 0, desc.width, desc.height)];
        view.bridge = &impl_->bridge;
        view.windowKey = key;
        win.contentView = view;
        CAMetalLayer* layer = (CAMetalLayer*)view.layer;
        layer.contentsScale = static_cast<CGFloat>(dpi);
        layer.drawableSize = CGSizeMake(desc.width * dpi, desc.height * dpi);

        GraphicsUIAppKitWindowDelegate* del = [[GraphicsUIAppKitWindowDelegate alloc] init];
        del.bridge = &impl_->bridge;
        del.windowKey = key;
        win.delegate = del;

        if (desc.initially_visible) {
            [win makeKeyAndOrderFront:nil];
        }

        impl_->windows.emplace(key, AppKitWindowEntry{h, win, view, del, layer, dpi, std::nullopt});
        return h;
    }
}

core::Result<void> Host::resizeWindow(core::HostWindowHandle window, std::uint16_t width, std::uint16_t height) {
    if (auto ok = impl_->checkMainThread(); !ok.has_value()) return std::unexpected(ok.error());
    auto it = impl_->windows.find(Impl::handleKey(window));
    if (it == impl_->windows.end()) return std::unexpected(core::ErrorCode::stale_handle);
    if (width == 0 || height == 0) return std::unexpected(core::ErrorCode::invalid_argument);
    @autoreleasepool {
        [it->second.window setContentSize:NSMakeSize(width, height)];
        it->second.metal_layer.drawableSize = CGSizeMake(width * it->second.dpi_scale, height * it->second.dpi_scale);
    }
    return impl_->app->resizeWindow(window, {static_cast<double>(width), static_cast<double>(height)});
}

core::Result<void> Host::setImeCaretRect(core::HostWindowHandle window, core::LayoutRect logical_caret_rect) {
    if (auto ok = impl_->checkMainThread(); !ok.has_value()) return std::unexpected(ok.error());
    auto it = impl_->windows.find(Impl::handleKey(window));
    if (it == impl_->windows.end()) return std::unexpected(core::ErrorCode::stale_handle);
    it->second.view.logicalCaretRect = NSMakeRect(
        logical_caret_rect.x, logical_caret_rect.y,
        logical_caret_rect.width, logical_caret_rect.height);
    return {};
}

core::Result<void> Host::attachSemanticTree(core::HostWindowHandle window, const core::SemanticTree* semantic_tree) {
    if (auto ok = impl_->checkMainThread(); !ok.has_value()) return std::unexpected(ok.error());
    auto it = impl_->windows.find(Impl::handleKey(window));
    if (it == impl_->windows.end()) return std::unexpected(core::ErrorCode::stale_handle);
    it->second.view.semanticTree = semantic_tree;
    return {};
}

core::Result<NativeSurface> Host::nativeSurface(core::HostWindowHandle window) const noexcept {
    if (auto ok = impl_->checkMainThread(); !ok.has_value()) return std::unexpected(ok.error());
    auto it = impl_->windows.find(Impl::handleKey(window));
    if (it == impl_->windows.end()) return std::unexpected(core::ErrorCode::stale_handle);
    return NativeSurface{(__bridge void*)it->second.metal_layer, (__bridge void*)it->second.window};
}

core::Result<WindowCapabilities> Host::capabilities(core::HostWindowHandle window) const noexcept {
    if (auto ok = impl_->checkMainThread(); !ok.has_value()) return std::unexpected(ok.error());
    auto it = impl_->windows.find(Impl::handleKey(window));
    if (it == impl_->windows.end()) return std::unexpected(core::ErrorCode::stale_handle);
    return WindowCapabilities{
        it->second.metal_layer != nil,
        true,
        true,
        it->second.view.semanticTree != nullptr,
        true
    };
}

core::Result<std::optional<WindowEvent>> Host::dispatchNext(std::chrono::milliseconds timeout) {
    if (auto ok = impl_->checkMainThread(); !ok.has_value()) return std::unexpected(ok.error());
    @autoreleasepool {
        NSDate* until = (timeout.count() > 0)
            ? [NSDate dateWithTimeIntervalSinceNow:(static_cast<double>(timeout.count()) / 1000.0)]
            : [NSDate distantPast];
        NSEvent* ev = [NSApp nextEventMatchingMask:NSEventMaskAny
                                         untilDate:until
                                            inMode:NSDefaultRunLoopMode
                                           dequeue:YES];
        if (ev) [NSApp sendEvent:ev];
    }
    if (!impl_->event_queue.empty()) {
        auto out = impl_->event_queue.front();
        impl_->event_queue.pop_front();
        return out;
    }
    return std::optional<WindowEvent>{};
}

core::Result<void> Host::closeWindow(core::HostWindowHandle window) {
    if (auto ok = impl_->checkMainThread(); !ok.has_value()) return std::unexpected(ok.error());
    auto it = impl_->windows.find(Impl::handleKey(window));
    if (it == impl_->windows.end()) return std::unexpected(core::ErrorCode::stale_handle);
    @autoreleasepool {
        it->second.window.delegate = nil;
        [it->second.window close];
    }
    impl_->windows.erase(it);
    return impl_->app->closeWindow(window);
}

core::Result<void> Host::close() {
    if (![NSThread isMainThread]) return std::unexpected(core::ErrorCode::wrong_thread);
    impl_->closeAll();
    return {};
}

} // namespace graphics_ui::appkit

#endif // defined(__APPLE__)
