#include <gtk/gtk.h>
#include <gdk/gdk.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <tesseract/capi.h>
#include <leptonica/allheaders.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>

/* ---------------- CONFIG STRUCT ---------------- */
typedef struct {
    double region_r, region_g, region_b, region_alpha;
    gboolean crosshair_enable;
    double crosshair_r, crosshair_g, crosshair_b;
} OCRCapConfig;

static OCRCapConfig config;

/* ---------------- GLOBALS ---------------- */
static GtkWidget *overlay_window;
static gint start_x, start_y, end_x, end_y;
static gboolean selecting = FALSE;
static gint mouse_x, mouse_y;
static gboolean mouse_inside = FALSE;
static pid_t primary_pid = 0;
static pid_t clipboard_pid = 0;

/* ---------------- CONFIG FUNCTIONS ---------------- */
static const char *config_file(void) {
    static char path[512];
    const char *home = getenv("HOME");
    if (!home) home = ".";
    snprintf(path, sizeof(path), "%s/.config/ocrcap/ocrcap.conf", home);
    return path;
}

static void load_config(void) {
    FILE *f = fopen(config_file(), "r");
    if (!f) {
        config.region_r = 0.98; 
        config.region_g = 0.38; 
        config.region_b = 0.008;
        config.region_alpha = 0.2;
        config.crosshair_enable = FALSE;
        config.crosshair_r = 1.0; 
        config.crosshair_g = 0.0; 
        config.crosshair_b = 0.0;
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
    
    if (items_read == 8) {
        config.crosshair_enable = (crosshair_int != 0);
    }
    
    fclose(f);
}

static gboolean delayed_quit(gpointer data) {
    // Kill any remaining xclip processes
    if (primary_pid > 0) {
        kill(primary_pid, SIGTERM);
        waitpid(primary_pid, NULL, WNOHANG);
    }
    if (clipboard_pid > 0) {
        kill(clipboard_pid, SIGTERM);
        waitpid(clipboard_pid, NULL, WNOHANG);
    }
    gtk_main_quit();
    return FALSE;
}

/* ---------------- DRAW ---------------- */
static gboolean on_draw(GtkWidget *widget, cairo_t *cr, gpointer data) {
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    if (selecting) {
        cairo_set_source_rgba(cr, config.region_r, config.region_g, config.region_b, config.region_alpha);
        gint x = MIN(start_x, end_x);
        gint y = MIN(start_y, end_y);
        gint w = abs(end_x - start_x);
        gint h = abs(end_y - start_y);
        cairo_rectangle(cr, x, y, w, h);
        cairo_fill(cr);
    }

    if (config.crosshair_enable && mouse_inside) {
        cairo_set_source_rgb(cr, config.crosshair_r, config.crosshair_g, config.crosshair_b);
        gint w = gtk_widget_get_allocated_width(widget);
        gint h = gtk_widget_get_allocated_height(widget);
        cairo_set_line_width(cr, 1.5);
        cairo_move_to(cr, mouse_x, 0); 
        cairo_line_to(cr, mouse_x, h);
        cairo_move_to(cr, 0, mouse_y); 
        cairo_line_to(cr, w, mouse_y);
        cairo_stroke(cr);
    }

    return FALSE;
}

/* ---------------- MOUSE EVENTS ---------------- */
static gboolean on_button_press(GtkWidget *widget, GdkEventButton *event, gpointer data) {
    if (event->button == GDK_BUTTON_PRIMARY) {
        start_x = end_x = (gint)event->x;
        start_y = end_y = (gint)event->y;
        selecting = TRUE;
        gtk_widget_queue_draw(widget);
    }
    return TRUE;
}

static gboolean on_motion_notify(GtkWidget *widget, GdkEventMotion *event, gpointer data) {
    mouse_x = (gint)event->x;
    mouse_y = (gint)event->y;
    mouse_inside = TRUE;

    if (selecting) {
        end_x = (gint)event->x;
        end_y = (gint)event->y;
    }
    gtk_widget_queue_draw(widget);
    return TRUE;
}

static gboolean on_leave_notify(GtkWidget *widget, GdkEventCrossing *event, gpointer data) {
    mouse_inside = FALSE;
    gtk_widget_queue_draw(widget);
    return TRUE;
}

/* ---------------- SELECTION MONITOR ---------------- */
static void selection_owner_changed(GtkClipboard *clipboard, GdkEvent *event, gpointer data) {
    // If ownership changes, our xclip processes are no longer needed
    if (primary_pid > 0) {
        kill(primary_pid, SIGTERM);
        waitpid(primary_pid, NULL, WNOHANG);
        primary_pid = 0;
    }
    if (clipboard_pid > 0) {
        kill(clipboard_pid, SIGTERM);
        waitpid(clipboard_pid, NULL, WNOHANG);
        clipboard_pid = 0;
    }
}

/* ---------------- OCR ---------------- */
static void do_ocr(void) {
    gint x = MIN(start_x, end_x);
    gint y = MIN(start_y, end_y);
    gint w = abs(end_x - start_x);
    gint h = abs(end_y - start_y);

    if (w <= 0 || h <= 0) {
        g_printerr("Invalid selection.\n");
        gtk_widget_destroy(overlay_window);
        gtk_main_quit();
        return;
    }

    GdkWindow *root_window = gdk_get_default_root_window();
    if (!root_window) {
        gtk_widget_destroy(overlay_window);
        gtk_main_quit();
        return;
    }

    GdkPixbuf *pixbuf = gdk_pixbuf_get_from_window(root_window, x, y, w, h);
    if (!pixbuf) {
        gtk_widget_destroy(overlay_window);
        gtk_main_quit();
        return;
    }

    gint width = gdk_pixbuf_get_width(pixbuf);
    gint height = gdk_pixbuf_get_height(pixbuf);
    gint rowstride = gdk_pixbuf_get_rowstride(pixbuf);
    gint channels = gdk_pixbuf_get_n_channels(pixbuf);
    guchar *pixels = gdk_pixbuf_get_pixels(pixbuf);

    PIX *pix_gray = pixCreate(width, height, 8);

    for (gint j = 0; j < height; j++) {
        for (gint i = 0; i < width; i++) {
            guchar *p = pixels + j * rowstride + i * channels;
            guchar r = p[0], g = p[1], b = p[2];
            guchar gray = (guchar)(0.3*r + 0.59*g + 0.11*b);
            pixSetPixel(pix_gray, i, j, gray);
        }
    }

    TessBaseAPI *api = TessBaseAPICreate();
    if (TessBaseAPIInit3(api, NULL, "eng") != 0) {
        g_printerr("Tesseract init failed.\n");
        pixDestroy(&pix_gray);
        g_object_unref(pixbuf);
        TessBaseAPIDelete(api);
        gtk_widget_destroy(overlay_window);
        gtk_main_quit();
        return;
    }

    TessBaseAPISetImage2(api, pix_gray);
    char *text = TessBaseAPIGetUTF8Text(api);

    if (text && strlen(text) > 0) {
        g_print("=== OCR RESULT ===\n%s\n", text);

        // Set GTK clipboards as backup
        GtkClipboard *clipboard = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
        gtk_clipboard_set_text(clipboard, text, -1);
        gtk_clipboard_store(clipboard);
        
        GtkClipboard *primary = gtk_clipboard_get(GDK_SELECTION_PRIMARY);
        gtk_clipboard_set_text(primary, text, -1);
        
        // Monitor selection changes
        g_signal_connect(primary, "owner-change", G_CALLBACK(selection_owner_changed), NULL);
        g_signal_connect(clipboard, "owner-change", G_CALLBACK(selection_owner_changed), NULL);
        
        // Process events
        while (gtk_events_pending())
            gtk_main_iteration();
        
        // Get the current DISPLAY
        const char *display = getenv("DISPLAY");
        if (!display) display = ":0";
        
        // Save text to temp file
        char tmpfile[256];
        snprintf(tmpfile, sizeof(tmpfile), "/tmp/ocrcap_%d.txt", getpid());
        
        FILE *f = fopen(tmpfile, "w");
        if (f) {
            fwrite(text, 1, strlen(text), f);
            fclose(f);
            
            // Launch xclip for PRIMARY (middle-click)
            primary_pid = fork();
            if (primary_pid == 0) {
                // Child process for PRIMARY
                setsid();
                freopen("/dev/null", "w", stdout);
                freopen("/dev/null", "w", stderr);
                
                char *args[] = {
                    "xclip", "-selection", "primary", "-i", tmpfile, NULL
                };
                execvp("xclip", args);
                exit(0);
            }
            
            // Launch xclip for CLIPBOARD (Ctrl+V)
            clipboard_pid = fork();
            if (clipboard_pid == 0) {
                // Child process for CLIPBOARD
                setsid();
                freopen("/dev/null", "w", stdout);
                freopen("/dev/null", "w", stderr);
                
                char *args[] = {
                    "xclip", "-selection", "clipboard", "-i", tmpfile, NULL
                };
                execvp("xclip", args);
                exit(0);
            }
            
            g_print("DEBUG: Started xclip for PRIMARY (PID %d) and CLIPBOARD (PID %d)\n", 
                    primary_pid, clipboard_pid);
        }
        
        g_print("\n✅ Text ready for pasting!\n");
        g_print("   • Ctrl+V: CLIPBOARD selection (xclip)\n");
        g_print("   • Middle-click: PRIMARY selection (xclip)\n");
        g_print("   • Window will close in 2 seconds\n\n");
        
    } else {
        g_print("No text detected.\n");
    }

    // Clean up
    if (text) TessDeleteText(text);
    TessBaseAPIEnd(api);
    TessBaseAPIDelete(api);
    pixDestroy(&pix_gray);
    g_object_unref(pixbuf);

    // Hide window and quit after delay
    gtk_widget_hide(overlay_window);
    g_timeout_add(2000, delayed_quit, NULL);
}

/* ---------------- RELEASE EVENT ---------------- */
static gboolean on_button_release(GtkWidget *widget, GdkEventButton *event, gpointer data) {
    if (event->button == GDK_BUTTON_PRIMARY && selecting) {
        end_x = (gint)event->x;
        end_y = (gint)event->y;
        selecting = FALSE;
        gtk_widget_queue_draw(widget);
        do_ocr();
    }
    return TRUE;
}

/* ---------------- CLEANUP ---------------- */
static void on_window_destroy(GtkWidget *widget, gpointer data) {
    if (primary_pid > 0) {
        kill(primary_pid, SIGTERM);
        waitpid(primary_pid, NULL, WNOHANG);
    }
    if (clipboard_pid > 0) {
        kill(clipboard_pid, SIGTERM);
        waitpid(clipboard_pid, NULL, WNOHANG);
    }
    gtk_main_quit();
}

/* ---------------- MAIN ---------------- */
int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    load_config();

    // Check xclip
    if (system("which xclip > /dev/null 2>&1") != 0) {
        g_print("ERROR: xclip not found. Install with: sudo apt install xclip\n");
        return 1;
    }

    overlay_window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    GdkScreen *screen = gtk_widget_get_screen(overlay_window);
    GdkVisual *visual = gdk_screen_get_rgba_visual(screen);
    if (visual) gtk_widget_set_visual(overlay_window, visual);

    gtk_widget_set_app_paintable(overlay_window, TRUE);
    gtk_window_set_decorated(GTK_WINDOW(overlay_window), FALSE);
    gtk_window_set_keep_above(GTK_WINDOW(overlay_window), TRUE);
    gtk_window_fullscreen(GTK_WINDOW(overlay_window));

    GtkWidget *drawing_area = gtk_drawing_area_new();
    gtk_container_add(GTK_CONTAINER(overlay_window), drawing_area);

    gtk_widget_add_events(drawing_area,
        GDK_BUTTON_PRESS_MASK |
        GDK_BUTTON_RELEASE_MASK |
        GDK_POINTER_MOTION_MASK |
        GDK_LEAVE_NOTIFY_MASK
    );

    g_signal_connect(drawing_area, "draw", G_CALLBACK(on_draw), NULL);
    g_signal_connect(drawing_area, "button-press-event", G_CALLBACK(on_button_press), NULL);
    g_signal_connect(drawing_area, "motion-notify-event", G_CALLBACK(on_motion_notify), NULL);
    g_signal_connect(drawing_area, "button-release-event", G_CALLBACK(on_button_release), NULL);
    g_signal_connect(drawing_area, "leave-notify-event", G_CALLBACK(on_leave_notify), NULL);
    g_signal_connect(overlay_window, "destroy", G_CALLBACK(on_window_destroy), NULL);

    gtk_widget_show_all(overlay_window);
    g_print("=== OCRCap ===\n");
    g_print("Select region for OCR\n\n");

    gtk_main();
    return 0;
}