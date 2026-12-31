# Install the Idea Recorder

From the two ready-made downloads, without building anything. It takes about 20 minutes and 65 MB of tools.

> **The firmware download is not published yet**, only the app. Until then, build the firmware with the
> [full guide](https://github.com/berndpl/Idea-Recorder/blob/main/Device/Firmware/docs/GUIDE.md#2-get-the-tools).
>
> **Early version.** The firmware runs on the owner's Recorder, but these downloads have not been tried on a second board yet. The steps
> below make a backup first, and one command brings the old content of the board back.

**You need**

- the board [Waveshare ESP32-S3-ePaper-1.54](https://www.waveshare.com/esp32-s3-epaper-1.54.htm), **version V2** (printed on the board; V1 does not work)
- an **empty** microSD card with FAT32: any card up to 32 GB as sold
- a USB-C cable that carries data
- a Mac with macOS 26 for the app Ideas. The firmware alone can also be installed from an older Mac or from Linux
- [Python](https://www.python.org/downloads/) 3.10 or newer. `python3 --version` tells which one you have. The one that comes with Apple's
  developer tools can be too old (3.9)

## 1. Download

Both files are on the [page of the latest release](https://github.com/berndpl/Idea-Recorder/releases/latest):

- `Idea-Recorder-firmware.zip`, the program for the board
- `Ideas-mac.zip`, the app for the Mac

## 2. Install the firmware

Put the empty card into the board, connect it by USB and press its lower button (PWR) once to wake it. If Ideas is open, quit it.

Unpack `Idea-Recorder-firmware.zip`. Open Terminal, type `cd` and a space, drag the unpacked folder into the window and press Return.
Then set up the tools, once:

```bash
python3 -m venv .tools/pyenv
```

```bash
.tools/pyenv/bin/python -m pip install esptool pyserial -c tools/python-packages.txt
```

Now one command per step. Each checks its own result, says what comes next, and stops if something is wrong. Repeating a step is safe.

| | Command | What it does | Time |
|---|---|---|---|
| 1 | `python3 tools/deploy.py check` | Finds the board and makes sure it is the right one. Changes nothing | 10 s |
| 2 | `python3 tools/deploy.py backup` | Saves the old content in `~/Recorder-Backups` | 3 min |
| 3 | `python3 tools/deploy.py selftest` | Tries each part and asks you to press, look and listen | 4 min |
| 4 | `python3 tools/deploy.py install release` | Installs the Idea Recorder. The screen then shows **Record** | 1 min |

You can record now. The app is optional.

**If a step stops,** do what it says. More help is in
[If something stops](https://github.com/berndpl/Idea-Recorder/blob/main/Device/Firmware/docs/DEPLOY.md#if-something-stops).
**To go back** to what was on the board: `python3 tools/deploy.py restore`.

## 3. Install Ideas

1. Unpack `Ideas-mac.zip`, drag **Ideas** into your Applications folder and open it.
2. Leave the Recorder awake on the USB cable and click **Connect…** next to it in Ideas.
3. Accept the pairing request, choose your Wi-Fi (2.4 GHz) and enter its password.

Notes now arrive whenever the Recorder is awake in the same Wi-Fi. Do this before your first recording if you can: the Recorder
also gets the date and time this way.

**Optional:** with your own OpenAI key, entered in Ideas, notes also get a text, a title and a drawing. You pay OpenAI for it, and the
Recorder asks before it sends anything.

## Before you rely on it

- While the Recorder is awake, **anyone in the same Wi-Fi can read your notes**. Card, key and passwords are not encrypted. See
  [all known weaknesses](https://github.com/berndpl/Idea-Recorder/blob/main/Device/Firmware/docs/GUIDE.md#9-what-others-can-see-known-weaknesses).
- **Buttons, settings, reset:** the [full guide](https://github.com/berndpl/Idea-Recorder/blob/main/Device/Firmware/docs/GUIDE.md#6-buttons).
- **To change the firmware**, build it yourself: [chapters 2 and 3](https://github.com/berndpl/Idea-Recorder/blob/main/Device/Firmware/docs/GUIDE.md#2-get-the-tools).

For noncommercial use, under the PolyForm Noncommercial License 1.0.0 (`LICENSE`). Work by others in the image is listed in `NOTICES.md`.
