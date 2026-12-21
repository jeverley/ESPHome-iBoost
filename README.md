# ESPHome iBoost

[!["Buy Me A Coffee"](https://www.buymeacoffee.com/assets/img/custom_images/orange_img.png)](https://www.buymeacoffee.com/jeremys)

Monitor and control a Marlec iBoost+ solar immersion controller from Home Assistant, using an ESP32 or ESP8266 with an 868 MHz CC1101 radio.

This is version 2. It uses the CC1101 component built into ESPHome (2026.12 or later) in place of the bundled Arduino driver, so it runs on any ESP32 with the ESP-IDF framework as well as on the ESP8266. Version 1 is kept under the `v1` tag; see [Staying on version 1](#staying-on-version-1).

## What you get

| Entity | What it shows or does |
|---|---|
| Power | Power the iBoost is diverting to the immersion, in W |
| Import | Grid import seen by the sender, in W |
| Today, Yesterday, Last 7 days, Last 28 days, Total | Energy diverted, in Wh |
| Mode | Heating by solar, manual boost, tank hot, heating off or overheat |
| Warning | Shows when the sender's battery is low |
| Boost time remaining | Minutes left on a manual boost |
| Boost, Cancel boost | Start a manual boost for the boost time, or end one |
| Boost time | Length of a manual boost, 0 to 120 minutes in steps of 15 |
| Inhibit | Stops diversion while on (see [Inhibit](#inhibit)) |
| Signal strength, Signal LQI | Reception quality of the last packet (diagnostic) |
| Frequency offset, Frequency correction | Automatic tuning at work (diagnostic) |

## Hardware

Any board with a CC1101 868 MHz radio where the radio's GDO0 pin is wired to the ESP. GDO0 tells the ESP that a packet has arrived. Make sure the module is the 868 MHz version; 433 MHz modules perform poorly at 868.

Each supported board has a ready-made config in `boards/`:

| Board | Config | Notes |
|---|---|---|
| Elecram sub-GHz bridge (ESP32-C6) | `boards/elecram-c6.yaml` | Ready made, every pin wired. Blinks its LED for each packet |
| ESP32 devkit with a CC1101 module | `boards/esp32-devkit.yaml` | Wiring is in the file |
| Wemos D1 mini (the original build) | `boards/d1-mini-gdo0.yaml` | Needs GDO0 wired to D1, see below |

### Original D1 mini builds

The original build left GDO0 unconnected, because the v1 firmware asked the radio for packets over SPI instead. ESPHome's driver waits for GDO0, so a D1 mini build needs one extra wire from the CC1101's GDO0 to D1 to run version 2. The existing link between MISO and D2 can stay; it is not used.

A software way to avoid the extra wire, using the MISO pin's second job as a signal pin, is being looked at. Until then, builds without the wire can stay on version 1.

## Installing

1. Copy the config for your board from `boards/` and the `common` folder next to it, or point `packages` at this repository.
2. Create a `secrets.yaml` from `secrets.yaml.example`.
3. Run `esphome run <board>.yaml`, or add the config to the ESPHome dashboard.

Everything shared between boards, including the radio settings and the entities, lives in `common/iboost.yaml`. To rename or leave out entities, edit that file or override them in your board config.

## Automatic tuning

Cheap CC1101 modules often have crystals that are slightly off frequency, which used to mean editing hex values or swapping the crystal to get good reception. The radio measures how far off each packet is, so version 2 averages those measurements and corrects the frequency by itself. The correction is saved, so it survives a restart.

Watch the Frequency offset and Frequency correction diagnostic sensors to see it settle; the offset should end up within a couple of kHz. To turn it off, set `auto_tune: false` under `iboost:`, and the radio stays on the `frequency` given there.

## Inhibit

When Inhibit is on, the ESP answers every reading from the clamp sender with a copy that carries no current samples. The iBoost acts on the most recent reading, so it sees no export and stops diverting. This is useful for pausing diversion during paid export periods, for example from an automation that watches export rates or a battery's export window. Normal diversion is unaffected while it is off, and it is always off after a restart.

## Packet types

When debug logging is on, each packet is logged with its source, which is the third byte of the packet:

- 01: clamp sensor (sender)
- 21: iBoost Buddy sending a request
- 22: iBoost main unit sending its readings

## Changes from version 1

- **Radio driver.** ESPHome's built-in `cc1101` component replaces the bundled Arduino driver, so pins are set in YAML and ESP-IDF boards work.
- **Entities.** The boost buttons, boost time and inhibit switch are part of the component, so no lambdas are needed in YAML. The sensors are split into `sensor`, `text_sensor`, `button`, `number` and `switch` platforms under a top-level `iboost:` hub.
- **Energy sensors.** Values are no longer published as 0 at start up, which could upset Home Assistant's energy statistics. Yesterday and the rolling 7 and 28 day figures no longer claim to be increasing totals, because they go down as well as up.
- **Tuning.** Automatic tuning replaces manual frequency edits.
- **Diagnostics.** New signal strength, frequency offset and frequency correction sensors.

### Moving from version 1

1. Wire GDO0 if your board does not have it (see [Original D1 mini builds](#original-d1-mini-builds)).
2. Replace your config with the one for your board from `boards/`.
3. Entity IDs follow the new names, so update any dashboards or automations that used the old ones.

## Staying on version 1

Pin the old code by adding `ref: v1` to `external_components` in your existing config:

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/jeverley/esphome-iboost
      ref: v1
    components: [cc1101, iboost]
```

## Credits

Based on [ESP-Home-iBoost](https://github.com/JNSwanson/ESP-Home-iBoost) by JNSwanson and its contributors, which decoded the iBoost protocol.
