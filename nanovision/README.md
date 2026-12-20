# NanoVision / Live Vision

> Turn an Arduino Nano and a 1.3" OLED into a pocket arcade and a live webcam display. Flash it from your browser, then play on any PC.

![License: MIT](https://img.shields.io/badge/license-MIT-green)
![Board: Arduino Nano](https://img.shields.io/badge/board-Arduino%20Nano-00979D)
![Display: 128x64 OLED](https://img.shields.io/badge/display-128x64%20OLED-blue)
![Browser: Chrome / Edge](https://img.shields.io/badge/browser-Chrome%20%7C%20Edge-lightgrey)

![NanoVision hardware showing the NANO ARCADE menu](docs/images/hero.jpg)

## Features

- **5 games** running on the Nano: Snake, Pong vs CPU, Breakout, Flappy Bird, Dino Runner.
- **5 animations**: bouncing ball, wave, orbits, blinking eyes, starfield.
- **Live camera**: your PC webcam converted to a 128x64 black and white picture (dither, threshold or edges).
- **Plug and play**: the games live inside the Nano. Any PC with Chrome or Edge can control it, with nothing to install.
- **In-browser flasher**: the website writes the firmware to the board over USB.
- **Website with admin panel**: guide, downloads and a version manager, deployable on Netlify by drag and drop.

## How it works

```
 Keyboard + Webcam          USB serial 250000 baud           Arduino Nano
 +------------------+   keys: U D L R O B (1 byte)    +----------------------+
 | Browser (Web     | ------------------------------> | menu + games +       |
 | Serial) or       |   frame: 'F' + 1024 bytes       | animations           |
 | Python script    | ------------------------------> | SH1106/SSD1306 OLED  |
 |                  | <------------------------------ | (U8g2 library)       |
 +------------------+   ready: 'R' after each frame   +----------------------+
```

The Nano sends `R` when it is ready for a camera frame. The PC answers with `F` followed by 1024 bytes in the OLED page format (8 pages x 128 columns, least significant bit on top). This handshake stops the Nano's small serial buffer from overflowing.

## Hardware

| Part | Notes |
|------|-------|
| Arduino Nano (ATmega328P) | Clones with CH340 work |
| 1.3" OLED 128x64, 4-pin I2C | Usually SH1106, sometimes SSD1306 |
| USB cable | Must carry data |

| OLED | Nano (default) | Nano (faster camera) |
|------|----------------|----------------------|
| GND | GND | GND |
| VCC | 3V3 | 3V3 |
| SDA | A2 | A4 |
| SCL | A3 | A5 |

The default uses software I2C (about 5 to 8 camera frames per second). Wiring to A4/A5 with a matching firmware uses hardware I2C and is about 3 times smoother.

## Quick start

### 1. Flash the firmware (pick one)

**From the website (no software):** open the site, choose a firmware, press **Install on Arduino**. Use Chrome or Edge.

**With the Arduino IDE:**
1. Install the **U8g2** library.
2. Open `firmware/nano_arcade/nano_arcade.ino`.
3. Tools > Board > Arduino Nano (Processor: ATmega328P, or "Old Bootloader" for many clones).
4. Upload.

**Ready-made builds** are in `firmware/releases/`:

| File | Screen | Wires |
|------|--------|-------|
| `nano-arcade-sh1106-a2a3.hex` | SH1106 | A2 / A3 |
| `nano-arcade-ssd1306-a2a3.hex` | SSD1306 | A2 / A3 |
| `nano-arcade-sh1106-a4a5.hex` | SH1106 | A4 / A5 |
| `nano-arcade-ssd1306-a4a5.hex` | SSD1306 | A4 / A5 |

### 2. Play

Open `web/play.html` (or the deployed site's **Play** page) in Chrome or Edge, press **Connect Arduino**, choose the port.

Prefer Python? `pip install -r tools/requirements.txt` then `python tools/pc_controller.py --port COM7`.

| Key | Action |
|-----|--------|
| W A S D / arrows | Move, menu up and down |
| Space / Enter / E | OK, jump, flap, restart |
| B / Backspace | Back to menu |
| M / I | Camera style / invert |

## Firmware options

Edit the top of `nano_arcade.ino`:

| Setting | Values |
|---------|--------|
| `OLED_SH1106` | `1` SH1106, `0` SSD1306 |
| `USE_HW_I2C` | `0` software I2C on A2/A3, `1` hardware I2C on A4/A5 |
| `BAUD_RATE` | `250000` (must match the controller) |

The compiled firmware uses about 75% of the Nano's flash and 90% of its RAM, so keep additions small.

## Project structure

```
firmware/nano_arcade/   Arduino sketch
firmware/releases/      Compiled .hex builds
tools/                  Python controller
web/                    Website (flasher, guide, admin, controller)
docs/images/            Screenshots
.github/workflows/      CI: compiles the sketch on every change
```

## Deploy the website

- **Drag and drop:** drag the `web` folder onto the Netlify Drop page.
- **From GitHub:** connect the repository in Netlify. `netlify.toml` already publishes the `web` folder.

### Releasing a new version

Open `web/admin.html` (default password `nanovision`, change it in the script), add the version and its `.hex` files, download the update package, copy its files into `web/`, and deploy again. Static hosting has no database, so this step is needed for changes to go live.

## Troubleshooting

| Problem | Fix |
|---------|-----|
| Access is denied on the port | Close the Serial Monitor and other programs using it, then replug |
| Upload fails | Try "Old Bootloader", another cable, install the CH340 driver |
| Blank or shifted screen | Switch between SH1106 and SSD1306 builds |
| Camera is slow | Wire to A4/A5 and use an A4/A5 build |
| Browser cannot connect | Use Chrome or Edge on a computer (Firefox and Safari do not support Web Serial) |

## Roadmap

- More games (Tetris, Space Invaders)
- Saved high scores in EEPROM
- Sound with a buzzer

## Contributing

Pull requests are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md) and the [CHANGELOG](CHANGELOG.md).

## License

[MIT](LICENSE) &copy; 2026 Shaikat
