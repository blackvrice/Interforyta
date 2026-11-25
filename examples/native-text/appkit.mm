#include "name_field.hpp"

#import <AppKit/AppKit.h>
#import <CoreText/CoreText.h>

#include <cmath>

using namespace graphics_ui::example;

namespace {
constexpr CGFloat inset = 10;
constexpr NSRange missingRange{NSNotFound, 0};

NSString* nativeString(std::string_view utf8) {
    return [[NSString alloc] initWithBytes:utf8.data() length:utf8.size() encoding:NSUTF8StringEncoding];
}

NSString* plainString(id value) {
    if ([value isKindOfClass:[NSAttributedString class]]) return [value string];
    return [value isKindOfClass:[NSString class]] ? value : nil;
}

std::optional<std::string> utf8String(NSString* value) {
    NSData* data = [value dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:NO];
    if (!data) return {};
    if (data.length == 0) return std::string{};
    return std::string(static_cast<const char*>(data.bytes), data.length);
}

std::optional<TextSelection> byteRange(std::string_view value, NSRange range) {
    if (range.location == NSNotFound || range.length > NSUIntegerMax - range.location) return {};
    const auto boundaries = checked(textBoundaries(value), "read AppKit UTF-16 boundaries");
    const auto first = utf16ToByte(boundaries, range.location);
    const auto past = utf16ToByte(boundaries, NSMaxRange(range));
    if (!first || !past) return {};
    return TextSelection{*first, *past};
}

NSRange nativeRange(std::string_view value, TextSelection range) {
    const auto boundaries = checked(textBoundaries(value), "read AppKit UTF-8 boundaries");
    const auto first = byteToUtf16(boundaries, std::min(range.anchor, range.caret));
    const auto past = byteToUtf16(boundaries, std::max(range.anchor, range.caret));
    return first && past ? NSMakeRange(*first, *past - *first) : missingRange;
}
} // namespace

@interface SettingsNameView : NSView <NSTextInputClient> {
    NameField field_;
    BOOL discarding_;
}
- (NameField&)field;
- (void)cancelComposition;
@end

@implementation SettingsNameView
- (NameField&)field { return field_; }
- (BOOL)acceptsFirstResponder { return YES; }

- (BOOL)becomeFirstResponder {
    field_.focus(true);
    [self setNeedsDisplay:YES];
    return YES;
}

- (BOOL)resignFirstResponder {
    field_.focus(false);
    [self cancelComposition];
    return YES;
}

- (void)viewWillMoveToWindow:(NSWindow*)newWindow {
    auto* center = [NSNotificationCenter defaultCenter];
    [center removeObserver:self name:NSWindowDidResignKeyNotification object:self.window];
    [center removeObserver:self name:NSWindowDidBecomeKeyNotification object:self.window];
    if (newWindow) {
        [center addObserver:self selector:@selector(windowResignedKey:) name:NSWindowDidResignKeyNotification object:newWindow];
        [center addObserver:self selector:@selector(windowBecameKey:) name:NSWindowDidBecomeKeyNotification object:newWindow];
    }
    [super viewWillMoveToWindow:newWindow];
}

- (void)windowResignedKey:(NSNotification*)notification {
    if ([notification.object firstResponder] == self) {
        field_.focus(false);
        [self cancelComposition];
    }
}

- (void)windowBecameKey:(NSNotification*)notification {
    if ([notification.object firstResponder] == self && !field_.focused()) [self becomeFirstResponder];
}

- (void)refreshInputGeometry {
    [self setNeedsDisplay:YES];
    [self.inputContext invalidateCharacterCoordinates];
}

- (void)cancelComposition {
    field_.composition.end();
    discarding_ = YES;
    [self.inputContext discardMarkedText];
    discarding_ = NO;
    [self refreshInputGeometry];
}

- (void)keyDown:(NSEvent*)event {
    [self interpretKeyEvents:@[event]];
}

- (BOOL)performKeyEquivalent:(NSEvent*)event {
    if (field_.focused() && (event.modifierFlags & NSEventModifierFlagCommand)) {
        NSString* key = event.charactersIgnoringModifiers.lowercaseString;
        if ([key isEqualToString:@"z"]) {
            [self cancelComposition];
            return field_.edit({(event.modifierFlags & NSEventModifierFlagShift) ? TextEditAction::redo : TextEditAction::undo});
        }
        if ([key isEqualToString:@"a"]) {
            [self cancelComposition];
            return field_.edit({TextEditAction::select_all});
        }
    }
    return [super performKeyEquivalent:event];
}

- (void)mouseDown:(NSEvent*)event {
    [self.window makeFirstResponder:self];
    [self cancelComposition];
    const auto screen = [self.window convertPointToScreen:event.locationInWindow];
    const auto index = [self characterIndexForPoint:screen];
    const auto model = field_.settings.name();
    const auto boundaries = checked(textBoundaries(model), "read AppKit hit-test boundaries");
    if (const auto byte = utf16ToByte(boundaries, index)) {
        const auto grapheme = *std::prev(std::ranges::upper_bound(boundaries.graphemes, *byte));
        const auto session = checked(field_.settings.beginNameInput(), "read AppKit mouse focus");
        if (session) checked(field_.settings.selectName(*session, {grapheme, grapheme}), "place AppKit cursor");
        [self refreshInputGeometry];
    }
}

- (BOOL)hasMarkedText { return field_.composition.markedBytes().has_value(); }

- (NSRange)markedRange {
    const auto mark = field_.composition.markedBytes();
    return mark ? nativeRange(field_.displayText(), *mark) : missingRange;
}

- (NSRange)selectedRange {
    if (!field_.focused()) return missingRange;
    return nativeRange(field_.displayText(), field_.composition.selectedBytes().value_or(field_.settings.nameSelection()));
}

- (NSArray<NSAttributedStringKey>*)validAttributesForMarkedText { return @[]; }

- (void)setMarkedText:(id)value selectedRange:(NSRange)selection replacementRange:(NSRange)replacement {
    if (discarding_ || !field_.focused()) return;
    auto text = utf8String(plainString(value));
    if (!text) return;
    auto cursor = byteRange(*text, selection);
    if (!cursor) return;
    std::optional<TextSelection> base;
    if (replacement.location != NSNotFound) {
        if (const auto mark = field_.composition.markedBytes()) {
            auto existing = field_.displayText().substr(mark->anchor, mark->caret - mark->anchor);
            const auto range = byteRange(existing, replacement);
            if (!range) return;
            existing.replace(range->anchor, range->caret - range->anchor, *text);
            cursor = TextSelection{range->anchor + cursor->anchor, range->anchor + cursor->caret};
            text = std::move(existing);
        } else {
            base = byteRange(field_.settings.name(), replacement);
            if (!base) return;
        }
    }
    if (!field_.composition.active()) field_.composition.start(field_.settings);
    if (field_.composition.update(field_.settings, *text, *cursor, base)) [self refreshInputGeometry];
}

- (void)unmarkText {
    if (discarding_ || !field_.focused()) return;
    if (const auto mark = field_.composition.markedBytes()) {
        const auto value = field_.displayText().substr(mark->anchor, mark->caret - mark->anchor);
        field_.insert(value);
        [self refreshInputGeometry];
    }
}

- (void)insertText:(id)value replacementRange:(NSRange)replacement {
    if (discarding_ || !field_.focused()) return;
    auto text = utf8String(plainString(value));
    if (!text) return;
    std::optional<TextSelection> base;
    if (replacement.location != NSNotFound) {
        const auto display = field_.displayText();
        const auto range = byteRange(display, replacement);
        if (!range) return;
        if (const auto mark = field_.composition.markedBytes()) {
            const auto replaced = field_.composition.replacedBytes().value();
            const auto first = std::min(range->anchor, mark->anchor);
            const auto past = std::max(range->caret, mark->caret);
            auto committed = display.substr(first, past - first);
            committed.replace(range->anchor - first, range->caret - range->anchor, *text);
            text = std::move(committed);
            // The untouched suffix starts at the end of the original selection in the committed model.
            base = TextSelection{first, std::max(replaced.anchor, replaced.caret) + (past - mark->caret)};
        } else base = range;
    }
    field_.insert(*text, base);
    [self refreshInputGeometry];
}

- (void)doCommandBySelector:(SEL)selector {
    if (!field_.focused()) return;
    using Action = TextEditAction;
    TextEdit edit{};
    if (selector == @selector(cancelOperation:)) { [self cancelComposition]; return; }
    if (selector == @selector(moveLeft:) || selector == @selector(moveBackward:)) edit.action = Action::previous;
    else if (selector == @selector(moveRight:) || selector == @selector(moveForward:)) edit.action = Action::next;
    else if (selector == @selector(moveLeftAndModifySelection:)) edit = {Action::previous, {}, true};
    else if (selector == @selector(moveRightAndModifySelection:)) edit = {Action::next, {}, true};
    else if (selector == @selector(moveToBeginningOfLine:)) edit.action = Action::start;
    else if (selector == @selector(moveToEndOfLine:)) edit.action = Action::end;
    else if (selector == @selector(deleteBackward:)) edit.action = Action::erase_previous;
    else if (selector == @selector(deleteForward:)) edit.action = Action::erase_next;
    else if (selector == @selector(selectAll:)) edit.action = Action::select_all;
    else return;
    [self cancelComposition];
    field_.edit(edit);
    [self refreshInputGeometry];
}

- (NSMutableAttributedString*)displayLine {
    const auto text = field_.displayText();
    auto* line = [[NSMutableAttributedString alloc] initWithString:nativeString(text) attributes:@{
        NSFontAttributeName: [NSFont systemFontOfSize:15], NSForegroundColorAttributeName: [NSColor textColor]
    }];
    const auto mark = [self markedRange];
    if (mark.location != NSNotFound)
        [line addAttribute:NSUnderlineStyleAttributeName value:@(NSUnderlineStyleSingle) range:mark];
    const auto selection = [self selectedRange];
    if (selection.location != NSNotFound && selection.length > 0)
        [line addAttribute:NSBackgroundColorAttributeName value:[NSColor selectedTextBackgroundColor] range:selection];
    return line;
}

- (NSAttributedString*)attributedSubstringForProposedRange:(NSRange)range actualRange:(NSRangePointer)actual {
    if (actual) *actual = missingRange;
    const auto value = field_.displayText();
    if (!byteRange(value, range)) return nil;
    if (actual) *actual = range;
    return [[self displayLine] attributedSubstringFromRange:range];
}

- (NSRect)firstRectForCharacterRange:(NSRange)range actualRange:(NSRangePointer)actual {
    if (actual) *actual = missingRange;
    if (!self.window || !byteRange(field_.displayText(), range)) return NSZeroRect;
    auto line = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)[self displayLine]);
    const auto start = CTLineGetOffsetForStringIndex(line, range.location, nullptr);
    const auto end = CTLineGetOffsetForStringIndex(line, NSMaxRange(range), nullptr);
    CFRelease(line);
    const auto rect = NSMakeRect(inset + std::min(start, end), NSMidY(self.bounds) - 11, std::max<CGFloat>(1, std::abs(end - start)), 22);
    if (actual) *actual = range;
    return [self.window convertRectToScreen:[self convertRect:rect toView:nil]];
}

- (NSUInteger)characterIndexForPoint:(NSPoint)point {
    if (!self.window) return NSNotFound;
    const auto local = [self convertPoint:[self.window convertPointFromScreen:point] fromView:nil];
    auto line = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)[self displayLine]);
    const auto index = CTLineGetStringIndexForPosition(line, CGPointMake(local.x - inset, 0));
    CFRelease(line);
    return index < 0 ? NSNotFound : static_cast<NSUInteger>(index);
}

- (void)drawRect:(NSRect)dirtyRect {
    [[NSColor textBackgroundColor] setFill];
    NSRectFill(dirtyRect);
    auto* line = [self displayLine];
    [line drawAtPoint:NSMakePoint(inset, NSMidY(self.bounds) - line.size.height / 2)];
    const auto selected = [self selectedRange];
    if (selected.location != NSNotFound && selected.length == 0) {
        const auto screen = [self firstRectForCharacterRange:selected actualRange:nullptr];
        [[NSColor textColor] setFill];
        NSRectFill([self convertRect:[self.window convertRectFromScreen:screen] fromView:nil]);
    }
}
@end

namespace {
void verify(NSWindow* window, SettingsNameView* view) {
    require([window makeFirstResponder:view], "AppKit did not focus the name field");
    auto& settings = [view field].settings;
    settings.editName("A🙂G");
    const auto token = checked(settings.beginNameInput(), "read AppKit focus token").value();
    checked(settings.selectName(token, {1, 5}), "select AppKit supplementary scalar");
    require(NSEqualRanges([view selectedRange], NSMakeRange(1, 2)), "AppKit did not report a UTF-16 selection");
    [view setMarkedText:@"🙂한" selectedRange:NSMakeRange(1, 0) replacementRange:missingRange];
    require(![view hasMarkedText], "AppKit accepted a surrogate interior offset");
    [view setMarkedText:@"🙂한" selectedRange:NSMakeRange(2, 1) replacementRange:missingRange];
    require([view hasMarkedText] && NSEqualRanges([view markedRange], NSMakeRange(1, 3)) &&
        NSEqualRanges([view selectedRange], NSMakeRange(3, 1)) && settings.name() == "A🙂G", "AppKit preview changed committed state or offsets");
    [view setMarkedText:[[NSAttributedString alloc] initWithString:@"日"] selectedRange:NSMakeRange(1, 0)
      replacementRange:NSMakeRange(2, 1)];
    NSRange actual{};
    auto* part = [view attributedSubstringForProposedRange:NSMakeRange(1, 3) actualRange:&actual];
    require([part.string isEqualToString:@"🙂日"] && NSEqualRanges(actual, NSMakeRange(1, 3)), "AppKit marked-relative replacement failed");
    const auto rect = [view firstRectForCharacterRange:NSMakeRange(1, 3) actualRange:&actual];
    require(rect.size.height > 0 && rect.size.width > 0 && NSEqualRanges(actual, NSMakeRange(1, 3)), "AppKit candidate anchor missing");
    [view insertText:@"漢" replacementRange:NSMakeRange(1, 3)];
    require(![view hasMarkedText] && settings.name() == "A漢G", "AppKit composition did not commit exactly once");
    checked(settings.editName(token, {TextEditAction::undo}), "undo AppKit explicit replacement");
    require(settings.name() == "A🙂G" && settings.nameSelection() == TextSelection{1, 5}, "AppKit undo lost original selection");
    [view setMarkedText:@"日" selectedRange:NSMakeRange(1, 0) replacementRange:missingRange];
    [view unmarkText];
    require(settings.name() == "A日G" && ![view hasMarkedText], "AppKit unmark did not accept the pending text");
    [view setMarkedText:@"🙂" selectedRange:NSMakeRange(2, 0) replacementRange:missingRange];
    [view insertText:@"한" replacementRange:NSMakeRange(2, 3)];
    require(settings.name() == "A日한" && ![view hasMarkedText], "AppKit projected replacement crossing the mark failed");
    [view setMarkedText:@"韓" selectedRange:NSMakeRange(1, 0) replacementRange:missingRange];
    require([window makeFirstResponder:nil], "AppKit did not relinquish focus");
    [view insertText:@"stale" replacementRange:missingRange];
    require(settings.name() == "A日한" && ![view hasMarkedText] && ![view field].focused(), "AppKit accepted text after blur");
    std::cout << "AppKit text input contracts passed\n";
}
} // namespace

int main(int argc, char* argv[]) try {
    @autoreleasepool {
        const bool testing = argc == 2 && std::string_view(argv[1]) == "--verify";
        require(argc == 1 || testing, "Usage: gui_native_text_input [--verify]");
        auto* app = [NSApplication sharedApplication];
        if (!testing) [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        auto* window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 420, 52)
            styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable backing:NSBackingStoreBuffered defer:NO];
        window.releasedWhenClosed = NO;
        window.title = @"GraphicsUI Settings · Name";
        auto* view = [[SettingsNameView alloc] initWithFrame:window.contentView.bounds];
        window.contentView = view;
        if (testing) verify(window, view);
        else {
            auto* observer = [[NSNotificationCenter defaultCenter] addObserverForName:NSWindowWillCloseNotification
                object:window queue:nil usingBlock:^(NSNotification*) { [app stop:nil]; }];
            [window makeFirstResponder:view];
            [window makeKeyAndOrderFront:nil];
            [app activate];
            [app run];
            [[NSNotificationCenter defaultCenter] removeObserver:observer];
        }
        [window close];
    }
    return EXIT_SUCCESS;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return EXIT_FAILURE;
}
