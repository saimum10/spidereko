/* ADVANCE: the spider's web.
 * A web is a PATH the spider walks along while it spins thread behind it:
 *   - an orb web (13 radial threads, the frame between them, anchor threads and a sagging spiral - the same
 *     design as the silk of "spiderekoadvance"; the spider still weaves it the same way: spokes and frame
 *     first, then the spiral from the outside in), or
 *   - the text from the settings, written with thread (outlines of the letters, drawn with cairo).
 * Nothing here talks to X: web_build() makes the path, web_point() says where the spider is after walking
 * a given distance, web_paint() draws the thread that has been spun so far.
 *
 * Meaning of WPt.draw (the thread spun while walking TO that point):
 *   0 walk only (over thread that is already there)   1 frame thread (radials, rim)   2 faint guide thread (text)
 *   3 spiral / hub thread (thinner)                   4 anchor thread that ends in a small ring */
#define _GNU_SOURCE
#include <pango/pangocairo.h>     /* before spidereko.h: <complex.h> defines a macro called I */
#include "spidereko.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ UTF-8 */
int utf8_next(const char **pp)
{
    const unsigned char *p = (const unsigned char *)*pp;
    int cp, n;
    if (!*p) return 0;
    if (*p < 0x80) { cp = *p; n = 1; }
    else if ((*p & 0xE0) == 0xC0) { cp = *p & 0x1F; n = 2; }
    else if ((*p & 0xF0) == 0xE0) { cp = *p & 0x0F; n = 3; }
    else if ((*p & 0xF8) == 0xF0) { cp = *p & 0x07; n = 4; }
    else return -1;
    for (int i = 1; i < n; i++) {
        if ((p[i] & 0xC0) != 0x80) return -1;          /* also stops at the terminating 0: no read past the end */
        cp = (cp << 6) | (p[i] & 0x3F);
    }
    if ((n == 2 && cp < 0x80) || (n == 3 && cp < 0x800) || (n == 4 && cp < 0x10000) || cp > 0x10FFFF ||
        (cp >= 0xD800 && cp <= 0xDFFF))
        return -1;                                      /* overlong forms, surrogates, out of range */
    *pp += n;
    return cp;
}

int utf8_chars(const char *s)
{
    int n = 0;
    while (utf8_next(&s) > 0) n++;
    return n;
}

int text_valid(const char *s)
{
    if (!s || strlen(s) >= WEBTEXT_BYTES) return 0;
    int n = 0;
    for (;;) {
        int cp = utf8_next(&s);
        if (cp == 0) return 1;
        if (cp < 0x20 || (cp >= 0x7f && cp < 0xa0) || cp == 0x2028 || cp == 0x2029) return 0;   /* controls, line breaks */
        if (cp < 0) return 0;
        if (++n > WEBTEXT_CHARS) return 0;
    }
}

/* ------------------------------------------------------------------ shaped text (Pango)
 * Bengali (and every other complex script) needs SHAPING: vowel signs (kar) move before or around the consonant,
 * consonants join into conjuncts (juktakkhor), reph and ya-phala change shape. cairo's own text API cannot do that,
 * so everything that shows text goes through Pango (HarfBuzz inside). Pango also picks, per character, a font that
 * really has it (Noto Sans Bengali, Lohit, Nirmala, ... whatever is installed), so no font name is hard-coded. */
static PangoLayout *shaped_layout(cairo_t *cr, const char *s, double size, int bold)
{
    PangoLayout *l = pango_cairo_create_layout(cr);
    PangoFontDescription *fd = pango_font_description_new();
    pango_font_description_set_family(fd, "sans-serif");
    pango_font_description_set_weight(fd, bold ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL);
    pango_font_description_set_absolute_size(fd, size * PANGO_SCALE);        /* pixels, like cairo_set_font_size */
    pango_layout_set_font_description(l, fd);
    pango_font_description_free(fd);
    pango_layout_set_text(l, s, -1);
    return l;
}

double text_width(cairo_t *cr, const char *s, double size, int bold)
{
    PangoLayout *l = shaped_layout(cr, s, size, bold);
    PangoRectangle r;
    pango_layout_get_extents(l, NULL, &r);                                   /* logical extents: includes spaces */
    g_object_unref(l);
    return (double)r.width / PANGO_SCALE;
}

void text_show(cairo_t *cr, const char *s, double size, int bold)           /* baseline starts at the current point */
{
    PangoLayout *l = shaped_layout(cr, s, size, bold);
    cairo_rel_move_to(cr, 0, -(double)pango_layout_get_baseline(l) / PANGO_SCALE);
    pango_cairo_show_layout(cr, l);
    g_object_unref(l);
}


/* ------------------------------------------------------------------ path building */
#define WEB_MAX_POINTS 60000

static void wadd(Web *w, double x, double y, int draw)
{
    if (w->n >= WEB_MAX_POINTS) return;
    if (w->n >= w->cap) {
        int cap = w->cap ? w->cap * 2 : 1024;
        WPt *p = realloc(w->pt, (size_t)cap * sizeof *p);
        if (!p) return;
        w->pt = p;
        w->cap = cap;
    }
    w->pt[w->n++] = (WPt){x, y, draw};
}

static void waddz(Web *w, cplx z, int draw) { wadd(w, creal(z), cimag(z), draw); }

void web_free(Web *w)
{
    free(w->pt);
    free(w->cum);
    free(w->sw);
    memset(w, 0, sizeof *w);
}

/* The orb web, drawn like the silk of spiderekoadvance: the same 13 uneven radials, the outer polygon, an anchor
 * thread (with a little ring at its end) after every third radial, a spiral that sags a little between the radials,
 * and two rings at the hub. Only the ORDER of the work is the old one: the spider walks out along a spoke, across
 * the frame, back along the next spoke ... and only then spins the spiral from the outside in. */
#define ORB_NR       13                              /* radial threads */
#define ORB_RADIUS   12.0                            /* body units */
#define SAG_STEPS    4                               /* straight pieces per sagging thread of the spiral */
#define RING_STEPS   24                              /* ... and per ring around the hub */

static double rnd(unsigned *st)
{
    *st = *st * 1664525u + 1013904223u;
    return ((*st >> 8) & 0xffff) / 65535.0;
}

static cplx polar(double r, double a) { return r * (cos(a) + I * sin(a)); }

static void orb_anchor(Web *w, cplx tip, cplx end)   /* spin an anchor thread out from a rim point, walk back */
{
    waddz(w, end, 4);
    waddz(w, tip, 0);
}

static void orb_ring(Web *w, cplx o, double r, double a0, int draw)
{
    for (int k = 0; k <= RING_STEPS; k++) waddz(w, o + polar(r, a0 + 2 * M_PI * k / RING_STEPS), k ? draw : 0);
}

static void build_orb(Web *w, cplx o, double u)
{
    enum { NR = ORB_NR };
    double R = ORB_RADIUS * u, ang[NR], len[NR];
    cplx tip[NR], aend[NR] = {0};
    unsigned st = 20240611u;                         /* the same fixed shape as in spiderekoadvance */
    for (int i = 0; i < NR; i++) {
        ang[i] = 2 * M_PI * (i + (rnd(&st) - 0.5) * 0.35) / NR + 0.3;
        len[i] = R * (0.86 + 0.14 * rnd(&st));
        tip[i] = o + polar(len[i], ang[i]);
    }
    for (int i = 0; i < NR; i += 3) aend[i] = tip[i] + polar((2.1 + 0.6 * rnd(&st)) * u, ang[i]);

    waddz(w, o, 0);
    /* round 1: spoke out, one frame thread, next spoke back to the hub (anchor threads on the way) */
    for (int i = 0; i < NR; i += 2) {
        waddz(w, tip[i], 1);
        if (i % 3 == 0) orb_anchor(w, tip[i], aend[i]);
        if (i + 1 < NR) {
            waddz(w, tip[i + 1], 1);
            if ((i + 1) % 3 == 0) orb_anchor(w, tip[i + 1], aend[i + 1]);
            waddz(w, o, 1);
        } else {                                     /* the last, odd radial: close the rim, walk home on spoke 0 */
            waddz(w, tip[0], 1);
            waddz(w, o, 0);
        }
    }
    /* round 2: the frame threads between the pairs, walking the spokes that are already there */
    for (int i = 1; i + 1 < NR; i += 2) {
        waddz(w, tip[i], 0);
        waddz(w, tip[i + 1], 1);
        waddz(w, o, 0);
    }

    /* the spiral, from the outside in. Its points are the ones of spiderekoadvance (which grows it from the
     * hub outwards): t = 0 is nearest the hub, radial t % NR, the radius grows by 1.25 body units per turn. */
    enum { MAXSP = 160 };
    cplx sp[MAXSP];
    double r0 = 2.6 * u, dr = 1.25 * u, rmax = R * 0.92;
    int nsp = 0;
    for (int t = 0; nsp < MAXSP; t++) {
        double r = r0 + t * dr / NR;
        if (r > rmax) break;
        int j = t % NR;
        sp[nsp++] = o + polar(fmin(r, len[j] * 0.94), ang[j]);
    }
    if (nsp > 1) {
        waddz(w, sp[nsp - 1], 0);                    /* walk out along its spoke */
        for (int t = nsp - 1; t > 0; t--) {
            cplx prev = sp[t - 1], p = sp[t];        /* a thread between two radials sags a little towards the hub */
            cplx mid = (prev + p) / 2, ctrl = o + (mid - o) * 0.93;
            cplx c1 = prev + (ctrl - prev) * (2.0 / 3.0), c2 = p + (ctrl - p) * (2.0 / 3.0);
            for (int k = 1; k <= SAG_STEPS; k++) {   /* walked from p back to prev */
                double s = 1.0 - (double)k / SAG_STEPS, q = 1.0 - s;
                waddz(w, q * q * q * prev + 3 * q * q * s * c1 + 3 * q * s * s * c2 + s * s * s * p, 3);
            }
        }
    }
    orb_ring(w, o, 2.1 * u, ang[0], 3);              /* the hub: two small rings, then home */
    orb_ring(w, o, 1.4 * u, ang[0], 3);
    waddz(w, o, 0);
}

/* The text as thread: letter outlines. Returns 0 when nothing could be drawn (empty text, no glyphs). */
static int build_text(Web *w, cplx o, double su, double tu, const char *text, double max_w, int below)
{
    cairo_surface_t *sf = cairo_image_surface_create(CAIRO_FORMAT_A8, 8, 8);
    cairo_t *cr = cairo_create(sf);
    cairo_set_tolerance(cr, 0.25);                   /* glyphs are laid out at size 100, then scaled down */
    /* the whole string is ONE shaped layout (so Bengali conjuncts and vowel signs come out right); a little extra
     * space between letters keeps the thread outlines apart, no hinting so the outline is exact at any size */
    PangoLayout *lay = pango_cairo_create_layout(cr);
    PangoFontDescription *fd = pango_font_description_new();
    pango_font_description_set_family(fd, "sans-serif");
    pango_font_description_set_weight(fd, PANGO_WEIGHT_BOLD);
    pango_font_description_set_absolute_size(fd, 100 * PANGO_SCALE);
    pango_layout_set_font_description(lay, fd);
    pango_font_description_free(fd);
    pango_layout_set_text(lay, text, -1);
    PangoAttrList *al = pango_attr_list_new();
    pango_attr_list_insert(al, pango_attr_letter_spacing_new(5 * PANGO_SCALE));
    pango_layout_set_attributes(lay, al);
    pango_attr_list_unref(al);
    cairo_font_options_t *fo = cairo_font_options_create();
    cairo_font_options_set_hint_style(fo, CAIRO_HINT_STYLE_NONE);
    cairo_font_options_set_hint_metrics(fo, CAIRO_HINT_METRICS_OFF);
    pango_cairo_context_set_font_options(pango_layout_get_context(lay), fo);
    cairo_font_options_destroy(fo);
    pango_layout_context_changed(lay);
    cairo_move_to(cr, 0, -(double)pango_layout_get_baseline(lay) / PANGO_SCALE);   /* baseline at y = 0 */
    pango_cairo_layout_path(cr, lay);
    g_object_unref(lay);
    double ex0, ey0, ex1, ey1;
    cairo_path_extents(cr, &ex0, &ey0, &ex1, &ey1);
    if (!(ex1 > ex0) || !(ey1 > ey0)) {
        cairo_destroy(cr);
        cairo_surface_destroy(sf);
        return 0;
    }
    double s = 8.0 * tu / 100.0;                     /* letter size: 8 body units of the TEXT scale (own setting) */
    if ((ex1 - ex0) * s > max_w) s = max_w / (ex1 - ex0);
    double tx = creal(o) - (ex0 + ex1) / 2 * s;
    double ty = below ? cimag(o) + 8.0 * su - ey0 * s : cimag(o) - 8.0 * su - ey1 * s;
    double ax = creal(o), ay = below ? cimag(o) + 8.0 * su : cimag(o) - 8.0 * su;   /* where the hanging thread is fixed */

    waddz(w, o, 0);
    wadd(w, ax, ay, 1);                              /* climb up (or down) to the text, spinning the hanging thread */
    cairo_path_t *path = cairo_copy_path_flat(cr);
    double fx = 0, fy = 0;
    for (int i = 0; i < path->num_data; i += path->data[i].header.length) {
        cairo_path_data_t *d = &path->data[i];
        switch (d->header.type) {
        case CAIRO_PATH_MOVE_TO:
            fx = d[1].point.x * s + tx;
            fy = d[1].point.y * s + ty;
            wadd(w, fx, fy, 2);                      /* a faint guide thread to the next letter */
            break;
        case CAIRO_PATH_LINE_TO:
            wadd(w, d[1].point.x * s + tx, d[1].point.y * s + ty, 1);
            break;
        case CAIRO_PATH_CLOSE_PATH:
            wadd(w, fx, fy, 1);
            break;
        default:
            break;
        }
    }
    cairo_path_destroy(path);
    cairo_destroy(cr);
    cairo_surface_destroy(sf);
    wadd(w, ax, ay, 2);                              /* back to the hanging thread, and down it to the resting place */
    waddz(w, o, 0);
    return w->n > 4;
}

static void finish(Web *w, cplx o, double su)
{
    w->cum = malloc((size_t)(w->n ? w->n : 1) * sizeof *w->cum);
    if (!w->cum) { w->n = 0; return; }
    double x0 = creal(o) - 10 * su, x1 = creal(o) + 10 * su, y0 = cimag(o) - 10 * su, y1 = cimag(o) + 10 * su;
    w->cum[0] = 0;
    for (int i = 0; i < w->n; i++) {
        if (i) w->cum[i] = w->cum[i - 1] + hypot(w->pt[i].x - w->pt[i - 1].x, w->pt[i].y - w->pt[i - 1].y);
        if (w->pt[i].x < x0) x0 = w->pt[i].x;
        if (w->pt[i].x > x1) x1 = w->pt[i].x;
        if (w->pt[i].y < y0) y0 = w->pt[i].y;
        if (w->pt[i].y > y1) y1 = w->pt[i].y;
    }
    w->total = w->n ? w->cum[w->n - 1] : 0;
    w->hx = creal(o); w->hy = cimag(o); w->su = su;
    w->sw = malloc((size_t)(w->n ? w->n : 1) * sizeof *w->sw);   /* NULL is fine: the web then simply does not sway */
    w->speed = fmax(45.0 * su, w->total / 14.0);      /* never longer than about 14 seconds of work */
    double pad = 2.0 * fmax(su, w->u) + 2.5 * w->swa;   /* room for the wind: the window must hold the swayed web, too */
    w->x0 = floor(x0 - pad); w->y0 = floor(y0 - pad);
    w->x1 = ceil(x1 + pad);  w->y1 = ceil(y1 + pad);
}

/* ------------------------------------------------------------------ the wind
 * The web hangs from the spider (the hub / the hanging thread, which stay where they are) and from its anchor
 * threads (fixed supports). Everything else is pushed by a soft wind: the farther from the spider, the more it
 * moves. The wind has gusts (a slowly changing strength), leans one way and swings back (so it looks like a push,
 * not a wobble), and reaches the far parts of the web a little later than the near ones (a ripple runs through it).
 * Nothing is stored: the displacement is a pure function of (position, time), so every thread that meets another
 * one in a point is moved the same way and the web never tears. */
#define SWAY_ORB_AMP  0.8    /* pixels per unit of the orb web's size (at the rim of the web) */
#define SWAY_TEXT_AMP 0.65   /* pixels per unit of the text's size */

static double wind_gust(double t)                    /* strength: about 0.4 .. 1.3, with a stronger puff every ~30 s */
{
    double g = fmax(0.0, sin(0.21 * t + 2.0));
    g *= g;
    g *= g;
    return 0.62 + 0.22 * sin(0.5 * t + 0.7) + 0.46 * g;
}

static double wind_wave(double t)                    /* -1 .. 1, never quite periodic */
{
    return 0.62 * sin(1.35 * t) + 0.28 * sin(2.3 * t + 1.3) + 0.10 * sin(3.7 * t + 0.4);
}

static void sway_all(const Web *w, double t, double k)
{
    double gust = wind_gust(t) * k, A = w->swa;
    if (w->text) {
        double reach = 8.0 * w->su, lag = 30.0 * w->u;
        for (int i = 0; i < w->n; i++) {
            double x = w->pt[i].x, y = w->pt[i].y, rx = x - w->hx, ry = y - w->hy;
            double q = fmin(1.0, hypot(rx, ry) / reach), h = q * q * (3.0 - 2.0 * q);   /* 0 at the spider */
            double tau = t - rx / lag;                                                   /* the ripple runs along the text */
            double dx = A * gust * h * (0.35 + 0.65 * wind_wave(tau) + 0.12 * sin(5.1 * tau + ry * 0.11));
            double dy = 0.5 * A * gust * h * sin(1.7 * tau + 1.4);
            w->sw[i] = (WPt){x + dx, y + dy, w->pt[i].draw};
        }
    } else {
        double R = ORB_RADIUS * w->u;
        for (int i = 0; i < w->n; i++) {
            double x = w->pt[i].x, y = w->pt[i].y;
            if (w->pt[i].draw == 4) {                    /* the end of an anchor thread is fastened to something solid */
                w->sw[i] = w->pt[i];
                continue;
            }
            double rx = x - w->hx, ry = y - w->hy, r = fmin(1.4, hypot(rx, ry) / R);
            double h = r * sqrt(r);                      /* r^1.5: the hub hardly moves, the rim moves most */
            double tau = t - (rx * 0.8 + ry * 0.4) / R * 0.35;
            double dx = A * gust * h * (0.4 + 0.6 * wind_wave(tau) + 0.12 * sin(5.1 * tau + ry / R * 2.0));
            double dy = 0.5 * A * gust * h * sin(1.7 * tau + 0.9);
            w->sw[i] = (WPt){x + dx, y + dy, w->pt[i].draw};
        }
    }
}


/* origin: where the spider hangs; su / wu / tu: body units of the spider, of the orb web and of the text letters
 * (three independent settings); max_w: widest text allowed; below: write the text under the spider */
void web_build(Web *w, cplx origin, double su, double wu, double tu, const char *text, double max_w, int below)
{
    web_free(w);
    if (text && *text && build_text(w, origin, su, tu, text, max_w, below)) {
        w->text = 1;
        w->u = tu;
        w->swa = SWAY_TEXT_AMP * tu;
    } else {
        web_free(w);                                 /* nothing (usable) to write: an ordinary web */
        build_orb(w, origin, wu);
        w->u = wu;
        w->swa = SWAY_ORB_AMP * wu;
    }
    finish(w, origin, su);
}

cplx web_point(const Web *w, double d)
{
    if (!w || w->n <= 0 || !w->cum) return 0;
    if (d <= 0) return w->pt[0].x + I * w->pt[0].y;
    if (d >= w->total) return w->pt[w->n - 1].x + I * w->pt[w->n - 1].y;
    int lo = 1, hi = w->n - 1;                       /* first point whose cumulative length is above d */
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (w->cum[mid] > d) hi = mid;
        else lo = mid + 1;
    }
    double seg = w->cum[lo] - w->cum[lo - 1], t = seg > 0 ? (d - w->cum[lo - 1]) / seg : 1;
    return (w->pt[lo - 1].x + (w->pt[lo].x - w->pt[lo - 1].x) * t) +
           I * (w->pt[lo - 1].y + (w->pt[lo].y - w->pt[lo - 1].y) * t);
}

/* Rectangles along the threads that are spun so far (the first d pixels of the path): the web window takes mouse
 * clicks only there, everywhere else they go through to the windows below. Same polyline as the painted one. */
int web_hit_rects(const Web *w, double d, double ox, double oy, int swayed, int half, XRectangle *out, int max)
{
    if (!w || w->n < 2 || !w->cum || !out || max < 1) return 0;
    const WPt *p = (swayed && w->sw) ? w->sw : w->pt;
    double step = fmax((double)half, w->total / (0.8 * max));
    int n = 0;
    for (int i = 1; i < w->n; i++) {
        if (w->cum[i - 1] >= d) break;
        if (p[i].draw == 0) continue;                /* walked over thread that is already there / not drawn */
        double x0 = p[i - 1].x, y0 = p[i - 1].y, x1 = p[i].x, y1 = p[i].y;
        int k = (int)ceil(hypot(x1 - x0, y1 - y0) / step);
        if (k < 1) k = 1;
        for (int j = 0; j <= k; j++) {
            if (n >= max) return n;
            double cx = x0 + (x1 - x0) * j / k - ox, cy = y0 + (y1 - y0) * j / k - oy;
            out[n++] = (XRectangle){(short)lround(cx - half), (short)lround(cy - half),
                                    (unsigned short)(2 * half + 1), (unsigned short)(2 * half + 1)};
        }
    }
    return n;
}

/* ------------------------------------------------------------------ painting */
/* The text web: thread spun so far (the first d pixels of the path). alpha < 1 while the web fades away. ox, oy: world
 * position of the canvas top-left. Same look as the spider: a light thread with a darker edge, so it shows on any
 * wallpaper. */
static void paint_text_web(cairo_t *cr, const Web *w, double d, double ox, double oy, const Palette *pal, double alpha)
{
    if (!w || w->n < 2 || !w->cum) return;
    double u = w->u;
    double wt = fmax(1.0, 0.17 * u);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    for (int pass = 0; pass < 3; pass++) {           /* 0 = dark edge, 1 = light thread, 2 = faint guide threads */
        int want = pass == 2 ? 2 : 1, any = 0, have = 0;
        double lx = 0, ly = 0;
        cairo_new_path(cr);
        for (int i = 1; i < w->n; i++) {
            if (w->cum[i - 1] >= d) break;
            if (w->pt[i].draw != want) continue;
            double x0 = w->pt[i - 1].x, y0 = w->pt[i - 1].y, x1 = w->pt[i].x, y1 = w->pt[i].y;
            if (w->cum[i] > d) {
                double t = (d - w->cum[i - 1]) / (w->cum[i] - w->cum[i - 1]);
                x1 = x0 + (x1 - x0) * t;
                y1 = y0 + (y1 - y0) * t;
            }
            if (!have || fabs(lx - x0) > 1e-6 || fabs(ly - y0) > 1e-6) cairo_move_to(cr, x0 - ox, y0 - oy);
            cairo_line_to(cr, x1 - ox, y1 - oy);
            lx = x1; ly = y1; have = 1; any = 1;
        }
        if (!any) continue;
        if (pass == 0) { cairo_set_source_rgba(cr, pal->fg.r, pal->fg.g, pal->fg.b, 0.55 * alpha); cairo_set_line_width(cr, wt + 1.6); }
        else if (pass == 1) { cairo_set_source_rgba(cr, pal->bg.r, pal->bg.g, pal->bg.b, 0.95 * alpha); cairo_set_line_width(cr, wt); }
        else { cairo_set_source_rgba(cr, pal->bg.r, pal->bg.g, pal->bg.b, 0.35 * alpha); cairo_set_line_width(cr, fmax(1.0, wt * 0.8)); }
        cairo_stroke(cr);
    }
}

/* The orb web, with the look of the silk in spiderekoadvance: every thread has a faint dark edge (so it shows on light
 * wallpapers) and is spun in the outline colour. The frame (radials, rim, anchors) is a little thicker than the spiral. */
static int orb_group_has(int group, int draw)
{
    return group == 0 ? (draw == 1 || draw == 4) : draw == 3;
}

static void paint_orb_web(cairo_t *cr, const Web *w, double d, double ox, double oy, const Palette *pal, double alpha)
{
    double u = w->u;
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    for (int group = 0; group < 2; group++) {        /* 0 = the frame, 1 = the spiral and the hub; the spiral goes on top */
        double width = group == 0 ? fmax(1.0, 0.16 * u) : fmax(0.9, 0.13 * u);
        double a = (group == 0 ? 0.95 : 0.90) * alpha;
        double lx = 0, ly = 0, ring = fmax(1.2, 0.3 * u);
        int any = 0, have = 0;
        cairo_new_path(cr);
        for (int i = 1; i < w->n; i++) {
            if (w->cum[i - 1] >= d) break;
            if (!orb_group_has(group, w->pt[i].draw)) continue;
            double x0 = w->pt[i - 1].x, y0 = w->pt[i - 1].y, x1 = w->pt[i].x, y1 = w->pt[i].y;
            int reached = 1;
            if (w->cum[i] > d) {                     /* the thread tip is somewhere on this piece */
                double t = (d - w->cum[i - 1]) / (w->cum[i] - w->cum[i - 1]);
                x1 = x0 + (x1 - x0) * t;
                y1 = y0 + (y1 - y0) * t;
                reached = 0;
            }
            if (!have || fabs(lx - x0) > 1e-6 || fabs(ly - y0) > 1e-6) cairo_move_to(cr, x0 - ox, y0 - oy);
            cairo_line_to(cr, x1 - ox, y1 - oy);
            lx = x1; ly = y1; have = 1; any = 1;
            if (reached && w->pt[i].draw == 4) {     /* the anchor thread is fastened: a little ring at its end */
                cairo_new_sub_path(cr);
                cairo_arc(cr, x1 - ox, y1 - oy, ring, 0, 2 * M_PI);
                have = 0;
            }
        }
        if (!any) continue;
        cairo_set_source_rgba(cr, 0, 0, 0, 0.26 * a);
        cairo_set_line_width(cr, width + 1.6);
        cairo_stroke_preserve(cr);
        cairo_set_source_rgba(cr, pal->bg.r, pal->bg.g, pal->bg.b, pal->bg.a * a);
        cairo_set_line_width(cr, width);
        cairo_stroke(cr);
    }
}

void web_paint(cairo_t *cr, const Web *w, double d, double ox, double oy, const Palette *pal, double alpha,
               double t, double sway)
{
    if (!w || w->n < 2 || !w->cum) return;
    Web moved;
    if (sway > 0.001 && w->sw && w->swa > 0) {       /* the wind: paint a swayed copy of the path (cum[] stays valid) */
        sway_all(w, t, fmin(1.0, sway));
        moved = *w;
        moved.pt = w->sw;
        w = &moved;
    }
    if (w->text) paint_text_web(cr, w, d, ox, oy, pal, alpha);
    else paint_orb_web(cr, w, d, ox, oy, pal, alpha);
}
