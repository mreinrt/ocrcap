#include <gtk/gtk.h>
#include <gdk/gdk.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <tesseract/capi.h>
#include <leptonica/allheaders.h>
#include <string.h>
#include <glib.h>
#include <stdio.h>

static GtkWidget *overlay_window;
static gint start_x, start_y, end_x, end_y;
static gboolean selecting = FALSE;

// Draw selection rectangle
static gboolean on_draw(GtkWidget *widget, cairo_t *cr, gpointer data) {
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    if (selecting) {
        cairo_set_source_rgba(cr, 0.980, 0.380, 0.008, 0.3);
        gint x = MIN(start_x, end_x);
        gint y = MIN(start_y, end_y);
        gint w = abs(end_x - start_x);
        gint h = abs(end_y - start_y);
        cairo_rectangle(cr, x, y, w, h);
        cairo_fill(cr);
    }
    return FALSE;
}

// Mouse events
static gboolean on_button_press(GtkWidget *widget, GdkEventButton *event, gpointer data) {
    if (event->button == GDK_BUTTON_PRIMARY) {
        start_x = (gint)event->x;
        start_y = (gint)event->y;
        end_x = start_x;
        end_y = start_y;
        selecting = TRUE;
        gtk_widget_queue_draw(widget);
    }
    return TRUE;
}

static gboolean on_motion_notify(GtkWidget *widget, GdkEventMotion *event, gpointer data) {
    if (selecting) {
        end_x = (gint)event->x;
        end_y = (gint)event->y;
        gtk_widget_queue_draw(widget);
    }
    return TRUE;
}

// Function to copy text using xclip
static void copy_to_clipboard(const char *text) {
    FILE *pipe = popen("xclip -selection clipboard -i", "w");
    if (pipe) {
        fwrite(text, 1, strlen(text), pipe);
        pclose(pipe);
    }
    
    // Also try primary selection for middle-click
    pipe = popen("xclip -selection primary -i", "w");
    if (pipe) {
        fwrite(text, 1, strlen(text), pipe);
        pclose(pipe);
    }
}

// Function to quit after delay
static gboolean delayed_quit(gpointer data) {
    gtk_main_quit();
    return FALSE;
}

// OCR function
static void do_ocr() {
    gint x = MIN(start_x, end_x);
    gint y = MIN(start_y, end_y);
    gint w = abs(end_x - start_x);
    gint h = abs(end_y - start_y);

    g_print("Captured region: x=%d y=%d w=%d h=%d\n", x, y, w, h);
    if (w <= 0 || h <= 0) {
        g_printerr("Invalid selection size.\n");
        gtk_widget_destroy(overlay_window);
        gtk_main_quit();
        return;
    }

    GdkWindow *root_window = gdk_get_default_root_window();
    if (!root_window) {
        g_printerr("Failed to get root window.\n");
        gtk_widget_destroy(overlay_window);
        gtk_main_quit();
        return;
    }

    GdkPixbuf *pixbuf = gdk_pixbuf_get_from_window(root_window, x, y, w, h);
    if (!pixbuf) {
        g_printerr("Failed to capture screen region.\n");
        gtk_widget_destroy(overlay_window);
        gtk_main_quit();
        return;
    }

    gint width = gdk_pixbuf_get_width(pixbuf);
    gint height = gdk_pixbuf_get_height(pixbuf);
    gint rowstride = gdk_pixbuf_get_rowstride(pixbuf);
    guchar *pixels = gdk_pixbuf_get_pixels(pixbuf);

    PIX *pix_gray = pixCreate(width, height, 8);
    for (gint j = 0; j < height; j++) {
        for (gint i = 0; i < width; i++) {
            guchar r = pixels[j * rowstride + i * 3];
            guchar g = pixels[j * rowstride + i * 3 + 1];
            guchar b = pixels[j * rowstride + i * 3 + 2];
            guchar gray = (guchar)((r * 0.3) + (g * 0.59) + (b * 0.11));
            pixSetPixel(pix_gray, i, j, gray);
        }
    }

    TessBaseAPI *api = TessBaseAPICreate();
    if (TessBaseAPIInit3(api, NULL, "eng") != 0) {
        g_printerr("Could not initialize Tesseract.\n");
        pixDestroy(&pix_gray);
        g_object_unref(pixbuf);
        TessBaseAPIDelete(api);
        gtk_widget_destroy(overlay_window);
        gtk_main_quit();
        return;
    }

    TessBaseAPISetImage2(api, pix_gray);
    char *text = TessBaseAPIGetUTF8Text(api);

    g_print("=== OCR Output Start ===\n");
    if (text && strlen(text) > 0) {
        g_print("%s\n", text);
        
        // Copy using xclip directly
        copy_to_clipboard(text);
        
        // Also try GTK clipboard as backup
        GtkClipboard *clipboard = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
        gtk_clipboard_set_text(clipboard, text, -1);
        gtk_clipboard_store(clipboard);
        
        GtkClipboard *primary = gtk_clipboard_get(GDK_SELECTION_PRIMARY);
        gtk_clipboard_set_text(primary, text, -1);
        
        while (gtk_events_pending())
            gtk_main_iteration();
            
        g_usleep(100000); // 100ms delay
            
        g_print("✅ Text copied to clipboard (Ctrl+V ready)\n");
    } else {
        g_print("No text detected.\n");
    }
    g_print("=== OCR Output End ===\n");

    if (text)
        g_free(text);
    TessBaseAPIEnd(api);
    TessBaseAPIDelete(api);
    pixDestroy(&pix_gray);
    g_object_unref(pixbuf);

    // Hide window but keep app running briefly
    gtk_widget_hide(overlay_window);
    
    // Wait 300ms before quitting (should be plenty for clipboard)
    g_timeout_add(300, delayed_quit, NULL);
}

// Connect release to OCR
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

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);

    // Check if xclip is installed
    FILE *test = popen("which xclip", "r");
    if (!test) {
        g_print("Warning: xclip not found. Install with: sudo apt install xclip\n");
    } else {
        char path[256];
        if (fgets(path, sizeof(path), test) == NULL) {
            g_print("Warning: xclip not found. Install with: sudo apt install xclip\n");
        }
        pclose(test);
    }

    overlay_window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    GdkScreen *screen = gtk_widget_get_screen(overlay_window);
    GdkVisual *visual = gdk_screen_get_rgba_visual(screen);
    if (visual)
        gtk_widget_set_visual(overlay_window, visual);

    gtk_widget_set_app_paintable(overlay_window, TRUE);
    gtk_window_set_decorated(GTK_WINDOW(overlay_window), FALSE);
    gtk_window_set_keep_above(GTK_WINDOW(overlay_window), TRUE);
    gtk_window_fullscreen(GTK_WINDOW(overlay_window));

    GtkWidget *drawing_area = gtk_drawing_area_new();
    gtk_container_add(GTK_CONTAINER(overlay_window), drawing_area);

    g_signal_connect(drawing_area, "draw", G_CALLBACK(on_draw), NULL);
    g_signal_connect(drawing_area, "button-press-event", G_CALLBACK(on_button_press), NULL);
    g_signal_connect(drawing_area, "motion-notify-event", G_CALLBACK(on_motion_notify), NULL);
    g_signal_connect(drawing_area, "button-release-event", G_CALLBACK(on_button_release), NULL);

    gtk_widget_set_events(drawing_area,
        GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK);

    gtk_widget_show_all(overlay_window);
    
    g_print("=== Screen OCR Tool ===\n");
    g_print("Click and drag to select a region for OCR\n");
    g_print("The text will be copied to clipboard (Ctrl+V)\n\n");
    
    gtk_main();

    return 0;
}