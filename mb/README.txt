MotionBlur opengl32.dll proxy - source (C, freestanding, no CRT)

Files
  main.c        Windows glue: proxy exports, IAT hooks (SwapBuffers, GetRawInput*), raw mouse, ini, hotkeys, F1 panel input
  mb_render.c/h Portable OpenGL part: blur pass, colour grade pass (sharpen / contrast / vibrance) + animated hologram panel (title text is TITLE in main.c)
  font_data.h   Generated font atlas (DejaVu Sans Mono)
  stubs_gen.c, exports.def   Generated proxy stubs/export table (from gen_assets.py)
  gen_assets.py, tools_exports.py   Generators (need the original opengl32.dll export list as orig_opengl32.dll)
  build.sh      Build with clang + lld-link (x86_64-pc-windows-msvc, no Windows SDK needed)
  test_gl.c     Linux/Mesa test harness for mb_render.c (xvfb-run)

Change the title text: edit TITLE in main.c. Panel key / blur slider range: PanelKey, SliderMax in MotionBlur.ini.

==== v4 (build 6) ====
Changes
  - Sharpen / Contrast / Vibrance removed (ini keys + panel rows). Replaced by ONE colour effect: the ReShade shaders
    "DPX/Cineon" (Loadus) and "Technicolor2" (Prod80 / CeeJay.dk) combined in a single pass (DPX first, then Technicolor2),
    with their original default settings built in. Panel row COLOR = overall strength (0% = off and no extra pass).
  - Panel: two sliders, BLUR and COLOR (about half the old width, hacker animation kept).
  - MotionBlur.ini is now OPTIONAL. Without it the dll uses built-in defaults, writes no log and creates no files; panel
    changes then only last for the session. With the ini next to the dll, settings are read from it and the BLUR / COLOR
    sliders are saved back to it. Key: Color=0.7 (0..1).
  - Order of passes: blur -> colour (DPX + Technicolor2) -> frame blending -> panel.
Tests
  test_smooth.c compares the GPU result of the colour pass with a CPU transcription of the two HLSL shaders (16 cases).

==== v3 (build 5) ====
Changes
  - F7 / F8 (blur down / up) removed, together with IntensityDownKey / IntensityUpKey and the +/- panel buttons. Use the panel sliders.
  - Panel is about half as wide (330 x 198 design units, text at half size) and has four sliders: BLUR, SHARPEN, CONTRAST, VIBRANCE.
    Click a row or drag its knob. Values are saved to MotionBlur.ini ~0.7 s after you let go. 0% = that effect is off.
  - Hacker animation: the panel unrolls when opened, the title is typed out with a blinking cursor, rows fade in one by one,
    falling code rain + scanlines + a sweeping bar run behind it, and short glitch bursts (colour-split title, tear band) happen every few seconds.
New colour grade (MotionBlur.ini, section [MotionBlur]; runs after the blur, one extra full-screen pass only while any of them is above 0)
  Sharpen=0.30    luma unsharp mask (4 taps), halo-limited.
  Contrast=0.20   soft S-curve around mid grey: no clipping, darks get darker and lights lighter.
  Vibrance=0.35   boosts muted colours more than already saturated ones, so skin and sky stay natural while dull scenes come alive.
  Toggle everything (blur + grade) with ToggleKey (F10); reload the ini with ReloadKey (F9).
Tests
  test_smooth.c now also checks sharpen, contrast, vibrance and the animated panel (frame dumps d0..d3.ppm).

==== v2 (build 4) ====
Fixes
  - Re-entry guard is now per thread (TLS) and only one thread renders the effect at a time (the effect keeps global state).
  - GL context slots are recycled (least recently used) instead of the effect dying after 8 contexts.
  - Module scan rebuilds its "seen" list every pass (DLLs that unload/reload are patched again) and validates the PE headers.
  - ini is no longer written on the render thread while dragging/key-repeat (written ~0.7 s later).
  - Mouse smoothing is frame-rate independent (exp falloff instead of dt/smooth).
  - Panel hint line is built from the configured keys (it used to say F7/F8 even after you changed them).
  - mb_render: bogus error-drain loop on init failure fixed, saved GL state zero-initialised, blend func restored when
    glBlendFuncSeparate is missing, effect shader falls back to constant loop bounds on picky drivers.
New smoothness features (MotionBlur.ini, section [MotionBlur])
  TemporalBlend=0.30   frame blending with the previous frame, frame-rate independent. 0 = off, max 0.9. Toggle in game: SmoothKey (F6).
  Dither=1.0           per-pixel jitter of blur taps: removes the stepped "ghost copies" at fast mouse movement. 0 = old look.
  VSync=-1             -1 leave the game's setting, 0 off, 1 on, 2 half rate (uses wglSwapIntervalEXT).
  FpsLimit=0           0 = off. Otherwise a precise frame limiter (sleep + spin) for even frame pacing.
  SmoothKey=117        VK code of the frame-blending toggle.
Tests
  test_gl.c      original harness (blur + panel + state restore)
  test_smooth.c  temporal blend / jitter / state-canary checks, run: xvfb-run ./test_smooth [core] [120]
