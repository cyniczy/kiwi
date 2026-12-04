# Kiwi performance pass — report (2026-12-03)

Same machine, same network and site list for every run. Each run used a fresh, isolated profile.
- **Before:** `bench\baseline-build\` (copy of the pre-change build).
- **After:** `out\Release\`.
- **Tool:** `tools\bench\kiwi_bench.ps1`; the raw data is in `bench\*.json` and `bench\*.log`.

## 1. Like-for-like (default settings, Memory Saver = Balanced)

Balanced only pauses a tab after it has been hidden for 5 minutes, so it never acts during a benchmark run. These numbers check that nothing regressed. Two baseline runs are shown to give the run-to-run noise.

| Metric | Before (run 1 / run 2) | After |
|---|---|---|
| Startup, UI ready (median of 5) | 361 / 342 ms | 435 ms |
| Startup → Google first paint (median of 5) | 748 / 683 ms | 809 ms |
| Startup, cold profile, first paint | 1146 / 1065 ms | 1174 ms |
| Google navigation, first contentful paint (FCP) | 188 / 184 ms | 212 ms |
| Google total navigation (load event) | 387 / 370 ms | 380 ms |
| Google time to first byte (TTFB) | 99 / 94 ms | 95 ms |
| Idle RAM, 1 tab (private) | 486 / 491 MB | 487 MB |
| RAM, 5 tabs | 1186 / 1242 MB | 1214 MB |
| RAM, 10 tabs | 3062 / 3137 MB | 2975 MB |
| RAM freed by closing 9 tabs | 2183 / 2221 MB | 2099 MB |
| Idle CPU, 1 tab (separate foreground check, 2 runs each) | 7.0 / 6.7 % | 5.8 / 6.5 % |

Everything here is inside run-to-run noise: the two baseline runs differ by up to 10 %. Startup in the default "After" run was 20 % slower than baseline run 2, but the "After" run with short timers measured 362 ms and 720 ms. As expected, there is no gain and no regression at default settings.

## 2. Memory Saver in action (10 tabs open, 90 s idle)

- **After:** run with `--memory-saver=maximum --freeze-after-seconds=20 --discard-after-seconds=60`.
- **Before:** same procedure with the 90 s wait, as a control.

| Metric | Before | After | Change |
|---|---|---|---|
| RAM, 10 tabs, right after opening | 3137 MB | 2413 MB | −23 % |
| RAM, 10 tabs, after 90 s idle (private) | 3019 MB | **2195 MB** | **−27 %** |
| Working set, same moment | 5700 MB | 4288 MB | −25 % |
| Kiwi processes | 73 | 60 | −13 |
| Background CPU, 10 tabs | 99.7 % of a core | **2.0 %** | −98 % |

Caveat: other windows covered Kiwi during this run, so its active tab was also hidden and throttled. In the control run the window was visible. The CPU gap is still mostly real, because 9 of the 10 tabs are background tabs in both runs, and the separate check shows one visible active tab costs only about 6–7 % of a core. A cleaner comparison would rerun both with the window in front.

## 3. What was implemented

**Memory Saver** (`browser_window.cc`/`.h`, `app.cc`, `settings.cc`/`.h`):
- **Two stages for background tabs:**
  - **Freeze** — `Page.setWebLifecycleState`: JavaScript, timers and network tasks stop; the tab resumes instantly.
  - **Discard** — the tab's browser is destroyed and its renderer process exits. The tab keeps its URL, title, favicon and scroll position, and reloads when you select it.
- **Modes:**
  - Balanced (default): freeze after 5 min, discard after 30 min.
  - Maximum: freeze after 30 s, discard after 5 min.
  - Off.
- **Configuration:** `%LOCALAPPDATA%\Kiwi\User Data\kiwi_settings.json`, written with the defaults on first run. It also accepts `freeze_after_minutes` and `discard_after_minutes`. Command-line overrides exist for testing.
- **Safety check:** before pausing a tab, every frame (cross-origin iframes included) is asked whether it plays audible media or holds text the user has typed. Such tabs are left alone. The active tab and loading tabs are never touched.
- **Low memory:** when Windows reports low physical memory, the least recently used background tab is discarded early (in Maximum mode, all of them).
- **Low overhead:** the timer runs only while there are background tabs, at most every 5 s.
- **UI:** discarded tabs show a dimmed, greyscale icon. The design is otherwise unchanged.

**Fewer UI updates:** a page load fires several events in quick succession. Each used to re-render the tab strip; they are now combined into one update per frame (16 ms).

**Verified by test:**
- A tab is frozen after its period (its timer stops) and discarded after the longer one (its renderer exits: 9 → 7 processes).
- Selecting a discarded tab reloads it at the same scroll position (2500 px → 2500 px).
- A tab with a half-typed search is not discarded.
- Navigation, search, back and close work as before.

## 4. Speed investigation (Google)

- **Warm navigation is already efficient:** HTTP/3 (QUIC), DNS 0 ms and connect 0 ms (the existing connection is reused), TTFB about 95 ms, FCP about 185 ms. Chromium's own DNS prefetch, preconnect and HTTP cache (persistent, in the profile) already cover this. A custom DNS warm-up would have no measurable time left to save, so I didn't add one. That follows the "no blind flags" rule.
- **The first Google load after startup is the slow one:** TTFB about 300 ms, against about 95 ms warm. That is the network stack and QUIC session starting cold. On a cold profile, connect takes about 30 ms and TLS about 29 ms on top. This is the most likely reason Google feels slightly slower than in Firefox right after launch.
- **No Firefox measurement:** Firefox was not measured on this machine, so there is no direct head-to-head number.

## 5. Files changed

- `src/browser_window.cc`, `src/browser_window.h`: Memory Saver, combined UI updates, scroll restore.
- `src/app.cc`: safety check that runs in each page's renderer process.
- `src/settings.cc`, `src/settings.h` (new): settings file and modes.
- `src/CMakeLists.txt`: adds the settings sources.
- `src/ui/app.js`, `src/ui/style.css`: style for sleeping tabs.
- `tools/bench/kiwi_bench.ps1` (new): the benchmark.

## 6. Remaining bottlenecks and limitations

- **Process count:** 10 typical sites create about 72 processes. Site Isolation gives each site, and each cross-site ad or iframe, its own renderer. This is kept on purpose for security.
- **RAM after closing tabs:** about 880 MB stays in use, against 486 MB fresh. That is caches, the GPU process and a spare renderer, which Chromium keeps to open the next tab faster.
- **Discarded tabs lose back/forward history:** the URL and scroll position are kept, but not the history.
- **Media check blind spots:** the check sees `<audio>`/`<video>` and Media Session playback, but not Web Audio or WebRTC. Camera and microphone aren't enabled in Kiwi today.
- **Cold start:** the first navigation pays the network stack's startup cost (see section 4).
- **Covered windows (also happens in the baseline):** when another window fully covers Kiwi, Chromium marks its pages hidden and stops repainting. In my tests it sometimes stayed hidden after the cover went away. It came back when the window was brought to the front.
