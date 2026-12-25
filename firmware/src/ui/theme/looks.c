/* The looks (assets/themes/wheel/theme.xml <look>): which one the interface draws, chosen on the Q2
 * and shown at once, and Dark Mode. theme() is the built-in theme with the look's page over it, in
 * RAM; a theme with no looks (LOOK_N 0, Tether's) is itself and shows none of the rows. */
#include "ui/core/navigation.h"

void coverflow_home_layout(void); /* coverflow_home.c */

enum { DARK_OFF, DARK_ON, DARK_AUTO, DARK_N };
static theme_t shown __attribute__((section(".scratch")));
static struct {
    int id, dark;     /* IPOD LOOK and LOOKDARK in config.ini */
    int night;        /* Auto's hours now (night_hour) */
    widget_t *row[2]; /* Display's two labels, while its page is open */
} lk __attribute__((section(".scratch")));

static int dark_now(void) { return lk.dark == DARK_ON || (lk.dark == DARK_AUTO && lk.night); }

static void look_fill(void) {
    const look_t *L = &looks[lk.id];
    const look_page_t *p = &L->page[dark_now()];
    shown = tether_theme;
    shown.look = L, shown.page = p;
    shown.paper = p->paper, shown.ink = p->ink, shown.sel_ink = p->sel_ink;
    shown.sel_stops = p->sel, shown.bar_fill = p->bar, shown.bar_line = p->bar_line;
}
/* settings_read's, before anything is drawn */
void look_read(void) {
    if (!LOOK_N) return;
    lk.id = config_value("IPOD", "LOOK", LOOK_N, 0);
    lk.dark = config_value("IPOD", "LOOKDARK", DARK_N, DARK_OFF);
    lk.night = clock_night();
    look_fill();
}
const theme_t *look_theme(void) { return &shown; }

/* The look changed: images are tinted as they load, so all load again; Home may change between
 * split and list; every window draws again. */
static void look_show(void) {
    look_fill();
    image_manager_unload_all(image_manager());
    lcd_changed();
    st.np_art = 0; /* the cover's reflection is faded into the page: np_art_poll makes it again */
    coverflow_home_layout();
    widget_invalidate_force(window_manager(), (void *)0);
}
/* clock_show, each minute: Auto's hours */
void look_clock(int night) {
    if (!LOOK_N || night == lk.night) return;
    lk.night = night;
    if (lk.dark == DARK_AUTO) look_show();
}

static void row_texts(void) {
    static const char *const dark[] = { N_("Dark Mode: Off"), N_("Dark Mode: On"),
                                        N_("Dark Mode: Auto") };
    char t[96];
    tk_snprintf(t, sizeof t, tr("Theme: %s"), looks[lk.id].name);
    if (lk.row[0]) widget_set_text_utf8(lk.row[0], t);
    if (lk.row[1]) widget_set_text_utf8(lk.row[1], tr(dark[lk.dark]));
}
static int rows_gone(void *ctx, event_t *event) {
    lk.row[0] = lk.row[1] = (void *)0;
    return 0;
}
static int dark_click(void *ctx, event_t *event) {
    lk.dark = (lk.dark + 1) % DARK_N; /* Off, On, Auto, as Night Shift's */
    write_int_config(lk.dark, "IPOD", "LOOKDARK");
    row_texts();
    look_show();
    return 0;
}
static int look_open(void *ctx, event_t *event) {
    return display_open((void *)DISPLAY_LOOK, event);
}
/* Display's rows, at its list's end; how many */
int look_rows(widget_t *win, widget_t *view) {
    if (!LOOK_N) return 0;
    lk.row[0] = list_row_into(view, "system_display", look_open, (void *)0);
    lk.row[1] = list_row(view, "display_backlight", dark_click, (void *)0);
    widget_on(win, EVT_DESTROY, rows_gone, (void *)0);
    row_texts();
    return 2;
}
/* The picker (settings_pages.c ringnav_display), the shown look checked: a press shows and saves it */
static int look_pick(void *ctx, event_t *event) {
    lk.id = (int)(long)ctx;
    write_int_config(lk.id, "IPOD", "LOOK");
    row_texts();
    navigator_back();
    look_show();
    return 0;
}
void look_picker(widget_t *view) {
    for (int i = 0; i < LOOK_N; ++i)
        widget_set_text_utf8(
            list_row(view, i == lk.id ? "select" : "unselect", look_pick, (void *)(long)i),
            looks[i].name);
}
