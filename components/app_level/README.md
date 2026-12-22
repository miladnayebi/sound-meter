# app_level

Portable sound-level math for Sound Meter, shared by the device and the
simulator. No I/O, no allocation and no locking.

```c
app_level_filter_t filter;
app_level_filter_init(&filter, 48000);
app_level_meter_t meter;                       /* about 1.3 KB */
app_level_meter_init(&meter, SPL_OFFSET_DB);
/* per block of samples scaled to -1..1 */
float ms = app_level_filter_block(&filter, samples, count);
app_level_meter_add(&meter, ms, block_ms);
/* for the screen */
app_level_reading_t reading;
app_level_meter_read(&meter, warn_db, &reading);
```

## Behavior

- **A-weighting:** the IEC 61672 analog weighting mapped to three biquads with
  the bilinear transform, gain 1 at 1 kHz. At 48 kHz it is within 0.1 dB of
  the standard's table up to 2 kHz and 0.6 dB at 8 kHz; it reads 2.6 dB low at
  12.5 kHz (inside the standard's tolerance there).
- **Level:** Fast time weighting (125 ms) of the A-weighted mean square, as dB
  SPL = 10 log10(mean square) + `offset_db`. The offset is the calibration:
  the dB SPL a full-scale (RMS 1.0) signal would read.
- **Peak:** the highest level, held 2 s, then falling 20 dB/s to the level.
- **Max / average:** since start or `app_level_meter_reset()`; the average is
  the energy average (Leq), not the mean of dB values.
- **History:** one level every 100 ms for 2 minutes (1200 bytes). A reading
  gives the loudest level in each 5 s column, oldest first (0 = no data yet),
  and the seconds at or above the caller's warning level.
- Every displayed value is whole dB, clamped to 20..120; silence, clipping and
  NaN input cannot produce out-of-range values.

## Contracts

- **Ownership and threading:** plain structs owned by the caller; nothing is
  shared. A caller reading from another task must hold its own lock.
- **Errors:** `app_level_filter_init` refuses rates outside 8..192 kHz. Other
  functions ignore NULL pointers and invalid block lengths (0 or over 1 s).

## Test

`test/test_app_level.c` runs on the host:

```sh
cc -Iinclude test/test_app_level.c app_level.c -lm -o /tmp/test_level && /tmp/test_level
```

It checks the A-weighting curve against the IEC table, the Fast decay, the
peak hold and fall, the energy average, the history columns, the warning time
and clamping.
