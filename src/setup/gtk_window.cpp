#ifndef _WIN32
#include "launcher.hpp"
#include "art.hpp"

#include <gtk/gtk.h>

#include <clocale>
#include <stdexcept>

namespace bb::setup {
namespace {
using namespace ui;

struct Painter final : Canvas {
    cairo_t* dc;
    explicit Painter(cairo_t* dc) : dc(dc) {}
    void color(Color value) {
        cairo_set_source_rgb(dc, (value >> 16)/255.0, ((value >> 8)&255)/255.0, (value&255)/255.0);
    }
    void rect(int x, int y, int w, int h, Color fill) override {
        color(fill);
        cairo_rectangle(dc,x,y,w,h);
        cairo_fill(dc);
    }
    void oval(int x, int y, int w, int h, Color fill) override {
        color(fill);
        cairo_save(dc);
        cairo_translate(dc,x+w*.5,y+h*.5);
        cairo_scale(dc,w*.5,h*.5);
        cairo_arc(dc,0,0,1,0,2*G_PI);
        cairo_restore(dc);
        cairo_fill(dc);
    }
    void polygon(Color fill, std::span<const Point> points) override {
        color(fill);
        cairo_new_path(dc);
        for (auto p : points) cairo_line_to(dc,p.x,p.y);
        cairo_close_path(dc);
        cairo_fill(dc);
    }
    void text(Box area, const std::string& value, int pixels, Color ink, bool bold, bool centered) override {
        color(ink);
        auto layout = pango_cairo_create_layout(dc);
        auto font = pango_font_description_new();
        pango_font_description_set_family(font, "Liberation Sans, Arial, Sans");
        pango_font_description_set_absolute_size(font, pixels*PANGO_SCALE);
        pango_font_description_set_weight(font, bold ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL);
        pango_layout_set_font_description(layout,font);
        pango_layout_set_text(layout,value.c_str(),-1);
        pango_layout_set_width(layout,area.w*PANGO_SCALE);
        pango_layout_set_ellipsize(layout,PANGO_ELLIPSIZE_END);
        pango_layout_set_single_paragraph_mode(layout,TRUE);
        if (centered) pango_layout_set_alignment(layout,PANGO_ALIGN_CENTER);
        int h;
        pango_layout_get_pixel_size(layout,nullptr,&h);
        cairo_move_to(dc,area.x,area.y+(area.h-h)/2);
        pango_cairo_show_layout(dc,layout);
        pango_font_description_free(font);
        g_object_unref(layout);
    }
};

struct Window {
    Launcher& model;
    GtkWidget* window;
    GtkWidget* controls[Count]{};
    GtkWidget* canvas;
    guint timer = 0;
    int lastPercent = 0;

    State state() const {
        return {model.options, model.installed, model.error, model.busy() ? model.progress.load() : 0};
    }

    void update() {
        auto st = state();
        for (int i = 0; i < Count; ++i) {
            gtk_widget_set_sensitive(controls[i],!model.busy() || i == Cancel);
            std::string name = label(Control(i),st);
            atk_object_set_name(gtk_widget_get_accessible(controls[i]),name.c_str());
        }
        gtk_widget_set_tooltip_text(canvas,model.error.empty() ? nullptr : model.error.c_str());
        gtk_widget_queue_draw(window);
    }

    void source(const char* path) {
        if (!path || model.busy()) return;
        gtk_entry_set_text(GTK_ENTRY(controls[Source]),path);
        gtk_editable_set_position(GTK_EDITABLE(controls[Source]),-1);
        gtk_widget_grab_focus(controls[Play]);
    }

    void choose() {
        auto dialog = gtk_file_chooser_native_new("Choose your original ZIP or DCR movie",
            GTK_WINDOW(window),GTK_FILE_CHOOSER_ACTION_OPEN,"Open","Cancel");
        auto filter = gtk_file_filter_new();
        gtk_file_filter_set_name(filter,"Battle Blitz game data");
        gtk_file_filter_add_pattern(filter,"*.[zZ][iI][pP]");
        gtk_file_filter_add_pattern(filter,"*.[dD][cC][rR]");
        gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dialog),filter);
        if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
            auto path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
            source(path);
            g_free(path);
        }
        g_object_unref(dialog);
    }

    void activate(GtkWidget* widget) {
        if (widget == controls[Cancel]) {
            if (model.requestClose()) gtk_widget_destroy(window);
            return;
        }
        if (model.busy()) return;
        if (widget == controls[Browse]) { choose(); return; }
        if (widget == controls[Picture]) model.options.picture = !model.options.picture;
        if (widget == controls[Sound]) model.options.sound = !model.options.sound;
        if (widget == controls[Play] || widget == controls[Source]) {
            model.start(gtk_entry_get_text(GTK_ENTRY(controls[Source])));
            if (model.busy()) timer = g_timeout_add(40,tick,this);
        }
        update();
    }

    static gboolean tick(gpointer data) {
        auto& self = *static_cast<Window*>(data);
        if (self.model.poll()) {
            self.timer = 0;
            if (self.model.accepted || self.model.cancelled()) gtk_widget_destroy(self.window);
            else {
                self.update();
                gtk_widget_grab_focus(self.controls[Source]);
            }
            return G_SOURCE_REMOVE;
        }
        int progress = self.model.progress.load();
        if (self.lastPercent != progress) {
            self.lastPercent = progress;
            gtk_widget_queue_draw(self.canvas);
        }
        return G_SOURCE_CONTINUE;
    }

    static gboolean draw(GtkWidget* widget, cairo_t* dc, gpointer data) {
        auto& self = *static_cast<Window*>(data);
        Painter painter(dc);
        auto state = self.state();
        if (widget == self.canvas) {
            backdrop(painter,state,gtk_widget_has_focus(self.controls[Source]));
        } else {
            auto id = Control(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(widget),"control")));
            auto flags = gtk_widget_get_state_flags(widget);
            cairo_translate(dc,-bounds[id].x,-bounds[id].y);
            button(painter,id,state,flags & GTK_STATE_FLAG_PRELIGHT,gtk_widget_has_visible_focus(widget),
                   flags & GTK_STATE_FLAG_ACTIVE);
        }
        return TRUE;
    }

    static void drop(GtkWidget*, GdkDragContext*, gint, gint, GtkSelectionData* selection,
                     guint, guint, gpointer data) {
        auto& self = *static_cast<Window*>(data);
        auto uris = gtk_selection_data_get_uris(selection);
        auto file = uris && uris[0] && !uris[1] ? g_file_new_for_uri(uris[0]) : nullptr;
        auto path = file ? g_file_get_path(file) : nullptr;
        bool ok = path && !self.model.busy();
        if (ok) self.source(path);
        else if (!self.model.busy()) {
            self.model.error = "Drop one local ZIP, DCR movie or game folder.";
            self.update();
        }
        // GTK_DEST_DEFAULT_DROP completes the transfer after this signal.
        g_free(path);
        if (file) g_object_unref(file);
        g_strfreev(uris);
    }

    explicit Window(Launcher& model) : model(model) {
        window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
        gtk_window_set_title(GTK_WINDOW(window),"OpenBattleBlitz | Setup");
        gtk_window_set_position(GTK_WINDOW(window),GTK_WIN_POS_CENTER);
        gtk_window_set_resizable(GTK_WINDOW(window),FALSE);
        auto fixed = gtk_fixed_new();
        gtk_container_add(GTK_CONTAINER(window),fixed);
        canvas = gtk_drawing_area_new();
        gtk_widget_set_size_request(canvas,width,height);
        gtk_fixed_put(GTK_FIXED(fixed),canvas,0,0);
        g_signal_connect(canvas,"draw",G_CALLBACK(draw),this);
        g_signal_connect(window,"delete-event",G_CALLBACK(+[](GtkWidget*, GdkEvent*, gpointer ptr) -> gboolean {
            return !static_cast<Window*>(ptr)->model.requestClose();
        }),this);
        g_signal_connect(window,"key-press-event",G_CALLBACK(+[](GtkWidget* w, GdkEventKey* e, gpointer ptr) -> gboolean {
            auto& self = *static_cast<Window*>(ptr);
            if (e->keyval == GDK_KEY_Escape) {
                if (self.model.requestClose()) gtk_widget_destroy(w);
                return TRUE;
            }
            return FALSE;
        }),this);
        g_signal_connect(window,"destroy",G_CALLBACK(+[](GtkWidget*, gpointer ptr) {
            auto& self = *static_cast<Window*>(ptr);
            if (self.timer) g_source_remove(self.timer);
            if (gtk_main_level()) gtk_main_quit();
        }),this);

        auto css = gtk_css_provider_new();
        gtk_css_provider_load_from_data(css,
            "* { min-width:0; min-height:0; margin:0; padding:0; border:0; border-radius:0; "
            "background:#070f20; color:#f7fbff; box-shadow:none; font:16px Sans; caret-color:#53efd8; } "
            "entry { padding:0 9px; } entry placeholder { color:#91a9c6; } selection { background:#155d72; }",-1,nullptr);
        for (int i = 0; i < Count; ++i) {
            auto w = controls[i] = i == Source ? gtk_entry_new() : gtk_button_new();
            auto box = bounds[i];
            gtk_style_context_add_provider(gtk_widget_get_style_context(w),
                GTK_STYLE_PROVIDER(css),GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
            gtk_widget_set_size_request(w,box.w,box.h);
            gtk_fixed_put(GTK_FIXED(fixed),w,box.x,box.y);
            if (i == Source) {
                gtk_entry_set_placeholder_text(GTK_ENTRY(w),"Paste a file or folder path");
                g_signal_connect(w,"changed",G_CALLBACK(+[](GtkEntry*, gpointer ptr) {
                    auto& self = *static_cast<Window*>(ptr);
                    self.model.error.clear();
                    gtk_widget_queue_draw(self.canvas);
                }),this);
                g_signal_connect_swapped(w,"notify::has-focus",G_CALLBACK(gtk_widget_queue_draw),canvas);
            } else {
                g_object_set_data(G_OBJECT(w),"control",GINT_TO_POINTER(i));
                g_signal_connect(w,"draw",G_CALLBACK(draw),this);
            }
            g_signal_connect(w,i == Source ? "activate" : "clicked",
                G_CALLBACK(+[](GtkWidget* w, gpointer ptr) { static_cast<Window*>(ptr)->activate(w); }),this);
        }
        g_object_unref(css);
        if (!model.initial.empty()) {
            auto originalError = model.error;
            gtk_entry_set_text(GTK_ENTRY(controls[Source]),utf8Path(model.initial).c_str());
            model.error = originalError;
        }
        for (auto target : {window,controls[Source]}) {
            gtk_drag_dest_set(target,GtkDestDefaults(GTK_DEST_DEFAULT_MOTION | GTK_DEST_DEFAULT_DROP),nullptr,0,GDK_ACTION_COPY);
            gtk_drag_dest_add_uri_targets(target);
            g_signal_connect(target,"drag-data-received",G_CALLBACK(drop),this);
        }
        gtk_widget_grab_focus(controls[model.initial.empty() ? Source : Play]);
        update();
    }
};
} // namespace

bool showWindow(Launcher& window) {
    if (!gtk_init_check(nullptr,nullptr))
        throw std::runtime_error("Setup needs a display. Use bb_setup install SOURCE ROOT for console setup.");
    // Keep numeric parsing identical to the direct-launch path in all locales.
    std::setlocale(LC_NUMERIC, "C");
    Window view(window);
    gtk_widget_show_all(view.window);
    gtk_main();
    return window.accepted;
}

} // namespace bb::setup
#endif
