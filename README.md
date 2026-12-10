# aMiscela

Two-stroke premix calculator for the Flipper Zero. For the mathematically challenged.

## Screenshot
![aMiscela screenshot](amiscela-screenshot.png)

## Usage

| Key | Action |
|---|---|
| ◀ / ▶ | Gasoline −/+ 0.1 L; hold to keep changing once per second, by 0.5 L for the first 3 steps and then by 1 L, snapping to round values (1.3 → 1.5 → 2.0 … → 3.0 → 4.0). From 0.1 to 18 L |
| ▲ / ▼ | Oil percentage, from 2% (1:50) to 6% (1:17) |
| Back | Exit |

The app shows the oil to add in grams and millilitres (assumed oil density:
0.90 g/ml). The cup fills with the actual amount of oil; its scale adapts
automatically, from 50 g up to 1 kg.

## Build

Requires [ufbt](https://github.com/flipperdevices/flipperzero-ufbt)
(`pip install ufbt`), which downloads the toolchain and SDK on first run.

```bash
ufbt            # build, output in dist/amiscela.fap
ufbt launch     # install on the connected Flipper and run it
```

The Flipper refuses to close a running app remotely: exit aMiscela with
Back before running `ufbt launch` again.

## Development versions

- Application version: **0.3**
- Flipper Zero API version: **88.2**
- Flipper Zero firmware version: **1.5.1**
- Hardware target: **Flipper Zero (F7)**

The application was developed and compiled using the official Flipper Zero
firmware `1.5.1` and the APIs included with that version.
