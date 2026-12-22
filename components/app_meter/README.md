# app_meter

Draws Sound Meter: the live page (ring of 60 dots from 30 to 110 dB, peak dot,
warning mark, level, word, Max and Avg), the too-loud warning, the Last 2 min
chart and the Settings drawer. It is the same controller on device and Host. It
depends only on the public ESP-GSP API, `app_level` (reading type and level
words) and the bindings generated from `ui/main.json`; it never imports the
codec, motor, BSP, FreeRTOS or `main`. Where the sound comes from is the
caller's business: it passes an `app_meter_source_t`.

```c
const app_meter_source_t source = {
    .read = read, .reset = reset, .buzz = buzz,
    .warn_get = warn_get, .warn_set = warn_set, .vibrate_allowed = vibrate_allowed,
    .vibrate_get = vibrate_get, .vibrate_set = vibrate_set,
    .rotate_get = rotate_get, .rotate_set = rotate_set,
    .dim_get = dim_get, .dim_set = dim_set, .ctx = ctx,
};
app_meter_handle_t meter = NULL;
esp_gsp_err_t err = app_meter_create(ui, &source, &meter);
/* If err == ESP_GSP_OK, keep ui, ctx and meter alive while GSP dispatches. */
```

## Behavior

- **Refresh.** A 100 ms UI timer calls `read` and redraws the live page; the
  Last 2 min page is redrawn once a second. Every setter caches its last value,
  so an unchanged frame sends nothing to GSP.
- **Ring.** Dots up to the level are lit, plus the peak dot; lit dots at or
  above Warn at are orange. One of nine marks (60..100 dB) shows Warn at.
- **Warning.** Orange from Warn at until the level drops more than 2 dB below
  it. Entering it calls `buzz`, and again every 5 s while it lasts, when the
  Vibrate setting is on and `vibrate_allowed` is true.
- **No level.** Before the first reading the number shows "--" with "Starting",
  or "No microphone" when the source reports `failed`.
- **Reset.** A tap on the number calls `reset` (Max and Avg start again).
- **Last 2 min.** 24 columns of 5 s, 12 rows from 40 to 100 dB, filled from the
  bottom to the loudest level in each column (the bottom dot lights for any
  data); rows at or above Warn at are orange. Under it: "Nothing over 85",
  "15 s over 85" or "1 min 5 s over 85".
- **Settings.** Swipe up from the bottom edge. Warn at steps 5 dB within
  60..100 and redraws both pages; each switch calls its `*_set` and keeps the
  old value when the source refuses. With `vibrate_allowed` false the Vibrate
  row shows off with "Off in Vibe Mode" and ignores taps.

## Contracts

- **Ownership and threading:** the controller owns its private state and
  timer; it runs only on the GSP UI loop. Every source callback runs there too
  and must return quickly; the source is copied, `ui` and `source->ctx` are
  borrowed and must outlive the controller.
- **Errors:** `create` returns `ESP_GSP_ERR_INVALID_ARG` for a NULL argument or
  callback and `ESP_GSP_ERR_NO_MEM` on allocation failure, and rolls back. Setter
  and timer errors are kept in `last_error` for diagnostics; drawing continues.
- **Lifetime:** `destroy` stops the timer and detaches events before freeing;
  quiesce dispatch first.

Generated: `ui/main.json` and `meter_tables.h` come from
`tools/dotfont/make_meter_scene.py`; `ui/fonts/MosaicoDots.ttf` from
`tools/dotfont/make_dotfont.py`. Edit the scripts, not the outputs.
