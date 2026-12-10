/* spidereko - a spider that chases your mouse pointer (C + Xlib + Cairo)
 * Shared declarations. */
#ifndef SPIDEREKO_H
#define SPIDEREKO_H

#include <complex.h>
#include <stddef.h>
#include <stdint.h>
#include <cairo.h>
#include <X11/Xlib.h>

#define APP_NAME "spidereko-advance"
#define WEBTEXT_BYTES 960     /* room for the web text (UTF-8, with the terminating 0; Bengali = 3 bytes per character) */
#define WEBTEXT_CHARS 300     /* ... but at most this many characters (Unicode code points; a line break counts as one) */
#define WEBTEXT_LINES 10      /* ... and at most this many lines (Shift+Enter starts a new line)                        */

typedef double complex cplx;

/* ------------------------------------------------------------------ settings */
enum { K_ENABLED, K_SPEED, K_IDLE, K_SIZE, K_LIFT, K_FG, K_BG, K_ACCENT,
       K_FPS, K_TOFOCUS, K_SHADOW, K_HIDEFS, K_WEB, K_WEBTEXT, K_WEBSIZE, K_WEBTEXTSIZE, K_SWAY, K_KEEPWEB, K_WEBSPEED, K_WEBTHICK, K_WEBDEW, K_KEEPTIME, K_DARK, K_COUNT };
enum { KIND_BOOL, KIND_NUM, KIND_COLOR, KIND_TEXT };

typedef struct {
    int enabled;
    double speed, idle, size, lift;
    char fg[40], bg[40], accent[40];
    int fps;
    int tofocus, shadow;
    int hidefs;                      /* hide the spider while a full-screen window is in front */
    int web;                         /* ADVANCE: weave a web and hang in it instead of falling asleep */
    char webtext[WEBTEXT_BYTES];     /* ADVANCE: what the spider writes with its web ("" = an ordinary web) */
    double websize;                  /* ADVANCE: scale of the orb web - independent of the spider's size */
    double webtextsize;              /* ADVANCE: scale of the letters of the web text - independent of the spider's size */
    int sway;                        /* ADVANCE: the web / the web text sways in the wind once it is woven */
    int keepweb;                     /* ADVANCE: the web stays when the spider leaves it (for keeptime seconds) */
    double keeptime;                 /* ADVANCE: how long a kept web stays after the spider leaves it, in seconds (20..300 in the settings) */
    double webspeed;                 /* ADVANCE: how fast the spider weaves (1 = normal, 2 = twice as fast, 0.5 = half as fast) */
    double webthick;                 /* ADVANCE: thickness of the web's thread (0.3 = the thin default, 1 = thick, 0.05 = hair-thin, 2 = twice as thick as 1) */
    double webdew;                   /* ADVANCE: how many dew drops sparkle on the web (0 = none, the default) */
    int dark;                        /* the settings window, colour picker and tray menu use the dark theme */
} Cfg;

typedef struct { double r, g, b, a; } Rgba;
typedef struct Palette { Rgba fg, bg, accent; } Palette;

extern const Cfg DEFAULTS;
extern const char *const KEY_NAME[K_COUNT];

int         key_kind(int key);
void        key_limits(int key, double *lo, double *hi);
double      cfg_get_num(const Cfg *c, int key);
const char *cfg_get_str(const Cfg *c, int key);
int         cfg_set_num(Cfg *c, int key, double v, char *err, size_t en);   /* 0 ok, -1 + message */
int         cfg_set_str(Cfg *c, int key, const char *s, char *err, size_t en);
int         cfg_key_equal(const Cfg *a, const Cfg *b, int key);
void        cfg_copy_key(Cfg *dst, const Cfg *src, int key);
void        cfg_load(Cfg *out);              /* defaults + whatever the file holds (bad values ignored) */
int         cfg_save(const Cfg *c);          /* 0 ok, -1 error (errno set) */
const char *config_path(void);

void color_set_display(Display *d);          /* lets colour NAMES be looked up in the X server */
int  color_valid(const char *s);
int  color_parse(const char *s, Rgba *out);  /* #rgb #rrggbb #aarrggbb or an X colour name */
void palette_from_cfg(const Cfg *c, Palette *p);

/* text helpers (web.c) */
int         utf8_next(const char **pp);      /* next code point and advance; 0 = end, -1 = bad UTF-8 */
int         utf8_chars(const char *s);
int         text_valid(const char *s);       /* valid UTF-8, no control characters, short enough */
double      text_width(cairo_t *cr, const char *s, double size, int bold);   /* shaped (Pango) width in px */
void        text_show(cairo_t *cr, const char *s, double size, int bold);    /* shaped text, baseline starts at the current point */

/* ------------------------------------------------------------------ the web (ADVANCE) */
typedef struct { double x, y; int draw; } WPt;   /* draw: 0 walk, 1 frame thread, 2 faint guide (text), 3 spiral/hub thread, 4 anchor thread + ring (see web.c) */
typedef struct Web {
    WPt *pt;
    double *cum;                     /* path length up to each point */
    double *dcum, dtot;              /* the same, but counting only the threads dew can hang on (see finish()) */
    int n, cap;
    double total, speed;             /* whole path length; walking speed while weaving (px/s) */
    double x0, y0, x1, y1;           /* bounding box in screen coordinates (includes the hanging spider) */
    int text;                        /* 1 = the path writes text, 0 = an orb web */
    double u;                        /* body unit the web itself was built with (thread widths follow it) */
    double hx, hy, su;               /* where the spider hangs, and its body unit (the web sways around this point) */
    double swa;                      /* sway amplitude in pixels (follows the web's / the text's size) */
    WPt *sw;                         /* scratch copy of the path, with the wind applied (one per frame) */
} Web;

void web_free(Web *w);
/* su: the spider's body unit (hanging thread, weaving speed); wu: the orb web's unit; tu: the text letters' unit;
 * max_w / max_h: the widest / tallest the text may be (max_h <= 0: no limit) */
void web_build(Web *w, cplx origin, double su, double wu, double tu, const char *text, double max_w, double max_h, int below);
cplx web_point(const Web *w, double d);
/* t: seconds (any origin) - the wind; sway: 0..1, how strongly the wind moves the web (0 = still, e.g. while it is being woven) */
void web_paint(cairo_t *cr, const Web *w, double d, double ox, double oy, const struct Palette *pal, double alpha,
               double t, double sway, double thick, int dew);

/* ------------------------------------------------------------------ simulation */
enum { CHASE, SLEEP, WEB };

#define EDGE_MARGIN 4.0   /* body units: never sit closer than this to the top edge of the screen */
#define CALM_MS     66    /* redraw interval while standing still (only the breathing moves)   */
#define SLEEP_MS    150   /* redraw / pointer-check interval while fast asleep                 */
#define WEB_HANG_S  1.5   /* seconds it hangs awake after the web / web text is finished, then it sleeps there */

typedef struct {
    int side, group, stepping;
    double hx, angle, t, dur;
    cplx hip, rest, foot, src, dst;
} Leg;

typedef struct {
    const Cfg *cfg;                  /* LIVE settings (speed, idle, size, lift are read every step) */
    cplx pos, vel, anchor;
    double heading, curl, idle_t, time;
    int state;
    Leg legs[8];
    const Web *web;                  /* ADVANCE: the web being woven (owned by gui.c), NULL until it is built */
    double web_d;                    /* how far along the web's path the spider has walked */
    double web_hang;                 /* seconds it has hung at the end of the finished web, awake */
    int    web_sleep;                /* 1 = it has fallen asleep hanging in its web (state is still WEB, the web stays) */
    cplx web_origin;                 /* where the spider hangs */
    int    web_blocked;              /* gui.c: a finished web is being kept (or fades) - no new web until it is gone (the spider just sleeps) */
    double u, L1, L2, rest_radius, max_reach, arrive_r, turn_min, look_min, sit_dist;
    int window_size;
} Sim;

void sim_init(Sim *s, const Cfg *cfg, cplx start);
void sim_set_size(Sim *s);
void sim_wake(Sim *s);
cplx sim_anchor_for(const Sim *s, cplx look);
void sim_step(Sim *s, double dt, cplx target, cplx look);
int  sim_settled(const Sim *s);
int  sim_asleep(const Sim *s);               /* asleep on the ground (SLEEP) or asleep hanging in its web (WEB + web_sleep) */
int  sim_calm(const Sim *s);
void sim_leg_joints(const Sim *s, const Leg *leg, cplx *hip, cplx *knee, cplx *foot);

/* ------------------------------------------------------------------ painting */
void  paint_spider(cairo_t *cr, const Sim *s, double ox, double oy, const Palette *pal, int shadow);
void  draw_icon(cairo_t *cr, double size, int style);     /* style 0 = app tile, 1 = tray */
int   save_icon_png(const char *path, int size, int style);
char *icon_svg(int style);                                  /* malloc'd */

/* ------------------------------------------------------------------ processes, install */
int  try_lock(void);                 /* 1 = we are THE spider now */
int  running_pid(void);              /* pid of the running spider or 0 */
int  stop_instances(void);           /* number of spiders told to stop */
void request_settings(void);
int  take_settings_request(void);
int  install_self(void);
int  uninstall_self(void);

/* ------------------------------------------------------------------ the GUI program */
int  run_gui(Cfg *conf, int show_settings);

/* services gui.c offers to ui.c */
extern Display *g_dpy;
extern XIM      g_xim;
extern int      g_scr;
extern Window   g_root;
extern Cfg      g_cfg;
extern Atom     g_wm_protocols, g_wm_delete, g_net_wm_name, g_net_wm_icon, g_utf8;
void app_commit_num(int key, double v);     /* apply now, save a moment later */
void app_commit_str(int key, const char *s);
void app_toggle_enabled(void);
void app_reset_defaults(void);
void app_quit(void);
int  app_wayland(void);
int  app_monitor_at(int x, int y, int *mx, int *my, int *mw, int *mh);

/* services ui.c offers to gui.c */
void ui_open_settings(void);
void ui_refresh(void);
int  ui_event(XEvent *ev);                  /* 1 = the event was ours */
void ui_menu_open(int x_root, int y_root);

#endif
