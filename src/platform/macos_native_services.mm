// P33-03: macOS Native 플랫폼 통합 구현체 (AppKit / CoreText / NSAccessibility / NSOpenPanel / NSPasteboard / UserNotifications).
// 모든 AppKit/Foundation 호출은 @autoreleasepool로 감싸 메모리 수명을 안전하게 관리하며,
// Core ErrorCode 계약(evaluation_failed / invalid_argument)을 준수한다.

#include <graphics-ui/platform/macos_native_services.hpp>

#if defined(__APPLE__)

#import <AppKit/AppKit.h>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <UserNotifications/UserNotifications.h>

#include <algorithm>
#include <dispatch/dispatch.h>
#include <filesystem>

namespace graphics_ui::platform {
namespace {

NSString* toNSString(std::string_view sv) {
    if (sv.empty()) return @"";
    return [[NSString alloc] initWithBytes:sv.data()
                                    length:sv.size()
                                  encoding:NSUTF8StringEncoding];
}

std::string fromNSString(NSString* str) {
    if (!str) return {};
    const char* utf8 = [str UTF8String];
    return utf8 ? std::string(utf8) : std::string{};
}

// "*.gxml" 같은 패턴에서 확장자 "gxml" 추출.
NSArray<UTType*>* buildAllowedContentTypes(const std::vector<core::FileDialogFilter>& filters) {
    NSMutableArray<UTType*>* types = [NSMutableArray array];
    for (const auto& f : filters) {
        for (const auto& pat : f.patterns) {
            std::string_view ext = pat;
            if (ext.starts_with("*.")) ext.remove_prefix(2);
            else if (ext.starts_with(".")) ext.remove_prefix(1);
            if (ext.empty() || ext == "*") continue;
            UTType* ut = [UTType typeWithFilenameExtension:toNSString(ext)];
            if (ut) [types addObject:ut];
        }
    }
    return types;
}

bool detectMacOsDarkMode() {
    @autoreleasepool {
        NSString* style = [[NSUserDefaults standardUserDefaults] stringForKey:@"AppleInterfaceStyle"];
        return style != nil && [style caseInsensitiveCompare:@"Dark"] == NSOrderedSame;
    }
}

bool detectMacOsHighContrast() {
    @autoreleasepool {
        return [[NSWorkspace sharedWorkspace] accessibilityDisplayShouldIncreaseContrast];
    }
}

bool detectMacOsReducedMotion() {
    @autoreleasepool {
        return [[NSWorkspace sharedWorkspace] accessibilityDisplayShouldReduceMotion];
    }
}

bool hasAppBundleIdentifier() {
    @autoreleasepool {
        return [[NSBundle mainBundle] bundleIdentifier] != nil;
    }
}

class MacOsPlatformIntegrationBackendImpl final : public core::PlatformIntegrationBackend {
public:
    core::PlatformCapabilities capabilities() const noexcept override {
        core::PlatformCapabilities caps{};
        caps.clipboard = true;
        caps.os_file_drag_drop = true;
        caps.system_tray = true; // NSStatusBar
        caps.system_notification = hasAppBundleIdentifier(); // 번들 앱(.app) 환경에서만 UserNotifications 허용
        caps.native_menu = true;
        caps.global_hotkey = false; // macOS 전역 핫키는 Accessibility 권한 명시 동의 필요
        caps.file_association = true;
        caps.uri_scheme = true;
        caps.open_url = true;
        caps.open_file = true;
        caps.reveal_in_file_manager = true;
        caps.standard_paths = true;
        caps.system_theme_detection = true;
        caps.system_locale_detection = true;
        caps.system_font_detection = true;
        return caps;
    }

    core::Result<std::string> standardPath(core::StandardPathKind kind) const override {
        @autoreleasepool {
            switch (kind) {
            case core::StandardPathKind::home:
                return fromNSString(NSHomeDirectory());
            case core::StandardPathKind::config: {
                NSArray<NSString*>* dirs = NSSearchPathForDirectoriesInDomains(
                    NSApplicationSupportDirectory, NSUserDomainMask, YES);
                if (dirs.count > 0) return fromNSString(dirs.firstObject);
                return std::unexpected(core::ErrorCode::evaluation_failed);
            }
            case core::StandardPathKind::cache: {
                NSArray<NSString*>* dirs = NSSearchPathForDirectoriesInDomains(
                    NSCachesDirectory, NSUserDomainMask, YES);
                if (dirs.count > 0) return fromNSString(dirs.firstObject);
                return std::unexpected(core::ErrorCode::evaluation_failed);
            }
            case core::StandardPathKind::documents: {
                NSArray<NSString*>* dirs = NSSearchPathForDirectoriesInDomains(
                    NSDocumentDirectory, NSUserDomainMask, YES);
                if (dirs.count > 0) return fromNSString(dirs.firstObject);
                return std::unexpected(core::ErrorCode::evaluation_failed);
            }
            case core::StandardPathKind::downloads: {
                NSArray<NSString*>* dirs = NSSearchPathForDirectoriesInDomains(
                    NSDownloadsDirectory, NSUserDomainMask, YES);
                if (dirs.count > 0) return fromNSString(dirs.firstObject);
                return std::unexpected(core::ErrorCode::evaluation_failed);
            }
            case core::StandardPathKind::temp:
                return fromNSString(NSTemporaryDirectory());
            }
            return std::unexpected(core::ErrorCode::invalid_argument);
        }
    }

    core::Result<core::SystemThemeSnapshot> detectSystemTheme() const override {
        @autoreleasepool {
            core::SystemThemeSnapshot snap{};
            snap.host_os = core::HostOsKind::macos;
            snap.dark_mode = detectMacOsDarkMode();
            snap.high_contrast = detectMacOsHighContrast();
            snap.reduced_motion = detectMacOsReducedMotion();
            NSScreen* main_screen = [NSScreen mainScreen];
            snap.dpi_scale = main_screen ? static_cast<double>(main_screen.backingScaleFactor) : 1.0;

            NSColor* accent = [[NSColor controlAccentColor] colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
            if (accent) {
                core::RenderColor rc{};
                rc.red = static_cast<std::uint8_t>(std::clamp(accent.redComponent * 255.0, 0.0, 255.0));
                rc.green = static_cast<std::uint8_t>(std::clamp(accent.greenComponent * 255.0, 0.0, 255.0));
                rc.blue = static_cast<std::uint8_t>(std::clamp(accent.blueComponent * 255.0, 0.0, 255.0));
                rc.alpha = 255;
                snap.accent_color = rc;
            }
            return snap;
        }
    }

    core::Result<std::string> detectSystemLocale() const override {
        @autoreleasepool {
            std::string loc = fromNSString([[NSLocale currentLocale] localeIdentifier]);
            if (loc.empty()) return std::string("en-US");
            std::replace(loc.begin(), loc.end(), '_', '-');
            return loc;
        }
    }

    core::Result<std::vector<std::string>> enumerateSystemFonts() const override {
        @autoreleasepool {
            CFArrayRef cf_families = CTFontManagerCopyAvailableFontFamilyNames();
            if (!cf_families) return std::unexpected(core::ErrorCode::evaluation_failed);
            NSArray<NSString*>* families = CFBridgingRelease(cf_families);
            std::vector<std::string> out;
            out.reserve(families.count);
            for (NSString* name in families) {
                std::string s = fromNSString(name);
                if (!s.empty()) out.push_back(std::move(s));
            }
            std::sort(out.begin(), out.end());
            out.erase(std::unique(out.begin(), out.end()), out.end());
            return out;
        }
    }

    core::Result<void> openUrl(std::string_view url) override {
        @autoreleasepool {
            NSURL* ns_url = [NSURL URLWithString:toNSString(url)];
            if (!ns_url) return std::unexpected(core::ErrorCode::invalid_argument);
            const BOOL ok = [[NSWorkspace sharedWorkspace] openURL:ns_url];
            return ok ? core::Result<void>{} : std::unexpected(core::ErrorCode::evaluation_failed);
        }
    }

    core::Result<void> openFile(std::string_view path) override {
        @autoreleasepool {
            NSURL* file_url = [NSURL fileURLWithPath:toNSString(path)];
            if (!file_url) return std::unexpected(core::ErrorCode::invalid_argument);
            const BOOL ok = [[NSWorkspace sharedWorkspace] openURL:file_url];
            return ok ? core::Result<void>{} : std::unexpected(core::ErrorCode::evaluation_failed);
        }
    }

    core::Result<void> revealInFileManager(std::string_view path) override {
        @autoreleasepool {
            NSURL* file_url = [NSURL fileURLWithPath:toNSString(path)];
            if (!file_url) return std::unexpected(core::ErrorCode::invalid_argument);
            [[NSWorkspace sharedWorkspace] activateFileViewerSelectingURLs:@[file_url]];
            return {};
        }
    }

    core::Result<void> showNotification(const core::SystemNotificationSpec& spec) override {
        @autoreleasepool {
            if (!hasAppBundleIdentifier()) {
                return std::unexpected(core::ErrorCode::evaluation_failed);
            }
            // 실제 UNUserNotificationCenter로 알림 요청을 전송하고 완료 콜백 결과를 반환한다.
            UNUserNotificationCenter* center = [UNUserNotificationCenter currentNotificationCenter];
            UNMutableNotificationContent* content = [[UNMutableNotificationContent alloc] init];
            content.title = toNSString(spec.title);
            content.body = toNSString(spec.body);
            if (!spec.silent) {
                content.sound = [UNNotificationSound defaultSound];
            }
            NSString* req_id = [[NSUUID UUID] UUIDString];
            UNNotificationRequest* req = [UNNotificationRequest requestWithIdentifier:req_id
                                                                              content:content
                                                                              trigger:nil];
            dispatch_semaphore_t sem = dispatch_semaphore_create(0);
            __block BOOL delivered = NO;
            [center addNotificationRequest:req withCompletionHandler:^(NSError* _Nullable error) {
                delivered = (error == nil);
                dispatch_semaphore_signal(sem);
            }];
            const dispatch_time_t timeout = dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(3 * NSEC_PER_SEC));
            if (dispatch_semaphore_wait(sem, timeout) != 0 || !delivered) {
                return std::unexpected(core::ErrorCode::evaluation_failed);
            }
            return {};
        }
    }

    core::Result<void> registerGlobalHotkey(std::uint32_t, core::KeyChord) override {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }

    core::Result<void> unregisterGlobalHotkey(std::uint32_t) override {
        return std::unexpected(core::ErrorCode::evaluation_failed);
    }
};

class MacOsFileDialogHostImpl final : public core::NativeFileDialogHost {
public:
    core::Result<core::NativeFileDialogResult> showDialog(const core::NativeFileDialogSpec& spec) override {
        const auto valid = core::validateFileDialogSpec(spec);
        if (!valid.has_value()) return std::unexpected(valid.error());

        @autoreleasepool {
            if (![NSThread isMainThread]) {
                return std::unexpected(core::ErrorCode::wrong_thread);
            }
            core::NativeFileDialogResult out{};
            if (spec.kind == core::FileDialogKind::save_file) {
                NSSavePanel* panel = [NSSavePanel savePanel];
                if (!spec.title.empty()) panel.title = toNSString(spec.title);
                if (!spec.default_file_name.empty()) panel.nameFieldStringValue = toNSString(spec.default_file_name);
                if (!spec.initial_directory.empty()) {
                    panel.directoryURL = [NSURL fileURLWithPath:toNSString(spec.initial_directory)];
                }
                NSArray<UTType*>* types = buildAllowedContentTypes(spec.filters);
                if (types.count > 0) panel.allowedContentTypes = types;
                const NSModalResponse resp = [panel runModal];
                if (resp == NSModalResponseOK && panel.URL) {
                    out.status = core::NativeFileDialogStatus::selected;
                    out.paths.push_back(fromNSString(panel.URL.path));
                } else {
                    out.status = core::NativeFileDialogStatus::cancelled;
                }
                return out;
            }

            NSOpenPanel* panel = [NSOpenPanel openPanel];
            if (!spec.title.empty()) panel.title = toNSString(spec.title);
            if (!spec.initial_directory.empty()) {
                panel.directoryURL = [NSURL fileURLWithPath:toNSString(spec.initial_directory)];
            }
            panel.canChooseFiles = (spec.kind != core::FileDialogKind::select_folder);
            panel.canChooseDirectories = (spec.kind == core::FileDialogKind::select_folder);
            panel.allowsMultipleSelection = (spec.kind == core::FileDialogKind::open_multiple_files);
            NSArray<UTType*>* types = buildAllowedContentTypes(spec.filters);
            if (types.count > 0 && panel.canChooseFiles) panel.allowedContentTypes = types;

            const NSModalResponse resp = [panel runModal];
            if (resp == NSModalResponseOK) {
                for (NSURL* u in panel.URLs) {
                    if (u.path) out.paths.push_back(fromNSString(u.path));
                }
                out.status = out.paths.empty()
                    ? core::NativeFileDialogStatus::cancelled
                    : core::NativeFileDialogStatus::selected;
            } else {
                out.status = core::NativeFileDialogStatus::cancelled;
            }
            return out;
        }
    }
};

} // namespace

std::shared_ptr<core::NativeFileDialogHost> createMacOsFileDialogHost() {
    return std::make_shared<MacOsFileDialogHostImpl>();
}

core::Result<MacOsFileDialogProbeReport> probeMacOsFileDialogConfiguration(
    const core::NativeFileDialogSpec& spec) {
    const auto valid = core::validateFileDialogSpec(spec);
    if (!valid.has_value()) return std::unexpected(valid.error());

    @autoreleasepool {
        if (![NSThread isMainThread]) {
            return std::unexpected(core::ErrorCode::wrong_thread);
        }
        MacOsFileDialogProbeReport rep{};
        rep.spec_valid = true;
        NSSavePanel* panel = (spec.kind == core::FileDialogKind::save_file)
            ? [NSSavePanel savePanel]
            : [NSOpenPanel openPanel];
        rep.panel_created = (panel != nil);
        if (panel) {
            NSString* t = toNSString(spec.title);
            panel.title = t;
            rep.title_applied = ([panel.title isEqualToString:t] == YES);
            NSArray<UTType*>* types = buildAllowedContentTypes(spec.filters);
            if (types.count > 0) {
                panel.allowedContentTypes = types;
                rep.filters_applied = (panel.allowedContentTypes.count > 0);
                rep.applied_filter_count = static_cast<std::uint32_t>(panel.allowedContentTypes.count);
            } else {
                rep.filters_applied = spec.filters.empty();
            }
        }
        return rep;
    }
}

std::shared_ptr<core::PlatformIntegrationBackend> createMacOsPlatformIntegrationBackend() {
    return std::make_shared<MacOsPlatformIntegrationBackendImpl>();
}

core::Result<MacOsCoreTextEmojiAnalysis> analyzeMacOsCoreTextEmojiRun(
    std::string_view emoji_utf8,
    double point_size,
    std::string_view font_family) {
    if (emoji_utf8.empty() || point_size <= 0.0) {
        return std::unexpected(core::ErrorCode::invalid_argument);
    }

    @autoreleasepool {
        CFStringRef cf_font_name = CFStringCreateWithBytes(
            kCFAllocatorDefault,
            reinterpret_cast<const UInt8*>(font_family.data()),
            static_cast<CFIndex>(font_family.size()),
            kCFStringEncodingUTF8,
            false);
        CTFontRef font = CTFontCreateWithName(cf_font_name, static_cast<CGFloat>(point_size), nullptr);
        CFRelease(cf_font_name);
        if (!font) return std::unexpected(core::ErrorCode::evaluation_failed);

        NSDictionary* attrs = @{
            (NSString*)kCTFontAttributeName: (__bridge id)font
        };
        NSAttributedString* attr_str = [[NSAttributedString alloc] initWithString:toNSString(emoji_utf8)
                                                                       attributes:attrs];
        CTLineRef line = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)attr_str);

        MacOsCoreTextEmojiAnalysis out{};
        out.font_family = std::string(font_family);
        const CTFontSymbolicTraits traits = CTFontGetSymbolicTraits(font);
        out.color_bitmap_supported = (traits & kCTFontTraitColorGlyphs) != 0;
        out.glyph_count = static_cast<std::uint32_t>(CTLineGetGlyphCount(line));
        out.typographic_width = static_cast<double>(CTLineGetTypographicBounds(line, nullptr, nullptr, nullptr));

        CFRelease(line);
        CFRelease(font);
        return out;
    }
}

core::Result<MacOsNativeUiServicesProbeReport> probeMacOsNativeUiServices() {
    @autoreleasepool {
        if (![NSThread isMainThread]) {
            return std::unexpected(core::ErrorCode::wrong_thread);
        }
        MacOsNativeUiServicesProbeReport rep{};
        [NSApplication sharedApplication];

        NSRect frame = NSMakeRect(0, 0, 320, 200);
        NSWindow* win = [[NSWindow alloc] initWithContentRect:frame
                                                    styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                                                      backing:NSBackingStoreBuffered
                                                        defer:YES];
        rep.hidden_window_created = (win != nil && !win.visible);
        rep.backing_scale_factor = win ? static_cast<double>(win.backingScaleFactor) : 1.0;

        NSMenu* menu = [[NSMenu alloc] initWithTitle:@"GraphicsUI"];
        [menu addItemWithTitle:@"File" action:nil keyEquivalent:@""];
        [menu addItemWithTitle:@"Edit" action:nil keyEquivalent:@""];
        [menu addItemWithTitle:@"View" action:nil keyEquivalent:@""];
        rep.native_menu_created = (menu != nil);
        rep.native_menu_item_count = static_cast<std::uint32_t>(menu.numberOfItems);

        NSTextView* tv = [[NSTextView alloc] initWithFrame:frame];
        rep.text_input_context_supported = ([tv inputContext] != nil);
        rep.accessibility_role_mapped = ([tv.accessibilityRole isEqualToString:NSAccessibilityTextAreaRole] == YES);
        rep.dark_appearance_detected = detectMacOsDarkMode();

        [win close];
        return rep;
    }
}

core::Result<std::string> readMacOsClipboardUtf8() {
    @autoreleasepool {
        NSPasteboard* pb = [NSPasteboard generalPasteboard];
        NSString* str = [pb stringForType:NSPasteboardTypeString];
        if (!str) return std::string{};
        return fromNSString(str);
    }
}

core::Result<void> writeMacOsClipboardUtf8(std::string_view utf8_text) {
    @autoreleasepool {
        NSPasteboard* pb = [NSPasteboard generalPasteboard];
        [pb clearContents];
        const BOOL ok = [pb setString:toNSString(utf8_text) forType:NSPasteboardTypeString];
        return ok ? core::Result<void>{} : std::unexpected(core::ErrorCode::evaluation_failed);
    }
}

} // namespace graphics_ui::platform

#endif // defined(__APPLE__)
