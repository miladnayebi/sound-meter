# app_buzz

The warning vibration. `app_buzz_start()` reads Vibe Mode's board-wide
haptics preference once (partition `sysmeta`, namespace `vibe_prefs`, key
`haptics`, read-only; missing means on). Only when it is on does it start the
BSP motor at 80% strength and one task; `app_buzz_pulse()` then asks that task
for a short double buzz (2 x 120 ms) without blocking. Requests that arrive
during a buzz are absorbed.

```c
ESP_ERROR_CHECK_WITHOUT_ABORT(app_buzz_start());
if (app_buzz_available()) {
    app_buzz_pulse();          /* any task */
}
```

## Contracts

- **Ownership and threading:** the task is the only user of the motor.
  `app_buzz_pulse` and `app_buzz_available` may be called from any task.
- **Errors:** with haptics off, `app_buzz_start` returns `ESP_OK` and
  `app_buzz_available()` stays false. A motor that fails to start returns its
  error, also leaving it false. Call once, after `nvs_flash_init()`; the task
  runs until reboot.
