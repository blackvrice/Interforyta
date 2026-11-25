#include "name_field.hpp"

#include <gtk/gtk.h>

namespace {
using namespace graphics_ui::example;

constexpr int inset = 10;
struct GtkNameField {
    NameField field;
    GtkWidget* area{};
    GtkIMContext* context{};
    bool resetting{};

    bool acceptsInput() const { return !resetting && field.focused(); }
    void refresh() const { gtk_widget_queue_draw(area); }

    void focus(bool active) {
        field.focus(active);
        if (active) gtk_im_context_focus_in(context);
        else {
            gtk_im_context_reset(context);
            gtk_im_context_focus_out(context);
        }
        refresh();
    }

    void cancel() {
        field.composition.end();
        resetting = true;
        gtk_im_context_reset(context);
        resetting = false;
        refresh();
    }

    void update(std::string_view text, int cursor) {
        if (!acceptsInput()) return;
        auto bounds = textBoundaries(text);
        if (!bounds || cursor < 0 || static_cast<std::size_t>(cursor) >= bounds->scalars.size()) return;
        const auto byte = bounds->scalars[static_cast<std::size_t>(cursor)];
        if (!field.composition.active()) field.composition.start(field.settings);
        if (field.composition.update(field.settings, text, {byte, byte})) refresh();
    }

    bool deleteSurrounding(int offset, int count) {
        if (!acceptsInput() || count < 0) return false;
        const auto boundaries = checked(textBoundaries(field.settings.name()), "read GTK surrounding boundaries");
        const auto caret = std::ranges::lower_bound(boundaries.scalars, field.settings.nameSelection().caret);
        const auto first = std::distance(boundaries.scalars.begin(), caret) + static_cast<std::int64_t>(offset);
        const auto end = first + count;
        if (first < 0 || end >= std::ssize(boundaries.scalars)) return false;
        const TextSelection range{boundaries.scalars[first], boundaries.scalars[end]};
        const bool accepted = field.insert("", range);
        refresh();
        return accepted;
    }
};

void draw(GtkDrawingArea* area, cairo_t* cr, int width, int height, gpointer data) {
    auto& host = *static_cast<GtkNameField*>(data);
    const auto value = host.field.displayText();
    auto* layout = gtk_widget_create_pango_layout(GTK_WIDGET(area), value.c_str());
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_paint(cr);
    auto* attributes = pango_attr_list_new();
    const auto apply = [&](PangoAttribute* attribute, TextSelection range) {
        attribute->start_index = static_cast<guint>(std::min(range.anchor, range.caret));
        attribute->end_index = static_cast<guint>(std::max(range.anchor, range.caret));
        pango_attr_list_insert(attributes, attribute);
    };
    const auto selection = host.field.displaySelection();
    if (const auto* preview = host.field.composition.preview())
        apply(pango_attr_underline_new(PANGO_UNDERLINE_SINGLE), preview->range);
    if (host.field.focused() && selection.anchor != selection.caret)
        apply(pango_attr_background_new(0x9900, 0xc200, 0xff00), selection);
    pango_layout_set_attributes(layout, attributes);
    int line_height = 0;
    pango_layout_get_pixel_size(layout, nullptr, &line_height);
    const int top = (height - line_height) / 2;
    PangoRectangle cursor{};
    pango_layout_get_cursor_pos(layout, static_cast<int>(selection.caret), &cursor, nullptr);
    const int x = std::clamp(inset + PANGO_PIXELS(cursor.x), 0, std::max(0, width - 1));
    const GdkRectangle anchor{x, top + PANGO_PIXELS(cursor.y), 1, std::max(1, PANGO_PIXELS(cursor.height))};
    gtk_im_context_set_cursor_location(host.context, &anchor);
    cairo_move_to(cr, inset, top);
    cairo_set_source_rgb(cr, .12, .16, .23);
    pango_cairo_show_layout(cr, layout);
    if (host.field.focused() && selection.anchor == selection.caret) {
        cairo_rectangle(cr, anchor.x, anchor.y, anchor.width, anchor.height);
        cairo_fill(cr);
    }
    pango_attr_list_unref(attributes);
    g_object_unref(layout);
}

gboolean keyPressed(GtkEventControllerKey*, guint key, guint, GdkModifierType state, gpointer data) {
    auto& host = *static_cast<GtkNameField*>(data);
    if (!host.acceptsInput()) return FALSE;
    if (key == GDK_KEY_Escape && host.field.composition.active()) {
        host.cancel();
        return TRUE;
    }
    using Action = TextEditAction;
    const bool shift = state & GDK_SHIFT_MASK;
    Action action;
    if (state & GDK_CONTROL_MASK) {
        switch (gdk_keyval_to_lower(key)) {
        case GDK_KEY_a: action = Action::select_all; break;
        case GDK_KEY_z: action = shift ? Action::redo : Action::undo; break;
        default: return FALSE;
        }
    } else {
        switch (key) {
        case GDK_KEY_Left: action = Action::previous; break;
        case GDK_KEY_Right: action = Action::next; break;
        case GDK_KEY_Home: action = Action::start; break;
        case GDK_KEY_End: action = Action::end; break;
        case GDK_KEY_BackSpace: action = Action::erase_previous; break;
        case GDK_KEY_Delete: action = Action::erase_next; break;
        default: return FALSE;
        }
    }
    host.cancel();
    return host.field.edit({action, {}, shift});
}

void connectInput(GtkNameField& host) {
    gtk_im_context_set_client_widget(host.context, host.area);
    gtk_im_context_set_use_preedit(host.context, TRUE);
    auto* keys = gtk_event_controller_key_new();
    gtk_event_controller_key_set_im_context(GTK_EVENT_CONTROLLER_KEY(keys), host.context);
    g_signal_connect(keys, "key-pressed", G_CALLBACK(keyPressed), &host);
    gtk_widget_add_controller(host.area, keys);

    auto* focus = gtk_event_controller_focus_new();
    g_signal_connect(focus, "enter", G_CALLBACK(+[](GtkEventControllerFocus*, gpointer data) {
        static_cast<GtkNameField*>(data)->focus(true);
    }), &host);
    g_signal_connect(focus, "leave", G_CALLBACK(+[](GtkEventControllerFocus*, gpointer data) {
        static_cast<GtkNameField*>(data)->focus(false);
    }), &host);
    gtk_widget_add_controller(host.area, focus);
    auto* click = gtk_gesture_click_new();
    g_signal_connect(click, "pressed", G_CALLBACK(+[](GtkGestureClick*, int, double, double, gpointer data) {
        gtk_widget_grab_focus(static_cast<GtkNameField*>(data)->area);
    }), &host);
    gtk_widget_add_controller(host.area, GTK_EVENT_CONTROLLER(click));

    g_signal_connect(host.context, "preedit-start", G_CALLBACK(+[](GtkIMContext*, gpointer data) {
        auto& self = *static_cast<GtkNameField*>(data);
        if (self.acceptsInput()) self.field.composition.start(self.field.settings);
    }), &host);
    g_signal_connect(host.context, "preedit-changed", G_CALLBACK(+[](GtkIMContext* context, gpointer data) {
        gchar* text = nullptr;
        int cursor = 0;
        gtk_im_context_get_preedit_string(context, &text, nullptr, &cursor);
        static_cast<GtkNameField*>(data)->update(text ? text : "", cursor);
        g_free(text);
    }), &host);
    g_signal_connect(host.context, "preedit-end", G_CALLBACK(+[](GtkIMContext*, gpointer data) {
        auto& self = *static_cast<GtkNameField*>(data);
        self.field.composition.end();
        self.refresh();
    }), &host);
    g_signal_connect(host.context, "commit", G_CALLBACK(+[](GtkIMContext*, const gchar* text, gpointer data) {
        auto& self = *static_cast<GtkNameField*>(data);
        if (self.acceptsInput() && text) {
            self.field.insert(text);
            self.refresh();
        }
    }), &host);
    g_signal_connect(host.context, "retrieve-surrounding", G_CALLBACK(+[](GtkIMContext* context, gpointer data) -> gboolean {
        auto& self = *static_cast<GtkNameField*>(data);
        if (!self.acceptsInput()) return FALSE;
        const auto text = self.field.settings.name();
        const auto selection = self.field.settings.nameSelection();
        gtk_im_context_set_surrounding_with_selection(context, text.c_str(), static_cast<int>(text.size()),
            static_cast<int>(selection.caret), static_cast<int>(selection.anchor));
        return TRUE;
    }), &host);
    g_signal_connect(host.context, "delete-surrounding", G_CALLBACK(+[](GtkIMContext*, int offset, int count, gpointer data) -> gboolean {
        return static_cast<GtkNameField*>(data)->deleteSurrounding(offset, count);
    }), &host);
}

void verify(GtkWindow* window, GtkNameField& host) {
    gtk_widget_realize(GTK_WIDGET(window));
    auto* surface = gtk_native_get_surface(GTK_NATIVE(window));
    require(surface, "GTK test window did not get a native surface");
    auto* display = gdk_surface_get_display(surface);
    auto* keyboard = gdk_seat_get_keyboard(gdk_display_get_default_seat(display));
    require(keyboard, "GTK test display has no keyboard");
    const auto send = [&](guint key, bool pressed, GdkModifierType modifiers) {
        GdkKeymapKey* mapped = nullptr;
        int count = 0;
        require(gdk_display_map_keyval(display, key, &mapped, &count) && count > 0, "map GTK test key");
        const auto binding = mapped[0];
        g_free(mapped);
        require(gtk_im_context_filter_key(host.context, pressed, surface, keyboard, GDK_CURRENT_TIME,
            binding.keycode, modifiers, binding.group), "built-in GTK input did not handle a composition key");
    };
    constexpr auto shift_ctrl = static_cast<GdkModifierType>(GDK_SHIFT_MASK | GDK_CONTROL_MASK);
    constexpr auto no_modifiers = static_cast<GdkModifierType>(0);
    host.focus(true);
    auto& settings = host.field.settings;
    settings.editName("A🙂G");
    const auto session = checked(settings.beginNameInput(), "read GTK Settings focus").value();
    checked(settings.selectName(session, {1, 5}), "select supplementary scalar");
    g_signal_emit_by_name(host.context, "preedit-start");
    host.update("한국", 1);
    require(host.field.displayText() == "A한국G" && host.field.displaySelection() == TextSelection{4, 4} &&
        settings.name() == "A🙂G", "GTK preview or character cursor changed the model");

    gchar* surrounding = nullptr;
    int caret = 0, anchor = 0;
    require(gtk_im_context_get_surrounding_with_selection(host.context, &surrounding, &caret, &anchor),
        "GTK surrounding text unavailable");
    const std::string surrounding_text(surrounding);
    g_free(surrounding);
    require(surrounding_text == "A🙂G" && caret == 5 && anchor == 1, "GTK surrounding offsets must be UTF-8 bytes");
    g_signal_emit_by_name(host.context, "preedit-end");
    g_signal_emit_by_name(host.context, "commit", "漢");
    require(settings.name() == "A漢G" && settings.nameSelection() == TextSelection{4, 4}, "GTK commit failed");
    require(gtk_im_context_delete_surrounding(host.context, -1, 1) && settings.name() == "AG", "GTK surrounding delete failed");
    require(!gtk_im_context_delete_surrounding(host.context, -3, 1), "GTK accepted an out-of-range surrounding delete");

    send(GDK_KEY_U, true, shift_ctrl);
    send(GDK_KEY_Control_L, false, shift_ctrl);
    for (const auto key : {GDK_KEY_d, GDK_KEY_5, GDK_KEY_5, GDK_KEY_c}) send(key, true, no_modifiers);
    require(host.field.composition.preview() && settings.name() == "AG", "GTK built-in input did not route preedit-changed");
    send(GDK_KEY_Return, true, no_modifiers);
    require(settings.name() == "A한G" && !host.field.composition.preview(), "GTK built-in Unicode input did not commit");
    send(GDK_KEY_U, true, shift_ctrl);
    require(host.field.composition.preview(), "second GTK built-in composition did not start");
    host.focus(false);
    g_signal_emit_by_name(host.context, "commit", "stale");
    require(settings.name() == "A한G" && !host.field.composition.preview() && !host.field.focused(), "GTK blur committed pending text");
    std::cout << "GTK text input contracts passed\n";
}
} // namespace

int main(int argc, char* argv[]) try {
    const bool testing = argc == 2 && std::string_view(argv[1]) == "--verify";
    require(argc == 1 || testing, "Usage: gui_native_text_input [--verify]");
    require(gtk_init_check(), "GTK could not open a display");
    GtkNameField host;
    auto* window = GTK_WINDOW(gtk_window_new());
    host.area = gtk_drawing_area_new();
    host.context = testing ? gtk_im_context_simple_new() : gtk_im_multicontext_new();
    gtk_window_set_title(window, "GraphicsUI Settings · Name");
    gtk_window_set_default_size(window, 420, 52);
    gtk_window_set_child(window, host.area);
    gtk_widget_set_focusable(host.area, TRUE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(host.area), draw, &host, nullptr);
    connectInput(host);
    if (testing) verify(window, host);
    else {
        auto* loop = g_main_loop_new(nullptr, FALSE);
        g_signal_connect(window, "close-request", G_CALLBACK(+[](GtkWindow*, gpointer data) -> gboolean {
            g_main_loop_quit(static_cast<GMainLoop*>(data));
            return TRUE;
        }), loop);
        gtk_window_present(window);
        gtk_widget_grab_focus(host.area);
        g_main_loop_run(loop);
        g_main_loop_unref(loop);
    }
    gtk_im_context_set_client_widget(host.context, nullptr);
    gtk_window_destroy(window);
    g_object_unref(host.context);
    return EXIT_SUCCESS;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return EXIT_FAILURE;
}
