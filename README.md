# Flipper Laser Ruler

Laser Ruler is a native Flipper Zero app for the [Adafruit VL53L4CD time-of-flight breakout (5396)](https://www.adafruit.com/product/5396). It shows live distance in millimeters and centimeters. Press OK to hold or release a reading and Back to exit. If the sensor is unavailable, check the connections and press OK to retry.

The default live mode uses a rolling median of up to seven valid readings and ignores display changes of 2 mm or less.

## Wire the breakout

On the Flipper, open **Laser Ruler**, press **Right**, then select **Wiring diagram** in Settings. Press **OK** on the pin diagram to see the JST-SH cable layout. Both views are available before the sensor is connected.

Shut down Flipper Zero and disconnect USB before wiring. Plug the JST-SH end of the [Adafruit STEMMA QT to male header cable (4209)](https://www.adafruit.com/product/4209) into either STEMMA QT connector on the breakout. Connect the male pins to the Flipper GPIO header.

Leave the plug inserted. Put the breakout sensor-side up and rotate the board flat until the cable exits toward you. Trace each wire from the plug to its loose end. This orientation works for either socket on the Adafruit 5396. [Adafruit board layout](https://github.com/adafruit/Adafruit-VL53L4CD-PCB/blob/main/Adafruit%20VL53L4CD.brd)

| Position at plug, left to right | Breakout signal | Flipper pin |
| --- | --- | --- |
| 1 | GND | 18 (GND) |
| 2 | VIN | 9 (+3.3 V) |
| 3 | SDA | 15 (C1/PC1) |
| 4 | SCL | 16 (C0/PC0) |

The two data lines use the external I²C bus at address 0x29. The app polls for readings, so no additional breakout pins are required. Remove the shipping film over the sensor before testing.

Power on the Flipper and open **Apps → GPIO → Laser Ruler**. Aim the sensor squarely at a flat, matte target around 100 mm away. Measure from the face of the sensor. Move the target and check that the reading follows. Press OK and move the target again to confirm that the displayed value holds.

[Flipper GPIO pinout](https://docs.flipper.net/zero/gpio-and-modules) · [Adafruit breakout pinout](https://learn.adafruit.com/adafruit-vl53l4cd-time-of-flight-distance-sensor/pinouts)

## Settings and calibration

From the live ruler, press **Right** to open Settings. Use **Up/Down** to select a row. **Left/Right** subtract or add 1 to the selected value. Hold either arrow to repeat. **OK** opens the numeric keyboard for direct entry. Press **Back** from Settings to save, or hold **Back** to discard changes.

| Setting | Range | Default |
| --- | --- | --- |
| Offset added to each reading | −100 to +100 mm | 0 mm |
| Sensor time per reading | 10 to 200 ms | 50 ms |
| Measurement mode | Median, Weighted, or Burst | Median |

Try 100 ms for steadier raw readings. Longer measurements give the sensor more time to gather light and take longer to respond to movement. Settings are saved on this Flipper and restored after restarting.

Select **Mode** and use **Left/Right** to choose a measurement mode. Press **Back** to save.

- **Median** uses the middle of the recent readings and resists isolated spikes.
- **Weighted** uses a rolling arithmetic mean. It skips weak or noisy returns and gives readings with lower sensor-reported noise more weight.
- **Burst** shows a live median preview. Press **OK** and hold the target still while the app collects 20 usable readings at your configured reading time. It discards the two highest and two lowest readings, averages the rest, and rejects a burst with excessive spread or drift. The result shows the distance and the spread of the retained readings. Press **OK** to repeat or **Back** for the live preview.

1. Set a flat, matte gray target exactly 100 mm from the sensor face. Hold the sensor and target steady, square to one another, and use dim indoor lighting.
2. Open **Settings → Calibrate at 100 mm**, then press OK to collect 20 valid readings.
3. Review the proposed correction. Press OK to save it to this Flipper's microSD card or Back to discard it.

The calibration replaces the manual offset with the proposed value. Check it at another known distance, such as 150 mm, to see whether it helps in your setup. To clear it, set **Offset** to 0 in Settings.

## Build and install

Run `make test` on a computer with a C compiler. Choose the FAP that matches your firmware from the [latest release](https://github.com/andrian-vyslotskyi/flipper-laser-ruler/releases/latest). Use qFlipper to copy it to `apps/GPIO/` on the Flipper's microSD card.

For local builds, install [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) and run the SDK update and build commands from [the workflow](.github/workflows/build.yml). Use separate `UFBT_HOME` directories for the two firmware SDKs.

After a pull request merges into `main`, GitHub Actions publishes a release if the host tests and all firmware builds pass and the version in `application.fam` is new. For the next release, update `fap_version` in the pull request.

If GitHub misses a merge event, run **Build Laser Ruler** from the Actions tab with `main` selected. The workflow rebuilds all targets and only publishes from a merged pull request.

### Source layout

- `src/app/` runs the Flipper app and draws the interface. `src/app/ui/` contains the numeric keyboard adapter.
- `src/measurement/` handles smoothing, Hold, and calibration math.
- `src/sensors/vl53l4cd/` handles I²C communication and ranging.
- `src/settings/store/` loads and saves settings on the microSD card.
- `tests/` contains the host tests.

The sensor driver includes code adapted from STMicroelectronics' VL53L4CD ULD. See [the driver license](licenses/LICENSE-VL53L4CD.txt).
