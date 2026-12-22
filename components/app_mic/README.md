# app_mic

The device's sound source. `app_mic_start()` opens the board's ES8311 codec
through the BSP (48 kHz, 16-bit, both I2S slots, input gain `MIC_GAIN_DB`) and
starts one task that reads 10 ms blocks, A-weights each slot with `app_level`
and feeds the louder slot's mean square to the meter. The first 300 ms are
skipped so the codec's start-up thump does not set the maximum.

```c
ESP_ERROR_CHECK_WITHOUT_ABORT(app_mic_start());
app_level_reading_t reading;
app_mic_state_t state = app_mic_read(85, &reading);   /* any task */
app_mic_reset();                                       /* Max and Avg */
```

**Calibration.** `CAL_OFFSET_DB` is the dB SPL that a full-scale A-weighted
signal stands for at `MIC_GAIN_DB`. It was set by comparing with a phone sound
meter app, so readings are an estimate. Change both together.

## Contracts

- **Ownership and threading:** the task owns the codec, PCM buffer and
  filters. The meter is shared with readers under a mutex held only for a copy
  or one update. `app_mic_read` and `app_mic_reset` may be called from any task.
- **States:** `STARTING` until the first level, then `RUNNING`; `FAILED` when
  the codec could not be opened, or after about half a second of read errors
  (it returns to `RUNNING` when reads work again).
- **Errors:** `app_mic_start` returns an error and starts no task when the
  codec cannot be created, opened or set, or the task cannot be created; it
  may be called only once. Nothing is torn down: the service runs until reboot.
