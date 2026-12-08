# AGENTS.md: orientation for AI agents and new contributors

DeckReader is a controller-driven EPUB reader for the Steam Deck and
SteamOS game mode, companion to DeckVideoPlayer
(`../DeckVideoPlayer`, github.com/nicocarbone/DeckVideoPlayer). It is
**C++17 + crengine-ng (book engine) + SDL3**, shipped as a Flatpak. Read
`REQUIREMENTS.md` and `docs/ARCHITECTURE.md` before changing anything
non-trivial.

## Where things are

| Need to change… | Look at |
|---|---|
| Library screen (rows, header, hints, covers) | `src/library_screen.cpp` |
| What the library lists, sorting, titles | `src/library.cpp`, `src/metacache.cpp` |
| Reader: navigation, HUD, scrub, bookmarks, drawers | `src/reader_screen.cpp` |
| Links and footnotes (D35) | `src/links.cpp` (rules), `src/book_links.cpp` (finding them in the book), `src/reader_screen.cpp` (highlight, note panel, going back) |
| How settings reach the book (props, CSS overrides) | `src/book.cpp` (`Book::configure`, `make_css`) |
| Reading settings, themes, fonts, labels | `src/settings.cpp` |
| Menus/drawers component (rows, section headers) | `src/menu.cpp` |
| Drawing primitives, glyphs, icons, interface colours (teal accent, D20) | `src/ui.h` (`UiTheme`), `src/ui.cpp`, `src/canvas.cpp`, `src/text.cpp` |
| Button → action mapping | `src/input.cpp` |
| Main loop, routing, toasts, timers | `src/app.cpp` |
| About screen | `src/about.cpp` |
| Keeping the screen awake while reading | `src/keepawake.cpp` (app side), `helper/deckreader-keep-awake.c` (D-Bus) |
| wallabag articles (sync, Articles source) | `src/articles.cpp` (app side), `src/wallabag.cpp` (API, pictures, background thread), `src/epubwrite.cpp` (the article EPUB), `src/http.cpp` (libcurl), `tests/fake-wallabag.py` |
| Math in articles (TeX → MathML, Temml in QuickJS, D36) | `src/texmath.cpp`; the math font and Temml are the manifest's `stix-math` and `temml` modules |
| Wikipedia reading lists (D37) | `src/wikipedia.cpp` (lists API, cleaning Parsoid's HTML), `src/articlesync.cpp` (shared with wallabag: plan, pictures, thread), `tests/fake-wikipedia.py` |
| Saving (state.json), atomic writes | `src/state.cpp`, `src/fsutil.cpp` |
| EPUB archive checks | `src/epubguard.cpp` |
| config.ini | `src/config.cpp`, `data/config.ini`, `docs/CONFIGURATION.md` |
| Flatpak, dependency pins, engine patches | `packaging/flatpak/io.github.nicocarbone.DeckReader.yml`, `patches/` |
| CI, releases (bundle, installer archive, GPL source archive, release text) | `.github/workflows/build.yml`, `scripts/make-source-archive.py`, `scripts/release-notes.sh`, `docs/DEVELOPMENT.md` §6 |
| Steam integration | `scripts/install-steamos.sh`, `scripts/steam_shortcut.py` (shared with DeckVideoPlayer), `packaging/steam/`, `tools/make-artwork.py` |

Reasons behind each choice: `docs/DECISIONS.md` (add an entry when you make
a new one; cite it as Dn in comments). What comes next: `docs/ROADMAP.md`.

## Commands

```sh
scripts/dev-build.sh                       # build deps + app inside the SDK → .dev/app
scripts/dev-run.sh                         # run in a window (books: .dev/sample_ebooks)
tests/run.sh                               # all tests (must stay green)
tools/headless-run.sh -- "idle; shot:/tmp/lib.png; quit"   # screenshot, no display
W=3840 H=2160 tools/headless-run.sh -- "..."               # at TV size
BACKEND=gamescope tools/headless-run.sh -- "..."           # headless gamescope
scripts/build-flatpak.sh [--install]       # dist/DeckReader.flatpak
tools/make-screenshots.sh                  # README screenshots (public-domain books)
MODE=flatpak tools/headless-run.sh -- "..."                # test the installed Flatpak
```

Everything builds and runs inside `org.freedesktop.Sdk//26.08`
(`scripts/sdk-run.sh`); install nothing on the host.

Visual changes: take screenshots at 1280×800 **and** `W=3840 H=2160` and
look at them before finishing.

## Rules of the codebase

- **No work while idle** (battery): the loop waits for events; a timer runs
  only while something needs it; frames are drawn only on change (D1).
- **Consistency with DeckVideoPlayer**: same buttons for shared actions
  (D8), same look (colours, Inter, pills, hint bar, drawers), same packaging
  and installer. If you change a button, update the hint bars, the
  requirements table (§5.1) and D8.
- Positions are crengine XPointers, never page numbers (layouts change).
- Every write of user data goes through `write_file_atomic` (D6).
- Books are untrusted input: every file goes through `check_book_file`
  first (D5), and crengine-ng is patched so the sizes checked are the sizes
  read (D22). Hostile fixtures: `tests/make-hostile-epubs.py`.
- The network is used only on the user's request (wallabag, D31), from
  the articles thread, which never touches app state: it reports a result
  that the main thread applies.
- Menus may be closed from their own callbacks: use `App::pop_menu` /
  `close_menus`, never destroy a menu directly (D18).
- New pure logic gets unit tests in `tests/unit_tests.cpp`.
- Every config key: `src/config.cpp`, the `data/config.ini` template and
  `docs/CONFIGURATION.md`.
- Dependency versions live only in the Flatpak manifest; adding or
  upgrading one: update `THIRD_PARTY_NOTICES.md`.
- Don't touch the user's real `~/.config/deckreader` or Steam files in
  tests: the dev and headless runs use `.dev/`; `steam_shortcut.py` is
  tested against a fake `HOME`.
- `.dev/sample_ebooks` holds the owner's books for testing: never commit
  them or their contents. Published pictures come from public-domain books
  (`tools/make-screenshots.sh`).

## Current state (2026-12-07, v0.5.1 released)

- First version written and tested headless (offscreen and gamescope, at
  1280×800 and 4K) with nine real EPUBs (Spanish and English): all open
  (first open 0.1–0.25 s on the dev PC, reopen ~25 ms from the cache).
- Idle reading: ~0% CPU. Memory: ~88 MB private on the dev PC (NVIDIA);
  not yet measured on a Deck.
- Flatpak bundle builds (4 MB since the math font and Temml) and runs
  (`MODE=flatpak`).
- First tried by the owner on a Steam Deck OLED (2026-11-17, test1):
  reported font changes moving the position / not applying (fixed: anchor
  and font bias, D14), no visible effect of subpixel modes (expected; D21),
  too-subtle sepia and too-similar blue (D20). The rest of the on-device
  checklist (docs/DEVELOPMENT.md §7) is still open.
- First audit (ISSUES.md, Gemini) reviewed in D22: fixed except BUG-1 and
  BUG-2 (measured/verified not to happen) and three minor declines.
  crengine-ng now carries seven patches (`patches/`; the sixth from the
  second audit, D32; the seventh, colours that follow a theme change,
  from the math work, D36).
- After test3: recently read books on the start screen (D23), optional
  progress line (D24), margins right from the first layout (D25).
- Release preparation: README rewritten for users and search engines,
  with screenshots from Standard Ebooks books (`tools/make-screenshots.sh`);
  they exposed "↩?" back-links and invisible line art on dark themes, both
  fixed in crengine (D26).
- Public on GitHub (github.com/nicocarbone/DeckReader); CI and the release
  workflow (D27) are in place; v0.1.0 released on 2026-11-18 (GitHub
  release made by CI from the tag).
- v0.2.0 released on 2026-11-18: the screen stays awake while reading
  (D28; confirmed on the owner's Steam Deck with test bundle
  v0.2.0-test1), and a complete About screen, also in the reading menu
  (D29).
- v0.3.0 released on 2026-11-21: web articles from wallabag (D31),
  tested against a fake server (unit tests, headless runs) and against
  wallabag.it with the owner's account (headless, dev PC), and confirmed
  on the owner's Steam Deck with test bundle v0.3.0-test2. Second audit
  (ISSUES.md, Gemini) reviewed in D32: most items fixed (pictures only
  from the internet, Substack-style srcset, paging, Stop updating), the
  rest declined with reasons.
- v0.3.1 released on 2026-11-21: Mark as read / unread in the library
  menu (D34), tested with unit tests and headless runs and confirmed on
  the owner's Steam Deck with test bundle v0.3.1-test1.
- v0.3.2 released on 2026-11-23: math in articles (D36), tested with
  unit tests, a fake-server sync and the owner's wallabag article with 30
  formulas (headless, 1280×800 and 4K), and confirmed on the owner's
  Steam Deck with test bundle v0.3.2-test1.
- v0.4.0 released on 2026-11-23: Wikipedia reading lists (D37), tested
  with unit tests, a fake-server sync, three real pages and the owner's
  account (16 lists, 5 newest articles with their pictures; headless,
  1280×800 and 4K), and confirmed on the owner's Steam Deck (test bundles
  v0.4.0-test1 to test3; test2 added a folder per list). Third audit
  (ISSUES.md, Gemini) reviewed in D38: most items fixed, the rest
  declined with reasons.
- v0.5.0 released on 2026-12-07: footnotes and links (D35), tested with
  unit tests on generated books (hostile ones too), every screen of the
  nine sample books and real Wikipedia articles (headless, 1280×800 and
  4K), and confirmed on the owner's Steam Deck (test bundles v0.5.0-test1
  and test2). Fourth audit (ISSUES.md, Gemini) reviewed in D39: nearly
  everything fixed, the rest declined with reasons.
- v0.5.1 released on 2026-12-07: OpenDyslexic and Lexend, letter spacing,
  text colour, and `<code>` inside sentences (D40), tested with unit tests
  and headless runs (1280×800 and 4K), and confirmed on the owner's Steam
  Deck with test bundle v0.5.1-test1.
- Next: the Calibre library over OPDS (v0.6), Google Drive folders
  (v0.6.x), feeds (v0.7), the on-screen keyboard (v0.8), whole wikis
  offline from Kiwix's ZIM files (v0.9); maybe later, Calibre's wireless
  device connection.
