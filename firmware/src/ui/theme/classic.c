/* The looks' own painting (looks.c): the page's paper under every colour the interface draws, the
 * glyph images on it, the title bar, the lines between rows and Now Playing's progress. The paper's
 * flip follows Q2 Pod's Light Mode (DiamondBond/q2-pod, GPL-3.0). Without a look all draws as
 * before. */
#include "ui/core/navigation.h"

#define PAPER_SPREAD 16 /* a colour whose channels are this close is neutral, and flips */
#define PAPER_CHROMA 40 /* an image with a pixel of more colour keeps its own */
#define PAPER_GLYPH 0xa0 /* a darker pixel is a plate, not a glyph */
#define PAPER_SURFACE 4  /* an image a PAPER_SURFACE-th plate keeps its white glyph */
#define PREMULTI 16      /* bitmap_t's flags @0xc: premultiplied alpha */

#define BAR_TITLE_PX 17
#define BAR_ICON_X 56  /* the play state's left edge, clear of the glass's corner */
#define BAR_BATT_END 319 /* the battery's right edge, as far in on the other side */
#define BATT_W 26
#define BATT_H 13
#define BAR_TITLE_W 200
#define HOME_TITLE "Q2" /* Home's, until the project has its name */

static int raw_ink, dark_page;

/* The window about to paint: Cover Flow, the lock screen and the visualizer keep their black */
void paper_window(widget_t *win) {
    const char *name = win ? widget_get_prop_str(win, "name", "") : "";
    dark_page = !tk_strcmp(name, "coverflow_page") || !tk_strcmp(name, "saverscreen_page");
}
int list_text_x(void) { return geom_val(V_TEXT_X); }
int paper_on(void) { return theme()->paper && !dark_page; }

static int neutral(unsigned c) {
    unsigned hi = 0, lo = 255;
    for (int s = 0; s < 24; s += 8) {
        unsigned v = c >> s & 255;
        hi = v > hi ? v : hi;
        lo = v < lo ? v : lo;
    }
    return hi - lo <= PAPER_SPREAD;
}
/* v from paper (0) to ink (255) */
static unsigned flip_v(unsigned v, unsigned paper, unsigned ink) {
    return (unsigned)((int)paper + (int)v * ((int)ink - (int)paper) / 255);
}
/* c, a color_t (red low), between the paper and the ink where it is neutral; its alpha as it is */
static unsigned flip(unsigned c) {
    if (!(c >> 24) || !neutral(c)) return c;
    const theme_t *T = theme();
    const stops_t *sel = &T->sel_stops;
    unsigned rgb = RGBA(c & 0xffffffu) & 0xffffffu; /* the selection's own (theme.py) are final */
    if (sel->n && (rgb == sel->rgb[sel->n - 1] || rgb == T->sel_ink)) return c;
    unsigned out = c & 0xff000000u;
    for (int s = 0; s < 24; s += 8)
        out |= flip_v(c >> s & 255, T->paper >> (16 - s) & 255, T->ink >> (16 - s) & 255) << s;
    return out;
}
unsigned ui_ink(unsigned c) { return raw_ink || !paper_on() ? c : flip(c); }
/* ... text's: the selection's own in the selected row */
unsigned ui_text(unsigned c) {
    if (raw_ink || !paper_on()) return c;
    if (theme()->sel_stops.n && neutral(c) && painting_in(st.sel_widget))
        return (c & 0xff000000u) | (RGBA(theme()->sel_ink) & 0xffffffu);
    return flip(c);
}
unsigned ui_ink_raw(unsigned raw) {
    unsigned old = (unsigned)raw_ink;
    raw_ink = (int)raw;
    return old;
}

/* A theme image as the image manager takes it: one with no colour that is mostly glyph (a mark, a
 * chevron) flips as the colours do; at says where each channel is (BITMAP_RGBA_AT). */
void paper_image(const char *name, void *bitmap, const unsigned char *at) {
    static const char *const keep[] = { FLAT_ART "pane_", "scrsaver", "play_defaultcover",
                                        "list_song", "list_folder" };
    if (!theme()->paper) return;
    for (unsigned i = 0; i < sizeof keep / sizeof *keep; ++i)
        if (tk_str_start_with(name, keep[i])) return;
    unsigned char *px = bitmap_lock_buffer_for_write(bitmap);
    if (!px) return;
    unsigned paper = theme()->paper, ink = theme()->ink;
    int w = I(bitmap, 0), h = I(bitmap, 4), stride = bitmap_get_line_length(bitmap);
    int premul = *(unsigned short *)((char *)bitmap + 0xc) & PREMULTI, solid = 0, hue = 0;
    for (int y = 0; !hue && y < h; ++y)
        for (unsigned char *p = px + y * stride, *end = p + 4 * w; p < end; p += 4) {
            int a = p[at[3]], hi = 0, lo = 255;
            if (a < 128) continue;
            for (int c = 0; c < 3; ++c) {
                int v = premul ? p[at[c]] * 255 / a : p[at[c]];
                hi = v > hi ? v : hi;
                lo = v < lo ? v : lo;
            }
            hue |= hi - lo > PAPER_CHROMA;
            solid += (hi + lo) / 2 < PAPER_GLYPH;
        }
    if (!hue && solid * PAPER_SURFACE < w * h)
        for (int y = 0; y < h; ++y)
            for (unsigned char *p = px + y * stride, *end = p + 4 * w; p < end; p += 4)
                for (int c = 0, a = p[at[3]]; c < 3 && a; ++c) {
                    unsigned pc = paper >> (16 - 8 * c) & 255, ic = ink >> (16 - 8 * c) & 255,
                             v = premul ? p[at[c]] * 255u / (unsigned)a : p[at[c]];
                    v = flip_v(v > 255 ? 255 : v, pc, ic);
                    p[at[c]] = (unsigned char)(premul ? v * (unsigned)a / 255 : v);
                }
    bitmap_unlock_buffer(bitmap);
}

/* The title bar's words: Home by the look's name, the Library by Home's, else the page's own */
static unsigned bar_words(widget_t *page, unsigned *s, unsigned cap) {
    widget_t *label = 0;
    const char *name = page ? widget_get_prop_str(page, "name", "") : "", *t;
    if (!page) return s[0] = 0;
    if (home_menu(page))
        t = home_in_settings() ? tr("Settings") : HOME_TITLE;
    else if (!tk_strcmp(name, "localmusic_page"))
        t = tr("Library");
    else
        t = bar_title_of(page, &label);
    if (t) return wide_text(s, cap, t);
    const unsigned *l = label ? widget_get_text(label) : (void *)0;
    unsigned n = 0;
    while (l && l[n] && n < cap - 1) s[n] = l[n], ++n;
    s[n] = 0;
    return n;
}
/* What the bar shows, as a key: the title, the play state */
unsigned classic_bar_key(widget_t *page) {
    unsigned s[96], n = bar_words(page, s, 96);
    return hash_bytes(FNV_SEED, (const void *)s, 4 * n) ^ (unsigned)mclGetPlayStatus() << 28;
}

/* The play state from x, its middle row cy: a triangle while playing, two bars while paused */
static void state_mark(canvas_t *canvas, int x, int cy, int status) {
    const look_page_t *p = theme()->page; /* a glossy bar's in the selection's colour */
    unsigned blue = RGBA(p->gloss ? p->sel.rgb[p->light ? p->sel.n - 1 : 0] : p->bar_ink);
    if (status == 3) {
        bar_rect(canvas, blue, x + 1, cy - 5, 3, 11);
        bar_rect(canvas, blue, x + 7, cy - 5, 3, 11);
    } else
        for (int i = -5; i <= 5; ++i) bar_rect(canvas, blue, x + 1, cy + i, 11 - 2 * (i < 0 ? -i : i), 1);
}
#define GREEN(c) (((c) >> 8 & 255) > ((c) >> 16 & 255) + 40 && ((c) >> 8 & 255) > ((c) & 255) + 40)
/* The battery ending at end, red when low (an lcd look's filter makes that a shade): a look's green
 * one a glossy cell in a grey case, another a line round its level */
static void battery(canvas_t *canvas, int end, int cy) {
    static const stops_t green = { 4, { 0, 30, 60, 100 }, { 0xc9efb0, 0x9ddc79, 0x5bc236, 0x4da32e } },
                         red = { 2, { 0, 100 }, { 0xf08a80, 0xd9402e } },
                         empty = { 2, { 0, 100 }, { 0xaeb3bb, 0xe4e7eb } };
    unsigned key = bar_battery_key(), level = key >> 3;
    rect_t r = { end - BATT_W - 2, cy - BATT_H / 2, BATT_W, BATT_H };
    int in = BATT_W - 2, lit = in * (int)(level > 100 ? 100 : level) / 100;
    const theme_t *T = theme();
    unsigned c = T->page->battery, line = RGBA(GREEN(c) ? 0x6e747c : c);
    bar_rect(canvas, line, r.x, r.y, r.w, r.h);
    bar_rect(canvas, line, r.x + r.w, r.y + 4, 2, r.h - 8);
    if (!GREEN(c)) {
        paint_stops(canvas, r.x + 1, r.y + 1, in, r.h - 2, &T->bar_fill);
        lit = (in - 2) * (int)(level > 100 ? 100 : level) / 100;
        bar_rect(canvas, key & 1 && !T->look->lcd ? RGBA(0xd9402e) : line, r.x + 2, r.y + 2,
                 lit < 2 ? 2 : lit, r.h - 4);
        return;
    }
    paint_stops(canvas, r.x + 1, r.y + 1, in, r.h - 2, &empty);
    if (lit < 2) lit = 2;
    paint_stops(canvas, r.x + 1, r.y + 1, lit, r.h - 2, key & 1 ? &red : &green);
}

/* The whole bar over page: the gloss, its last row, the state, the title centred and the battery */
void classic_bar(canvas_t *canvas, widget_t *page, int w, int h) {
    const theme_t *T = theme();
    unsigned raw = ui_ink_raw(1), s[96], n = bar_words(page, s, 96);
    int status = mclGetPlayStatus(), cy = h / 2;
    paint_stops(canvas, 0, 0, w, h - 1, &T->bar_fill);
    bar_rect(canvas, RGBA(T->bar_line), 0, h - 1, w, 1);
    if (queue_loaded()) state_mark(canvas, BAR_ICON_X, cy, status);
    battery(canvas, BAR_BATT_END, cy);
    canvas_set_font(canvas, "bold", BAR_TITLE_PX);
    while (n > 1 && canvas_measure_text(canvas, s, n) > BAR_TITLE_W) s[--n - 1] = 0x2026;
    s[n] = 0;
    int r[4] = { (w - BAR_TITLE_W) / 2 - 10, 0, BAR_TITLE_W + 20, h }; /* rect_t */
    if (n) final_text(canvas, "bold", s, r, BAR_TITLE_PX, 0xff000000u | T->page->bar_ink);
    ui_ink_raw(raw);
}

/* A row's `>` in rgb, over the grey one: 7 x 12 round cx, cy, a 2 px stroke */
void classic_chevron(canvas_t *canvas, int cx, int cy, unsigned rgb) {
    unsigned raw = ui_ink_raw(1), fill = (unsigned)I(P(canvas, CANVAS_LCD), LCD_FILL_COLOR),
             c = RGBA(rgb), edge = (c & 0xffffffu) | 0x90000000u;
    for (int i = -6; i < 6; ++i) {
        int x = cx - 4 + (i < 0 ? i + 6 : 5 - i); /* the stroke's left end */
        bar_rect(canvas, edge, x, cy + i, 1, 1);
        bar_rect(canvas, c, x + 1, cy + i, 1, 1);
        bar_rect(canvas, edge, x + 2, cy + i, 1, 1);
    }
    ui_ink_raw(raw);
    stock_canvas_set_fill_color(canvas, fill);
}

/* After a list's rows: the look's line under each but the selected one, and a list Home's `>`s */
void classic_rows(widget_t *w, canvas_t *canvas) {
    const theme_t *T = theme();
    rect_t old;
    if (!T->page || !kind(w) || !P(canvas, CANVAS_LCD)) return;
    int home = T->look->home_list && home_menu(window_of(w));
    if ((!T->page->divider && !home) || !load_rows(&g_menu, w) || g_menu.kind == 4 ||
        !clip_surface(canvas, &g_menu, &old))
        return;
    unsigned raw = ui_ink_raw(1), fill = (unsigned)I(P(canvas, CANVAS_LCD), LCD_FILL_COLOR);
    for (int i = 0; i < g_menu.n; ++i) {
        rect_t r = bounds(&g_menu, i);
        widget_t *row = home ? P(g_menu.at[i], W_PARENT) : g_menu.at[i];
        if (2 * r.w < I(w, W_W)) continue; /* a grid's tile */
        if (T->page->divider && row != st.sel_widget && /* not under the last whole row's `v` */
            (home || I(canvas, CANVAS_Y) + r.y + r.h <= BAR_ROWS + geom_val(V_LIST_END)))
            bar_rect(canvas, RGBA(T->page->divider), 0, r.y + r.h - 1, I(w, W_W), 1);
        if (home)
            classic_chevron(canvas, 375 - FLAT_CHEVRON_END, r.y + r.h / 2,
                            row == st.sel_widget ? T->sel_ink : mix(T->paper, T->ink, 2, 5));
    }
    ui_ink_raw(raw);
    stock_canvas_set_fill_color(canvas, fill);
    canvas_set_clip_rect(canvas, &old);
}

#define PROGRESS_H 10
#define PROGRESS_IN 6 /* its ends in from stock's line's, clear of the glass's lower corners */
/* Now Playing's progress over stock's line: a ruled track, the played part in the look's colour */
static void progress(widget_t *w, canvas_t *canvas) {
    static const stops_t groove = { 4, { 0, 40, 60, 100 },
                                    { 0xc9ced5, 0xe6e9ed, 0xf3f4f6, 0xe2e5ea } };
    const theme_t *T = theme();
    const look_page_t *p = T->page;
    int max = widget_get_prop_int(w, "max", 0), at = widget_get_prop_int(w, "value", 0);
    int x = PROGRESS_IN, ww = I(w, W_W) - 2 * x, y = (I(w, W_H) - PROGRESS_H) / 2;
    int lit = max > 0 ? (at < 0 ? 0 : at > max ? max : at) * (ww - 2) / max : 0;
    bar_rect(canvas, RGBA(T->paper), 0, y, I(w, W_W), PROGRESS_H); /* stock's own line's ends */
    bar_rect(canvas, RGBA(T->look->lcd ? T->ink : mix(T->paper, T->ink, 2, 5)), x, y, ww, PROGRESS_H);
    if (p->gloss && p->light)
        paint_stops(canvas, x + 1, y + 1, ww - 2, PROGRESS_H - 2, &groove);
    else
        bar_rect(canvas, RGBA(p->track), x + 1, y + 1, ww - 2, PROGRESS_H - 2);
    if (lit) paint_stops(canvas, x + 1, y + 1, lit, PROGRESS_H - 2, &p->progress);
}
void classic_paint(widget_t *w, canvas_t *canvas) {
    if (!w || !theme()->sel_stops.n || !P(canvas, CANVAS_LCD)) return;
    if (w == st.np_slider) {
        unsigned raw = ui_ink_raw(1), fill = (unsigned)I(P(canvas, CANVAS_LCD), LCD_FILL_COLOR);
        progress(w, canvas);
        ui_ink_raw(raw);
        stock_canvas_set_fill_color(canvas, fill);
        return;
    }
    if (!painting_in(st.sel_widget) || tk_strcmp(widget_get_type(w), "image")) return;
    const char *image = widget_get_prop_str(w, "image", "");
    if (!tk_strcmp(image, "select")) { /* the chosen one's ring and dot, on the selection */
        unsigned raw = ui_ink_raw(1), fill = (unsigned)I(P(canvas, CANVAS_LCD), LCD_FILL_COLOR);
        const stops_t *s = &theme()->sel_stops;
        for (int i = 0; i < 3; ++i) {
            int d = i ? i == 1 ? 22 : 12 : 26;
            rect_t c = { (I(w, W_W) - d) / 2, (I(w, W_H) - d) / 2, d, d };
            round_fill(canvas, &c, i == 1 ? s->rgb[s->n / 2] : theme()->sel_ink, d / 2);
        }
        ui_ink_raw(raw);
        stock_canvas_set_fill_color(canvas, fill);
    } else if (!tk_strcmp(image, "list_into"))
        classic_chevron(canvas, I(w, W_W) / 2, I(w, W_H) / 2, theme()->sel_ink);
}

/***************************************************************************************************
 * Now Playing's reflection
 **************************************************************************************************/

#define REFLECT_H 28
#define REFLECT_A 96 /* the first row's opacity of 256, falling to none */
/* The cover's last rows upside down, faded into the paper; w 0: none. y: its top in the cover */
static struct {
    void *frame;
    int side, w, y;
} rf __attribute__((section(".scratch")));

/* From np_art_load, once a cover: file as the cover's image shows it, whole and centred */
void reflection_load(const char *file) {
    static const unsigned char at[4][4] = BITMAP_RGBA_AT;
    int side = st.np_cover ? I(st.np_cover, W_W) : 0;
    rf.w = 0;
    if (!geom_val(V_NP_REFLECT) || !theme()->look || !theme()->look->reflect || side <= 0 || !file || !*file) return;
    if (rf.frame && rf.side != side) bitmap_destroy(rf.frame), rf.frame = (void *)0;
    if (!rf.frame) rf.frame = opaque_frame(side, REFLECT_H, 1), rf.side = side;
    unsigned bitmap[64]; /* bitmap_t */
    memset(bitmap, 0, sizeof bitmap);
    if (!rf.frame || widget_load_image(st.np_cover, file, bitmap)) return;
    unsigned w = bitmap[0], h = bitmap[1], format = ((unsigned short *)bitmap)[7] - 1u;
    if (format < 4 && w && h && w <= 4096 && h <= 4096) {
        unsigned big = w > h ? w : h;
        int dw = (int)((unsigned)side * w / big), dh = (int)((unsigned)side * h / big);
        unsigned rows = dh > 0 ? h * REFLECT_H / (unsigned)dh : 0;
        const unsigned char *data =
            dw > 0 && rows && rows <= h ? bitmap_lock_buffer_for_read(bitmap) : 0;
        unsigned *d = data ? (unsigned *)bitmap_lock_buffer_for_write(rf.frame) : 0;
        if (d) {
            int pitch = (int)(bitmap_get_line_length(rf.frame) / 4);
            unsigned stride = bitmap_get_line_length(bitmap), paper = RGBA(theme()->paper);
            box_filter(data + (h - rows) * stride, stride, at[format], w, rows, d, pitch, dw,
                       REFLECT_H);
            for (int y = 0; y < REFLECT_H / 2; ++y)
                for (int x = 0; x < dw; ++x) {
                    unsigned *a = d + y * pitch + x, *b = d + (REFLECT_H - 1 - y) * pitch + x,
                             t = *a;
                    *a = *b, *b = t;
                }
            for (int y = 0; y < REFLECT_H; ++y) {
                unsigned k = (unsigned)(REFLECT_A * (REFLECT_H - y) / REFLECT_H);
                for (int x = 0; x < dw; ++x) {
                    unsigned c = d[y * pitch + x], out = 0xff000000u;
                    for (int s = 0; s < 24; s += 8)
                        out |= ((c >> s & 255) * k + (paper >> s & 255) * (256 - k)) >> 8 << s;
                    d[y * pitch + x] = out;
                }
            }
            bitmap_unlock_buffer(rf.frame);
            rf.w = dw, rf.y = (side + dh) / 2;
        }
        if (data) bitmap_unlock_buffer(bitmap);
    }
    widget_unload_image(st.np_cover, bitmap);
    widget_t *page = P(st.np_cover, W_PARENT);
    if (page) widget_invalidate_force(page, (void *)0); /* it is outside the cover's own box */
}
void reflection_paint(widget_t *cover, canvas_t *canvas) {
    if (!rf.w || !rf.frame) return;
    int src[4] = { 0, 0, rf.w, REFLECT_H },
        dst[4] = { (I(cover, W_W) - rf.w) / 2, rf.y + 1, rf.w, REFLECT_H }; /* rect_t */
    canvas_draw_image(canvas, rf.frame, src, dst);
}
