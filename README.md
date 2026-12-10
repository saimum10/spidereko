<p align="center"><img src="assets/spidereko.svg" width="96" alt="Spidereko logo"></p>

<h1 align="center">Spidereko</h1>

<p align="center">A little spider that chases your mouse pointer around the Linux desktop,<br>
like <i>oneko</i> - but a spider.</p>

<p align="center"><b>English</b> · <a href="README.bn.md">বাংলা</a></p>

![Spidereko: running, running, asleep, and the logo](assets/preview.png)

It walks on eight legs (two-bone inverse kinematics for every leg), turns to face the pointer, sits just
above it, and when you stop moving it curls up and falls asleep ("z z z"). Move the pointer and it wakes up.

**Two versions of the same program live in this repo** - pick the one that suits you (see below).
They use the same options, the same settings file and the same lock, so they behave like one program.

---

## Which version?

| | **C** (`c/`) | **Python** (`python/`) |
|---|---|---|
| Built with | C, Xlib, Cairo | Python 3, PyQt6 |
| Memory (RSS) | **about 6 MB** | about 54 MB |
| CPU, spider asleep | **about 0.4 %** | about 0.8 % |
| Needs | a C compiler + 4 dev packages (once, to build) | `python3-pyqt6` |
| No compositing manager | automatically draws a hard-edged shaped window | black box around the spider |
| `-tofocus` (chase the focused window) | built in | needs `xdotool` |
| Tray icon | classic X11 system tray (XEmbed) | Qt tray icon |
| Settings window | drawn with Cairo (no toolkit) | Qt |
| Good for | lightest possible, no runtime dependencies | nothing to compile, easy to read and change |

*The memory and CPU numbers were measured in a test X server (Xvfb) with default settings - on a real
desktop they differ a little, the ratio is what matters.*

**Install only one of them** - both install to the same place (`~/.local/bin/spidereko`). Installing the
other one later simply replaces it, and your settings stay.

## Requirements (both versions)

* Linux with an **X11 session**. On **Wayland** the spider cannot see the pointer, so it will not follow
  it. KDE: choose **"Plasma (X11)"** on the login screen; GNOME: **"GNOME on Xorg"**.
* For soft, anti-aliased edges, a **compositing manager** (KWin, Mutter, xfwm4, picom, ... - all normal
  desktops have one). Without one, the C version falls back to a hard-edged window; the Python version
  shows a black square.

---

## Ready-made files (no build needed)

Every release on the **Releases** page has four files - **pick one**:

| File | |
|---|---|
| `spidereko-c-<version>-x86_64.AppImage` | C version, **portable**: make it executable and double-click, nothing to install |
| `spidereko-python-<version>-x86_64.AppImage` | Python version, **portable** (Python and Qt are inside) |
| `spidereko_<version>_amd64.deb` | C version, installer: `sudo apt install ./spidereko_<version>_amd64.deb` |
| `spidereko-python_<version>_all.deb` | Python version, installer (uses the system `python3-pyqt6`) |

To double-click an AppImage: right-click -> Properties -> Permissions -> *Allow executing file as program* (or `chmod +x file`).
An AppImage can also install itself: `./spidereko-...AppImage -install` (menu entry + `~/.local/bin`), `-uninstall` removes it.
The two `.deb` packages replace each other. Building from source (below) still works exactly as before.

---

## Install

First get the code:

```bash
git clone https://github.com/saimum10/spidereko.git
cd spidereko
```

### Option 1 - the C version (lightest)

```bash
# Debian / Ubuntu
sudo apt install build-essential pkg-config libx11-dev libxext-dev libxrandr-dev libcairo2-dev

cd c
make
./spidereko -install        # or:  make install
cd ../..
rm -rf spidereko
```

Other distributions - the same four libraries under their usual names:

```bash
sudo dnf install gcc make pkgconf-pkg-config libX11-devel libXext-devel libXrandr-devel cairo-devel   # Fedora
sudo pacman -S base-devel libx11 libxext libxrandr cairo                                               # Arch
```

You can also just try it without installing: `./spidereko`.

### Option 2 - the Python version (nothing to compile)

```bash
# Debian / Ubuntu
sudo apt install python3 python3-pyqt6
sudo apt install xdotool            # optional: only for the -tofocus option

cd python
python3 spidereko.py -install
cd ../..
rm -rf spidereko
```

(`pip install PyQt6` works too if your distribution has no `python3-pyqt6`.)
You can also just try it without installing: `python3 spidereko.py`.

---

## Use

Start it with `spidereko`. A tray icon appears: **click** = settings window, **right-click** = menu
(Settings..., Hide/Show spider, Quit).

| Command | What it does |
|---|---|
| `spidereko` | start the spider |
| `spidereko -settings` | open the settings window (starts the spider if needed) |
| `spidereko -speed 600 -size 2` | change settings - saved, and applied at once to a running spider |
| `spidereko -fg '#202020' -bg tan -accent red` | colors: `#rgb`, `#rrggbb` or a color name |
| `spidereko -off` / `-on` | hide / show the spider (the program keeps running) |
| `spidereko -tofocus` / `-notofocus` | chase the top edge of the focused window / the pointer |
| `spidereko -shadow` / `-noshadow` | soft shadow under the spider (off by default) |
| `spidereko -hidefs` / `-nohidefs` | hide the spider while a full-screen window (video, game) is in front / keep it visible (on by default; also a checkbox in the settings window) |
| `spidereko -reset` | back to the default settings |
| `spidereko -toggle` | start it, or stop it if it is running |
| `spidereko -stop` | stop the running spider |
| `spidereko -install` / `-uninstall` | add / remove the per-user install |
| `spidereko -h` | all options |

### Settings

| Option | Meaning | Range | Default |
|---|---|---|---|
| `-speed` | speed in pixels per second | 10 - 10000 | 420 |
| `-idle` | seconds standing still before it falls asleep | 0 - 3600 | 2.5 |
| `-size` | spider scale | 0.3 - 8 | 1 |
| `-lift` | height above the pointer (0 = just above, higher = further up, negative = below) | -100 - 100 | 0 |
| `-fg` `-bg` `-accent` | body / outline and eyes / mark on the back | colors | `#16161c` `#9a9aae` `#e45cc0` |
| `-fps` | animation frame rate - lower = lighter on the CPU | 5 - 240 | 30 |

They are stored in `~/.config/spidereko/config.json` (you may edit it by hand; invalid values are
ignored). A running spider picks up changes from the command line and from the settings window at once.

### Start at login

```bash
mkdir -p ~/.config/autostart
cat > ~/.config/autostart/spidereko.desktop <<DESKTOP
[Desktop Entry]
Type=Application
Name=Spidereko
Exec=$HOME/.local/bin/spidereko
Terminal=false
DESKTOP
```

(On KDE you can also add it under *System Settings -> Autostart*.)

---

## Spidereko Advance (C version + web mode)

`c-advance/` is a copy of the C version with one extra feature. It is a **separate program** (`spidereko-advance`, its own settings in `~/.config/spidereko-advance/`), so it can be installed next to the normal `spidereko`; nothing of the normal versions changed.

Normally the spider falls asleep on the spot when you stop moving the mouse - that still works. Advance adds a second choice: it weaves first and falls asleep *in its web*:

* **Weave a web, hang in it and sleep there** (settings checkbox, or `-web` / `-noweb`). When the pointer has been still for the "Rests after" time, the spider walks out and spins an orb web (or writes the web text), then hangs at the end of it for a moment, watching the pointer - and then curls up and falls asleep right there ("z z z"), the web stays. Move the mouse and the web fades away while the spider wakes up and runs after you.
* **Web text** (settings input field, or `-webtext "TEXT"`). If you type something, the spider writes it with web thread (letter outlines) and hangs below it on a thread. The text itself hangs from two more threads, one at each end, fastened with a small ring (their ends stay fixed while the web sways). Leave it empty and the spider weaves an ordinary web. Up to 300 characters (Unicode code points - a Bengali letter with its vowel sign counts as two or three) on up to 10 lines: **Shift+Enter starts a new line** (in the one-line field a line break shows as a ¶; each line is centred in the web, and the whole text shrinks to fit the screen). `-webtext` takes `\n` for a line break, e.g. `-webtext "line one\nline two"`. Ctrl+V pastes (pasted line breaks are kept), Ctrl+U clears. Near the top edge of the screen the text is written *under* the spider instead of above.
* **Web size** and **Web text size** (settings sliders, or `-websize N` / `-webtextsize N`, 0.3 - 8, default 1). These are separate from the spider's `-size`: changing the spider's size no longer changes the web. *Web size* scales the orb web, *Web text size* scales the letters of the web text.
* **Web weaving speed** (settings slider, or `-webspeed N`, 0.2 - 5, default 0.5). How fast the spider weaves: 1 is the old normal pace, 2 is twice as fast, 0.5 (the default) is half as fast. It works live, even while the spider is weaving, and does not restart the web.
* **Web thread thickness** (settings slider, or `-webthick N`, 0.05 - 4, default 0.3). How thin or thick the web's thread is: 0.3 (the default) is a thin thread, 0.1 is hair-thin, 1 is the old "normal" thickness, 2 is twice that. The dark edge around the thread gets thinner with it. It applies at once and does not restart the web.
* **Dew drops** (settings slider, or `-webdew N`, 0 - 100, default 0 = none). Tiny shiny drops sit on the threads (the frame and spiral of the orb web, or the outlines of the web text). Every step of the slider adds 12 drops, so 100 gives a dense dew; each drop keeps its place, so raising the number only adds drops. The size of a drop is not a setting of its own: a drop is always twice as wide as the thread it sits on, so the *Web thread thickness* slider changes both. A drop appears when the spider has spun its thread, moves with the wind, and its highlight twinkles slowly and softly. It applies at once and does not restart the web (the twinkling needs the wind: with *The web sways in the wind* off the drops stay still).
* **The web sways in the wind** (settings checkbox, on by default). Once the web (or the web text) is finished it starts to sway softly, with gusts: the spider's hub / hanging thread and the anchor threads stay in place, the rest moves the more, the farther it is from the spider. The web is redrawn about 25 times a second while it sways; Untick the checkbox and it stays still, at no extra cost.
* **Keep the web after the spider leaves** (settings checkbox, off by default). Normally the web fades away when you move the mouse. With this on, the web stays where it is (and keeps swaying) while the spider runs after the pointer. The drop-down next to the checkbox sets how long it stays after the spider leaves it: **20 sec, 30 sec, 1 min, 2 min, 3 min or 5 min** (default 1 min; also `-keeptime SECONDS`). Only a **finished** web is kept: if the mouse moves before the web (or web text) is fully woven, the half-woven web fades away as usual. While a kept web is on the screen the spider does not weave another one - it just follows the pointer and sleeps - and the web is not removed early, however much the mouse moves. When the time is up the web fades away and the spider weaves a new one where it stops (or where it is sleeping), as before. It also goes away when the spider weaves a new web, when you untick "Weave a web" (or change the web settings), and when the spider is switched off or hidden. The web never takes mouse clicks itself: every click still reaches the window below.
* **Dark mode** (settings checkbox, on by default). The settings window, the colour picker and the tray menu use a dark theme; untick it for the light one (`darkmode` in the config file).

```sh
# extra build dependency compared with the normal C version: Pango  (Debian/Ubuntu: sudo apt install libpango1.0-dev)
cd c-advance && make && ./spidereko-advance -install      # or use the AppImage / .deb from the release
spidereko-advance -web -webtext "Hello"                     # try it: stop moving the mouse for a few seconds
```

Notes: text is shaped with Pango, so **Bengali** (vowel signs, conjuncts, reph, ya-phala, ...) and other complex scripts are drawn the way a proper text renderer does it, in the settings window and in the web. Any installed font that has the characters is used (e.g. `fonts-noto-core` / `fonts-beng` / Lohit Bengali) - without a Bengali font you will see empty boxes. Typing Bengali in the field works through your keyboard layout / input method (ibus, fcitx, ...), or paste it with Ctrl+V. The release workflow builds `spidereko-advance-<version>-x86_64.AppImage` and `spidereko-advance_<version>_amd64.deb` next to the other files.

## Uninstall

```bash
spidereko -uninstall                           # stops the spider, removes the program, icons and menu entry
rm -rf ~/.config/spidereko                     # optional: also delete the saved settings
rm -f ~/.config/autostart/spidereko.desktop    # only if you set up autostart
```

This is the same for both versions. Afterwards you can delete the cloned `spidereko` folder.
(If `spidereko` is no longer in your `PATH`, run the uninstall from the folder instead:
`./c/spidereko -uninstall` or `python3 python/spidereko.py -uninstall`.)

**Switching between the versions:** just run `-install` of the other one; it replaces the first. Your
settings are kept.

---

## Troubleshooting

* **The spider does not follow the pointer / sits still.** You are probably on Wayland - see
  *Requirements*. Check with `echo $XDG_SESSION_TYPE` (it should say `x11`).
* **A black square around the spider** (Python version). No compositing manager is running; turn the
  compositor on (KDE: *System Settings -> Display and Monitor -> Compositor*).
* **No tray icon.** Some panels have no tray. Use the app-menu entry or `spidereko -settings` instead.
* **`-tofocus` does nothing.** Python version: install `xdotool`. C version: your window manager must
  support `_NET_ACTIVE_WINDOW` (all common ones do).
* **The spider vanishes while I watch a video / play a game.** That is the *hide during full-screen* option
  (on by default): it hides the spider while the active window is full-screen and shows it again when you leave
  full-screen. Turn it off in the settings window, or with `spidereko -nohidefs`.
* **"spidereko is already running".** That is intended - only one spider runs. `spidereko -stop` stops it.
* **How do I open the settings of the portable AppImage (no tray, no menu entry)?** Double-click the
  AppImage **again** while the spider is running - the running spider opens its settings window.
  (From a terminal, use `spidereko -settings`; a plain `spidereko` there only tells you it is running.)
* **Build error in `c/`.** One of the four `-dev` packages is missing; install them as shown above.


## License

[MIT]
([LICENSE](https://github.com/saimum10/spidereko?tab=MIT-1-ov-file))
