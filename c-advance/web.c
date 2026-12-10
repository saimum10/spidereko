/* ADVANCE: the spider's web.
 * A web is a PATH the spider walks along while it spins thread behind it:
 *   - an orb web (13 radial threads, the frame between them, anchor threads and a sagging spiral - the same
 *     design as the silk of "spiderekoadvance"; the spider still weaves it the same way: spokes and frame
 *     first, then the spiral from the outside in), or
 *   - the text from the settings, written in silk like in "spiderekoadvance" (letters with a dark edge, a faint body,
 *     threads criss-crossing inside them and an outline thread; the spider walks along the outlines to spin them).
 * Nothing here talks to X: web_build() makes the path, web_point() says where the spider is after walking
 * a given distance, web_paint() draws the thread that has been spun so far.
 *
 * Meaning of WPt.draw (the thread spun while walking TO that point):
 *   0 walk only (over thread that is already there)   1 frame thread (radials, rim) / outline of a letter
 *   2 walk to the start of the next letter (nothing is drawn)
 *   3 spiral / hub thread (thinner)                   4 anchor thread that ends in a small ring */
#define _GNU_SOURCE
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

/* Bengali has its own font; everything else uses the default sans-serif.
 * (cairo's simple text API does no shaping: Latin text and digits are exact, Bengali letters are drawn one by one,
 * so vowel signs and conjuncts are NOT combined the way a Bengali text renderer would.) */
const char *font_for_cp(int cp)
{
    return cp >= 0x0980 && cp <= 0x09ff ? "Noto Sans Bengali" : "sans-serif";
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
    free(w->glyph);
    memset(w, 0, sizeof *w);
}

/* The orb web, drawn like the silk of spiderekoadvance: the same 13 uneven radials, the outer polygon, an anchor
 * thread (with a little ring at its end) after every third radial, a spiral that sags a little between the radials,
 * and two rings at the hub. Only the ORDER of the work is the old one: the spider walks out along a spoke, across
 * the frame, back along the next spoke ... and only then spins the spiral from the outside in. */
#define ORB_NR       13                              /* radial threads */
#define ORB_RADIUS   12.0                            /* body units */
#define SAG_STEPS    16                              /* straight pieces per sagging thread of the spiral (curve of spiderekoadvance) */
#define RING_STEPS   48                              /* ... and per ring around the hub */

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

/* The path points lo..hi are the outlines of the letters (each outline starts at a point with draw == 2). Finds the ink
 * box of the text and groups the outlines into glyphs: an outline that lies inside the box of the one before it is a
 * hole of the same letter (the inside of an "o"), so the silk body of a letter is only filled when all of it is spun. */
static void text_glyphs(Web *w, int lo, int hi)
{
    if (hi < lo) return;
    int *g = malloc(2 * (size_t)(hi - lo + 1) * sizeof *g);
    if (!g) return;
    int ng = 0;
    double gx0 = 0, gy0 = 0, gx1 = 0, gy1 = 0;
    w->tx0 = w->ty0 = 1e30;
    w->tx1 = w->ty1 = -1e30;
    for (int i = lo; i <= hi;) {
        int j = i + 1;
        while (j <= hi && w->pt[j].draw != 2) j++;               /* the outline is i .. j-1 */
        double cx0 = 1e30, cy0 = 1e30, cx1 = -1e30, cy1 = -1e30;
        for (int k = i; k < j; k++) {
            cx0 = fmin(cx0, w->pt[k].x); cx1 = fmax(cx1, w->pt[k].x);
            cy0 = fmin(cy0, w->pt[k].y); cy1 = fmax(cy1, w->pt[k].y);
        }
        w->tx0 = fmin(w->tx0, cx0); w->tx1 = fmax(w->tx1, cx1);
        w->ty0 = fmin(w->ty0, cy0); w->ty1 = fmax(w->ty1, cy1);
        if (ng && cx0 >= gx0 - 0.5 && cy0 >= gy0 - 0.5 && cx1 <= gx1 + 0.5 && cy1 <= gy1 + 0.5) {
            g[2 * (ng - 1) + 1] = j - 1;                         /* a hole: part of the same letter */
        } else {
            g[2 * ng] = i;
            g[2 * ng + 1] = j - 1;
            ng++;
            gx0 = cx0; gy0 = cy0; gx1 = cx1; gy1 = cy1;
        }
        i = j;
    }
    w->glyph = g;
    w->nglyph = ng;
}

/* The text as thread: letter outlines. Returns 0 when nothing could be drawn (empty text, no glyphs). */
static int build_text(Web *w, cplx o, double u, const char *text, double max_w, int below)
{
    cairo_surface_t *sf = cairo_image_surface_create(CAIRO_FORMAT_A8, 8, 8);
    cairo_t *cr = cairo_create(sf);
    cairo_set_tolerance(cr, 0.25);                   /* glyphs are laid out at size 100, then scaled down */
    double x = 0;
    for (const char *p = text;;) {
        const char *start = p;
        int cp = utf8_next(&p);
        if (cp <= 0) break;
        char ch[8];
        size_t len = (size_t)(p - start);
        memcpy(ch, start, len);
        ch[len] = 0;
        cairo_select_font_face(cr, font_for_cp(cp), CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, 100);
        cairo_text_extents_t e;
        cairo_text_extents(cr, ch, &e);
        if (cp != ' ') {
            cairo_move_to(cr, x, 0);
            cairo_text_path(cr, ch);
        }
        x += (cp == ' ' ? 32.0 : e.x_advance + 5.0);
    }
    double ex0, ey0, ex1, ey1;
    cairo_path_extents(cr, &ex0, &ey0, &ex1, &ey1);
    if (!(ex1 > ex0) || !(ey1 > ey0)) {
        cairo_destroy(cr);
        cairo_surface_destroy(sf);
        return 0;
    }
    double s = 8.0 * u / 100.0;                      /* letter size: a bit bigger than the spider's body */
    if ((ex1 - ex0) * s > max_w) s = max_w / (ex1 - ex0);
    double tx = creal(o) - (ex0 + ex1) / 2 * s;
    double ty = below ? cimag(o) + 8.0 * u - ey0 * s : cimag(o) - 8.0 * u - ey1 * s;
    double ax = creal(o), ay = below ? cimag(o) + 8.0 * u : cimag(o) - 8.0 * u;   /* where the hanging thread is fixed */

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
            wadd(w, fx, fy, 2);                      /* walk to the next letter (not drawn) */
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
    text_glyphs(w, 2, w->n - 1);                     /* the letters are the points after the hanging thread */
    wadd(w, ax, ay, 2);                              /* back to the hanging thread, and down it to the resting place */
    waddz(w, o, 0);
    return w->n > 4;
}

static void finish(Web *w, cplx o, double u)
{
    w->cum = malloc((size_t)(w->n ? w->n : 1) * sizeof *w->cum);
    if (!w->cum) { w->n = 0; return; }
    double x0 = creal(o) - 10 * u, x1 = creal(o) + 10 * u, y0 = cimag(o) - 10 * u, y1 = cimag(o) + 10 * u;
    w->cum[0] = 0;
    for (int i = 0; i < w->n; i++) {
        if (i) w->cum[i] = w->cum[i - 1] + hypot(w->pt[i].x - w->pt[i - 1].x, w->pt[i].y - w->pt[i - 1].y);
        if (w->pt[i].x < x0) x0 = w->pt[i].x;
        if (w->pt[i].x > x1) x1 = w->pt[i].x;
        if (w->pt[i].y < y0) y0 = w->pt[i].y;
        if (w->pt[i].y > y1) y1 = w->pt[i].y;
    }
    if (w->text && w->nglyph) {                      /* the two threads that hold the text at its ends */
        x0 = fmin(x0, w->tx0 - 3.0 * u);
        x1 = fmax(x1, w->tx1 + 3.0 * u);
        y0 = fmin(y0, w->ty0 - 2.5 * u);
    }
    w->total = w->n ? w->cum[w->n - 1] : 0;
    w->speed = fmax(45.0 * u, w->total / 14.0);      /* never longer than about 14 seconds of work */
    double pad = 2.0 * u;
    w->x0 = floor(x0 - pad); w->y0 = floor(y0 - pad);
    w->x1 = ceil(x1 + pad);  w->y1 = ceil(y1 + pad);
}

/* origin: where the spider hangs; max_w: widest text allowed; below: write the text under the spider (no room above) */
void web_build(Web *w, cplx origin, double u, const char *text, double max_w, int below)
{
    web_free(w);
    if (text && *text && build_text(w, origin, u, text, max_w, below)) {
        w->text = 1;
    } else {
        web_free(w);                                 /* nothing (usable) to write: an ordinary web */
        build_orb(w, origin, u);
    }
    finish(w, origin, u);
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

/* ------------------------------------------------------------------ painting */
/* The text web, painted like the silk text of spiderekoadvance: every letter has a dark edge, a faint body of silk,
 * threads criss-crossing inside it and an outline thread; two threads hold the text at its ends, one thread (the
 * dragline) leads down to the spider. The spider still walks along the outlines: the outline thread appears as far
 * as it has got (d pixels of the path), a letter gets its body and criss-cross threads when its outline is complete.
 * alpha < 1 while the web fades away; ox, oy: world position of the canvas top-left. */
static void silk_src(cairo_t *cr, Rgba c, double a) { cairo_set_source_rgba(cr, c.r, c.g, c.b, c.a * a); }

/* one silk thread: a faint dark edge (so it shows on light desktops), then the thread; dot: a little knot at its end */
static void silk_thread(cairo_t *cr, Rgba silk, double u, double x0, double y0, double x1, double y1, int dot)
{
    double wd = fmax(1.0, 0.16 * u);
    cairo_new_path(cr);
    cairo_move_to(cr, x0, y0);
    cairo_line_to(cr, x1, y1);
    cairo_set_source_rgba(cr, 0, 0, 0, 0.26);
    cairo_set_line_width(cr, wd + 1.6);
    cairo_stroke_preserve(cr);
    silk_src(cr, silk, 1.0);
    cairo_set_line_width(cr, wd);
    cairo_stroke(cr);
    if (dot) {
        cairo_new_path(cr);
        cairo_arc(cr, x1, y1, fmax(1.2, 0.28 * u), 0, 2 * M_PI);
        silk_src(cr, silk, 1.0);
        cairo_fill(cr);
    }
}

/* the spun part of the letter outlines (points lo..hi) as one path; returns 0 when there is nothing yet */
static int text_outline_path(cairo_t *cr, const Web *w, double d, int lo, int hi, double ox, double oy)
{
    double lx = 0, ly = 0;
    int any = 0, have = 0;
    cairo_new_path(cr);
    for (int i = lo; i <= hi && i < w->n; i++) {
        if (w->cum[i - 1] >= d) break;
        if (w->pt[i].draw != 1) continue;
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
    return any;
}

static void paint_text_web(cairo_t *cr, const Web *w, double d, double u, double ox, double oy, const Palette *pal, double alpha)
{
    if (!w || w->n < 3 || !w->cum) return;
    Rgba silk = pal->bg;
    int lo = w->nglyph ? w->glyph[0] : 2, hi = w->nglyph ? w->glyph[2 * w->nglyph - 1] : w->n - 3;
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    cairo_push_group(cr);                            /* drawn as one picture, then faded as a whole */

    /* 1. a dark edge around the letters spun so far */
    if (text_outline_path(cr, w, d, lo, hi, ox, oy)) {
        cairo_set_source_rgba(cr, 0, 0, 0, 0.34);
        cairo_set_line_width(cr, 2.8);
        cairo_stroke(cr);
    }

    /* 2. + 3. a faint body of silk, and threads criss-crossing inside it, for every letter that is complete */
    cairo_new_path(cr);
    int done = 0;
    for (int g = 0; g < w->nglyph; g++) {
        int a = w->glyph[2 * g], b = w->glyph[2 * g + 1];
        if (w->cum[b] > d) break;                    /* the letters are spun from left to right */
        for (int i = a; i <= b; i++) {
            double x = w->pt[i].x - ox, y = w->pt[i].y - oy;
            if (i == a || w->pt[i].draw == 2) cairo_move_to(cr, x, y);
            else cairo_line_to(cr, x, y);
        }
        done = 1;
    }
    if (done) {
        silk_src(cr, silk, 0.22);
        cairo_fill_preserve(cr);
        cairo_save(cr);
        cairo_clip(cr);
        cairo_new_path(cr);
        double tw = w->tx1 - w->tx0, th = w->ty1 - w->ty0, sp = fmax(2.2, 0.5 * u);
        double bx = w->tx0 - ox, by = w->ty0 - oy;
        for (double k = -th; k <= tw; k += sp) { cairo_move_to(cr, bx + k, by); cairo_line_to(cr, bx + k + th, by + th); }
        for (double k = 0; k <= tw + th; k += sp) { cairo_move_to(cr, bx + k, by); cairo_line_to(cr, bx + k - th, by + th); }
        silk_src(cr, silk, 0.9);
        cairo_set_line_width(cr, 0.9);
        cairo_stroke(cr);
        cairo_restore(cr);
    }

    /* 4. the outline thread */
    if (text_outline_path(cr, w, d, lo, hi, ox, oy)) {
        silk_src(cr, silk, 1.0);
        cairo_set_line_width(cr, 1.2);
        cairo_stroke(cr);
    }

    /* the two threads that hold the text at its ends, once the spider has begun / finished writing */
    if (w->nglyph) {
        double my = (w->ty0 + w->ty1) / 2 - oy, top = w->ty0 - 2.5 * u - oy;
        if (d >= w->cum[lo]) silk_thread(cr, silk, u, w->tx0 - ox, my, w->tx0 - 3 * u - ox, top, 1);
        if (d >= w->cum[hi]) silk_thread(cr, silk, u, w->tx1 - ox, my, w->tx1 + 3 * u - ox, top, 1);
    }

    /* the thread the spider hangs on: spun first, from where it hangs to the text */
    if (w->cum[0] < d && w->pt[1].draw == 1) {
        double x1 = w->pt[1].x, y1 = w->pt[1].y;
        int reached = w->cum[1] <= d;
        if (!reached) {
            double t = (d - w->cum[0]) / (w->cum[1] - w->cum[0]);
            x1 = w->pt[0].x + (x1 - w->pt[0].x) * t;
            y1 = w->pt[0].y + (y1 - w->pt[0].y) * t;
        }
        silk_thread(cr, silk, u, w->pt[0].x - ox, w->pt[0].y - oy, x1 - ox, y1 - oy, reached);
    }

    cairo_pop_group_to_source(cr);
    cairo_paint_with_alpha(cr, alpha);
}

/* The orb web, with the look of the silk in spiderekoadvance: every thread has a faint dark edge (so it shows on light
 * wallpapers) and is spun in the outline colour. The frame (radials, rim, anchors) is a little thicker than the spiral. */
static int orb_group_has(int group, int draw)
{
    return group == 0 ? (draw == 1 || draw == 4) : draw == 3;
}

static void paint_orb_web(cairo_t *cr, const Web *w, double d, double u, double ox, double oy, const Palette *pal, double alpha)
{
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

void web_paint(cairo_t *cr, const Web *w, double d, double u, double ox, double oy, const Palette *pal, double alpha)
{
    if (!w || w->n < 2 || !w->cum) return;
    if (w->text) paint_text_web(cr, w, d, u, ox, oy, pal, alpha);
    else paint_orb_web(cr, w, d, u, ox, oy, pal, alpha);
}
