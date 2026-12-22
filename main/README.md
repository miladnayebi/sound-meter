# main: device composition root

Initializes NVS and Iris, starts Recovery, loads the Warn at and Vibrate
settings, starts the microphone (`app_mic`) and vibration (`app_buzz`), loads
the UI bundle, prepares the display, starts GSP, Auto-rotate and screen
dimming, and attaches the meter controller, in that order. It contains no
input handling, measurement or drawing rules and exports no headers.

Settings live in NVS namespace `sound_meter` (shared with `app_orient` and
`app_screen`): `warn` (u8, dB; `app_meter` falls back to 85 for anything outside
60..100 in 5 dB steps) and `vibrate` (u8, default 1). They are read once at
startup and written only from the UI loop when the user changes them; a failed
write keeps the old value on screen.

Private dependencies: `app_buzz`, `app_display`, `app_meter`, `app_mic`,
`app_orient`, `app_screen`, Iris, Recovery, bundle loading, screen mirroring,
NVS and logging. Central dependency pins/overrides live in `idf_component.yml`.

ESP-IDF invokes `app_main()` once in task context; it returns after startup.
Its private composition context retains only owned opaque handles; the
UI/controller lifetime extends until reboot. A microphone that fails to start
leaves the UI showing "No microphone"; a motor that fails leaves the Vibrate
setting shown off. Bundle or display initialization failure leaves Recovery
reachable; other unrecoverable initialization errors use ESP-IDF's error-check
policy. Build/run the project through the workspace launcher described in the
root README.
