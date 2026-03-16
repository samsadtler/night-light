# Night Light

A Particle Argon battery-powered night light that uses a photoresistor on A2 to detect ambient light and control an LED on D7.
The firmware uses low-power sleep cycles and hysteresis thresholds to reduce flicker and conserve battery life.

## Debugging (Serial + Cloud)

The project includes optional tuning/debug features that can be enabled in firmware:

- In `src/night-light.cpp`, set `ENABLE_TUNING_FEATURES = true`.
- Rebuild and flash the device.

### Serial Debugging

Start the serial monitor:

```bash
particle serial monitor --follow
```

When tuning is enabled, the device prints loop status including LED state, dark/bright state, and photoresistor reading.

Serial commands:

- `status`
- `cloud on`
- `cloud off`
- `help`

### Cloud Debugging

When tuning is enabled, a cloud function is registered:

- Function name: `statusCtrl`

Function arguments:

- `on` or `start` to enable periodic cloud status publishing
- `off` or `stop` to disable periodic cloud status publishing
- `now` to publish one immediate status update

Example:

```bash
particle call <device_name> statusCtrl now
```

Periodic status events are published as `night_light_status` every 10 seconds while cloud streaming is enabled.
