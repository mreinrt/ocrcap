#include <gtk/gtk.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <string.h>
#include <unistd.h>
#include <limits.h>  // for PATH_MAX

typedef struct {
    double region_r, region_g, region_b, region_alpha;
    gboolean crosshair_enable;
    double crosshair_r, crosshair_g, crosshair_b;
} OCRCapConfig;

static OCRCapConfig config;
static GtkWidget *prefs_dialog = NULL;

// Forward declarations
static void save_config(void);
static void load_config(void);
static void ensure_config_dir(void);

// ---------------- CONFIG PATHS ----------------
static const char *config_dir(void) {
    static char path[PATH_MAX];
    const char *home = getenv("HOME");
    if (!home) home = ".";
    snprintf(path, sizeof(path), "%s/.config/ocrcap", home);
    return path;
}

static const char *config_file(void) {
    static char path[PATH_MAX];
    const char *dir = config_dir();
    // Use snprintf and ignore the warning by casting result
    int written = snprintf(path, sizeof(path), "%s/ocrcap.conf", dir);
    if (written < 0 || (size_t)written >= sizeof(path)) {
        // Fallback if path is too long
        return "/tmp/ocrcap.conf";
    }
    return path;
}

// ---------------- CONFIG FUNCTIONS ----------------
static void ensure_config_dir(void) {
    const char *dir = config_dir();
    mkdir(dir, 0755);
}

static void set_default_config(void) {
    config.region_r = 0.98;
    config.region_g = 0.38;
    config.region_b = 0.008;
    config.region_alpha = 0.2;
    config.crosshair_enable = TRUE;
    config.crosshair_r = 1.0;
    config.crosshair_g = 0.0;
    config.crosshair_b = 0.0;
}

static void load_config(void) {
    FILE *f = fopen(config_file(), "r");
    if (!f) {
        ensure_config_dir();
        set_default_config();
        save_config();
        return;
    }

    int crosshair_int;
    int items_read = fscanf(f,
        "region_r = %lf\n"
        "region_g = %lf\n"
        "region_b = %lf\n"
        "region_alpha = %lf\n"
        "crosshair_enable = %d\n"
        "crosshair_r = %lf\n"
        "crosshair_g = %lf\n"
        "crosshair_b = %lf\n",
        &config.region_r, &config.region_g, &config.region_b, &config.region_alpha,
        &crosshair_int,
        &config.crosshair_r, &config.crosshair_g, &config.crosshair_b
    );

    if (items_read != 8) {
        // If read failed, use defaults
        set_default_config();
    } else {
        config.crosshair_enable = (crosshair_int != 0);
    }

    fclose(f);
}

static void save_config(void) {
    ensure_config_dir();
    FILE *f = fopen(config_file(), "w");
    if (!f) {
        g_printerr("Failed to open config file for writing: %s\n", config_file());
        return;
    }

    fprintf(f,
        "region_r = %f\n"
        "region_g = %f\n"
        "region_b = %f\n"
        "region_alpha = %f\n"
        "crosshair_enable = %d\n"
        "crosshair_r = %f\n"
        "crosshair_g = %f\n"
        "crosshair_b = %f\n",
        config.region_r, config.region_g, config.region_b, config.region_alpha,
        config.crosshair_enable ? 1 : 0,
        config.crosshair_r, config.crosshair_g, config.crosshair_b
    );

    fclose(f);
    g_print("Preferences saved successfully.\n");
}

// ---------------- UI CALLBACKS ----------------
static gboolean on_preview_draw(GtkWidget *widget, cairo_t *cr, gpointer data) {
    GtkAllocation allocation;
    gtk_widget_get_allocation(widget, &allocation);
    int w = allocation.width;
    int h = allocation.height;

    // Draw checkerboard background
    int check = 10;
    for (int x = 0; x < w; x += check) {
        for (int y = 0; y < h; y += check) {
            if ((x/check + y/check) % 2 == 0)
                cairo_set_source_rgb(cr, 0.8, 0.8, 0.8);
            else
                cairo_set_source_rgb(cr, 0.6, 0.6, 0.6);
            cairo_rectangle(cr, x, y, check, check);
            cairo_fill(cr);
        }
    }

    // Draw region overlay color
    cairo_set_source_rgba(cr, config.region_r, config.region_g, config.region_b, config.region_alpha);
    cairo_rectangle(cr, 0, 0, w, h);
    cairo_fill(cr);

    // Draw crosshair if enabled
    if (config.crosshair_enable) {
        cairo_set_source_rgb(cr, config.crosshair_r, config.crosshair_g, config.crosshair_b);
        int cx = w/2, cy = h/2;
        cairo_set_line_width(cr, 2.0);
        cairo_move_to(cr, cx, 0); 
        cairo_line_to(cr, cx, h);
        cairo_move_to(cr, 0, cy); 
        cairo_line_to(cr, w, cy);
        cairo_stroke(cr);
    }

    return FALSE;
}

static void on_region_color_set(GtkColorButton *button, gpointer data) {
    GdkRGBA color;
    gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(button), &color);
    config.region_r = color.red;
    config.region_g = color.green;
    config.region_b = color.blue;

    GtkWidget *preview = GTK_WIDGET(g_object_get_data(G_OBJECT(prefs_dialog), "preview"));
    gtk_widget_queue_draw(preview);
}

static void on_alpha_changed(GtkSpinButton *spin, gpointer data) {
    config.region_alpha = gtk_spin_button_get_value(spin);
    GtkWidget *preview = GTK_WIDGET(g_object_get_data(G_OBJECT(prefs_dialog), "preview"));
    gtk_widget_queue_draw(preview);
}

static void on_crosshair_toggled(GtkToggleButton *btn, gpointer data) {
    config.crosshair_enable = gtk_toggle_button_get_active(btn);
    GtkWidget *preview = GTK_WIDGET(g_object_get_data(G_OBJECT(prefs_dialog), "preview"));
    gtk_widget_queue_draw(preview);
}

static void on_crosshair_color_set(GtkColorButton *button, gpointer data) {
    GdkRGBA color;
    gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(button), &color);
    config.crosshair_r = color.red;
    config.crosshair_g = color.green;
    config.crosshair_b = color.blue;

    GtkWidget *preview = GTK_WIDGET(g_object_get_data(G_OBJECT(prefs_dialog), "preview"));
    gtk_widget_queue_draw(preview);
}

static void on_save_clicked(GtkWidget *widget, gpointer data) {
    save_config();
    gtk_widget_destroy(prefs_dialog);
    prefs_dialog = NULL;
    gtk_main_quit();
}

static void on_cancel_clicked(GtkWidget *widget, gpointer data) {
    gtk_widget_destroy(prefs_dialog);
    prefs_dialog = NULL;
    gtk_main_quit();
}

// ---------------- PREFS DIALOG ----------------
static void show_prefs_dialog(void) {
    load_config();

    prefs_dialog = gtk_dialog_new();
    gtk_window_set_title(GTK_WINDOW(prefs_dialog), "OCRCap Preferences");
    gtk_window_set_default_size(GTK_WINDOW(prefs_dialog), 400, 400);
    gtk_window_set_position(GTK_WINDOW(prefs_dialog), GTK_WIN_POS_CENTER);
    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(prefs_dialog));

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(vbox), 10);
    gtk_container_add(GTK_CONTAINER(content), vbox);

    // --- Region selector color ---
    GtkWidget *region_label = gtk_label_new("Region Selector Color:");
    gtk_box_pack_start(GTK_BOX(vbox), region_label, FALSE, FALSE, 0);

    GtkWidget *color_btn = gtk_color_button_new();
    GdkRGBA col = {config.region_r, config.region_g, config.region_b, 1.0};
    gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(color_btn), &col);
    g_signal_connect(color_btn, "color-set", G_CALLBACK(on_region_color_set), NULL);
    gtk_box_pack_start(GTK_BOX(vbox), color_btn, FALSE, FALSE, 0);

    // --- Transparency ---
    GtkWidget *trans_label = gtk_label_new("Transparency:");
    gtk_box_pack_start(GTK_BOX(vbox), trans_label, FALSE, FALSE, 0);

    GtkWidget *alpha_spin = gtk_spin_button_new_with_range(0.0, 1.0, 0.05);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(alpha_spin), config.region_alpha);
    g_signal_connect(alpha_spin, "value-changed", G_CALLBACK(on_alpha_changed), NULL);
    gtk_box_pack_start(GTK_BOX(vbox), alpha_spin, FALSE, FALSE, 0);

    // --- Crosshair ---
    GtkWidget *cross_check = gtk_check_button_new_with_label("Enable Crosshair");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(cross_check), config.crosshair_enable);
    g_signal_connect(cross_check, "toggled", G_CALLBACK(on_crosshair_toggled), NULL);
    gtk_box_pack_start(GTK_BOX(vbox), cross_check, FALSE, FALSE, 0);

    GtkWidget *cross_color_btn = gtk_color_button_new();
    GdkRGBA cc = {config.crosshair_r, config.crosshair_g, config.crosshair_b, 1.0};
    gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(cross_color_btn), &cc);
    g_signal_connect(cross_color_btn, "color-set", G_CALLBACK(on_crosshair_color_set), NULL);
    gtk_box_pack_start(GTK_BOX(vbox), cross_color_btn, FALSE, FALSE, 0);

    // --- Preview ---
    GtkWidget *preview_frame = gtk_frame_new("Preview");
    gtk_box_pack_start(GTK_BOX(vbox), preview_frame, TRUE, TRUE, 0);
    GtkWidget *preview = gtk_drawing_area_new();
    gtk_widget_set_size_request(preview, -1, 100);
    gtk_container_add(GTK_CONTAINER(preview_frame), preview);
    g_signal_connect(preview, "draw", G_CALLBACK(on_preview_draw), NULL);
    g_object_set_data(G_OBJECT(prefs_dialog), "preview", preview);

    // --- Buttons ---
    GtkWidget *button_box = gtk_button_box_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_button_box_set_layout(GTK_BUTTON_BOX(button_box), GTK_BUTTONBOX_END);
    gtk_box_pack_start(GTK_BOX(vbox), button_box, FALSE, FALSE, 0);

    GtkWidget *save_btn = gtk_button_new_with_label("Save");
    GtkWidget *cancel_btn = gtk_button_new_with_label("Cancel");
    gtk_container_add(GTK_CONTAINER(button_box), cancel_btn);
    gtk_container_add(GTK_CONTAINER(button_box), save_btn);
    g_signal_connect(save_btn, "clicked", G_CALLBACK(on_save_clicked), NULL);
    g_signal_connect(cancel_btn, "clicked", G_CALLBACK(on_cancel_clicked), NULL);

    gtk_widget_show_all(prefs_dialog);
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    show_prefs_dialog();
    gtk_main();
    return 0;
}