# Sound Meter

A dot-matrix sound level meter for ESP-Mosaico. It listens with the board's
microphone and shows how loud it is around you, in dB(A), on two screens you
swipe between:

- **Live**: a ring of 60 dots from 30 dB (bottom left) to 110 dB (bottom right)
  fills up to the current level; a single dot holds the loudest moment for 2
  seconds. A small orange mark on the outside shows the warning level. In the
  middle: the level, a word for it ("Quiet", "Conversation", "Busy street",
  "Loud"...) and the maximum and average since start. Tap the number to start
  the maximum and average again.
- **Last 2 min**: a dot chart with one column per 5 seconds, showing the
  loudest level in each, and how long the sound was over the warning level
  ("15 s over 85").

At or above the warning level (85 dB unless you change it) the number, the
word "Too loud" and that end of the ring turn orange, and the board gives a
short double buzz, again every 5 seconds while it stays loud. Swipe up from the
bottom edge for Settings: **Warn at** (60 to 100 dB in 5 dB steps),
**Vibrate** (the buzz; shown off when haptics are off in Vibe Mode),
**Auto-rotate** and **Dim screen**, which work as in Weather Dots.

**Not a calibrated instrument.** The reading uses the standard A-weighting and
Fast (125 ms) time weighting, but the microphone and its gain are not
calibrated against a reference, so treat the numbers as a good estimate (a few
dB either way), like a phone app. `CAL_OFFSET_DB` in
[`app_mic.c`](components/app_mic/app_mic.c) sets the calibration.

Designs: [`sound-mockup.png`](docs/design/sound-mockup.png) (approved design);
simulator captures: [`sim-pages.png`](docs/design/sim-pages.png) and
[`sim-states.png`](docs/design/sim-states.png).

**Platform:** an app for **ESP-Mosaico**, a round-screen device built on Espressif's
**ESP32-S31** chip. It uses the board's microphone (ES8311 codec) and vibration
motor; no network.

**Build:** this project builds only inside the
[ESP-Mosaico Vibe workspace](https://github.com/esp-mosaico/esp-mosaico-vibe).
Clone it into the workspace's `projects/` folder as `sound_meter`:

```sh
git clone https://github.com/miladnayebi/sound-meter.git projects/sound_meter
```

The commands below then run from the workspace root.

Created with `python mosaico.py project init` from the Hello World template.
The same GSP scene and portable C UI run on PC and ESP-Mosaico.

```sh
python mosaico.py project sim --project projects/sound_meter --interactive
python mosaico.py recover
python mosaico.py iris system-update --project projects/sound_meter
```

Run `recover` before the first install on a blank or unverified device.
Use `system-update` for new apps or changed resources/layouts. Use `app-update`
only for code changes with an identical full partition table and resources.

To add an Iris UART link, run from the generated project directory with ESP-IDF
activated:

```sh
idf.py -B build-uart -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.application.defaults;sdkconfig.uart.defaults" build
```

For USB Serial/JTAG, replace `uart` with `usj` in the build directory and overlay
filename. These optional overlays retain the default transports. UART uses the
UART0 console pins at 115200 baud. Separate build directories keep each generated
`sdkconfig` independent; changing defaults does not override an existing config.

Application components:

- `components/app_level`: portable sound-level math: A-weighting filter, Fast
  level, peak hold, maximum, average (Leq) and the 2-minute history.
- `components/app_meter`: portable meter UI behavior and private controller
  state: the live ring, the warning, the Last 2 min chart and the Settings drawer.
- `components/app_mic`: device microphone service: the ES8311 at 48 kHz on its
  own task, feeding the meter.
- `components/app_buzz`: the warning vibration, following the Vibe Mode
  haptics preference.
- `components/app_display`: BSP-to-GSP display and optional touch policy, and
  turning the picture at run time.
- `components/app_orient`: Auto-rotate: accelerometer, turn filter, saved setting.
- `components/app_screen`: brightness and screen timeout from Vibe Mode, dimming
  after the timeout and tap to wake.
- `main`: device startup, the Warn at and Vibrate settings, and dependency
  composition only.
- `components/app_meter/host`: desktop adapter and its separate CMake build,
  reusing the same controller and public header; excluded from the ESP32 build.
  The simulator has no microphone: it plays a synthetic tone through the same
  `app_level` math, after two minutes of made-up history.
  `SOUND_METER_SIM_PATTERN` (`calm`, `loud`, `ramp`) picks the level,
  `SOUND_METER_SIM_MIC` (`failed`, `starting`) the microphone state,
  `SOUND_METER_SIM_WARN` the starting Warn at, `SOUND_METER_SIM_HAPTICS=off`
  turns Vibe Mode haptics off, and `SOUND_METER_SIM_VIBRATE`,
  `SOUND_METER_SIM_ROTATE`, `SOUND_METER_SIM_DIM` `=off` start those settings
  off. `host/flow_check.json` is a scenario that taps reset, swipes both pages
  and changes every setting; `host/still.json` captures one screen.
- `components/app_meter/ui/main.json` and `ui/fonts/MosaicoDots.ttf`: scene and
  dot-matrix font, both generated by the scripts in `tools/dotfont/`
  (`make_meter_scene.py`, `make_dotfont.py`).
- `tools/mockup/make_mockup.py`: draws the design mockup.

`project sim` discovers a unique scene under `components/*/ui/main.json` (or the
older root `ui/main.json`). With multiple scenes, select one using `--scene PATH`,
relative to the project. This previews only that scene; omit `--scene` to run the
PC backend and its compiled application behavior.

Dependency direction is `main -> app_meter -> app_level/ESP-GSP`,
`main -> app_mic -> app_level` (plus the BSP audio codec),
`main -> app_buzz -> BSP motor`, `main -> app_orient/app_screen`, and
`main -> app_display -> BSP/ESP-GSP`. No application component depends on
`main` or on its sibling. Public headers live in `include/`; private state stays
in implementation files. Each component README includes its contract and usage.

Sound Meter reads no shared configuration and stores only its own settings
(namespace `sound_meter`). Vibe Mode's haptics preference is read, never
written. [`AGENTS.md`](AGENTS.md) carries the workspace conventions.

When adding behavior, keep `main` as a composition root. Add cohesive `app_*`
components only for independent responsibilities, declare public/private CMake
dependencies explicitly, and keep the graph acyclic. Avoid cross-module globals;
pass handles, context and value snapshots. Keep each public API comment within
three lines, describing its purpose and key preconditions/results. Put detailed
ownership, lifecycle, threading and timeout contracts in the component README;
document units and ranges beside fields.
Third-party dependencies retain upstream names. Pins and workspace overrides live
in `main/idf_component.yml` and the root CMake configuration. Apply local patches
in a dedicated dependency checkout and select it with `override_path`; never edit
`managed_components/` in place.

Projects created with older templates may need to register their local Iris
checkout explicitly so ESP-IDF trusts its `idf.py` extension. Before
`include("${MOSAICO_UTILS_ROOT}/mosaico-tools/cmake/mosaico_idf_project.cmake")`, add:

```cmake
set(MOSAICO_ESP_IRIS_ROOT "${MOSAICO_UTILS_ROOT}/ESP-Iris")
list(APPEND EXTRA_COMPONENT_DIRS "${MOSAICO_ESP_IRIS_ROOT}/components/esp_iris")
```

For a separate Iris checkout, set `MOSAICO_ESP_IRIS_ROOT` to its actual path,
matching `main/idf_component.yml`. Then run `idf.py reconfigure` in the activated
ESP-IDF environment and retry `mosaico.py iris system-update` from the workspace.

Git, editor and hook entry files stay at the root; format rules, project policy
and setup instructions live in `tools/quality/`. See its README to enable hooks.
The `tools/quality/policy.json` prefix rule checks local application component names.
Architecture and API semantics also require code review; formatter/static-analysis
success alone does not establish those contracts.
