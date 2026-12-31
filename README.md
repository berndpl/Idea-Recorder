# Idea Recorder

**A pocket recorder for spoken ideas, with an e-paper screen and two buttons.**
[Try it in your browser](https://plontsch.de/Idea-Recorder/simulator.html) ·
[Download the Mac app](https://github.com/berndpl/Idea-Recorder/releases/latest/download/Ideas-mac.zip)

<img src="docs/images/device.jpg" width="800" alt="The Recorder in a hand: a small purple case with a red and a yellow button at the side, and the list of notes on its screen">

Press a button and say the idea. The recording is saved on the memory card. If you like, the Recorder also writes down what you
said, gives it a title and draws it.

<table>
  <tr>
    <td><img src="docs/images/recording.png" width="200" alt="The Recorder's screen while recording"></td>
    <td><img src="docs/images/drawing.png" width="200" alt="A note about a tool library, drawn as a map with contour lines"></td>
    <td><img src="docs/images/notes.png" width="200" alt="The list of notes, newest first"></td>
    <td><img src="docs/images/note.png" width="200" alt="The text of one note"></td>
  </tr>
  <tr>
    <td align="center">Speak</td>
    <td align="center">See the idea</td>
    <td align="center">Browse</td>
    <td align="center">Read</td>
  </tr>
</table>

<sub>Drawn by the firmware in the simulator, with invented notes.</sub>

## Works offline, connects if you want

On its own, it is a simple recorder: no phone, account or network needed. Every connection is optional, and you can add them one by one.

| Connect | To | You need |
|---|---|---|
| **Nothing** | Record, browse and play your ideas | A memory card |
| **Ideas**, the Mac app | Read, hear and use them on your Mac | The same Wi-Fi |
| **OpenAI** | Get the text, a title, a drawing, a reflection and next steps | Wi-Fi and your own API key, at your cost |
| **GitHub Copilot, Claude Code or OpenAI Codex** | Start a session from an idea, or add it to a recent one | Ideas, the idea's text, and the tool on your Mac |

## Ideas, the Mac app

<img src="Apps/Ideas/AppIcon.png" width="96" alt="The icon of the app Ideas">

Ideas brings what you recorded on the go to your Mac, where you can read it, listen to it and turn it into something. That way, a
thought from a walk doesn't stay on the Recorder. Notes arrive over Wi-Fi while the Recorder is awake.

<img src="docs/images/ideas.png" width="800" alt="The app Ideas: the list of notes on the left, the opened note about a tool library with its drawing on the right">

<sub>**Your notes**, with text, drawing and recording.</sub>

<img src="docs/images/device-view.png" width="800" alt="A Recorder's own page in Ideas: battery, storage, and how recordings become text, titles and suggestions">

<sub>**Your Recorder**, with its battery, storage, and what happens to a recording. All notes and details in both pictures are invented.</sub>

From an open note, you can move on with the idea:

| You want to | It goes to |
|---|---|
| **Start a session**, or add to a recent one | GitHub Copilot, Claude Code or OpenAI Codex, in the project's folder |
| **Remember tasks or groceries** | Apple Reminders |
| **Find a place** | Apple Maps |
| **Work on a text or a meeting** | ChatGPT |
| **Take it elsewhere** | The clipboard |

**[Download Ideas for the Mac](https://github.com/berndpl/Idea-Recorder/releases/latest/download/Ideas-mac.zip)**, notarized by Apple. It needs macOS 26 and a
Recorder to bring in notes. Unpack it, drag Ideas into your Applications folder and open it.

**Or build it:** open `Apps/Ideas/Ideas.xcodeproj` in Xcode, choose your signing team and run.
[More about the app](Apps/Ideas/PRD.md)

## The Recorder

- **One press to record.**
- **Draws your ideas.** Notes become a picture of their topic, which stays on the screen while it sleeps.

It runs on the [Waveshare ESP32-S3-ePaper-1.54](https://www.waveshare.com/esp32-s3-epaper-1.54.htm), **version V2** (printed on the
board; V1 does not work). You also need a microSD card, a USB-C cable that carries data, and a battery to take it along.

**[Build and install the firmware](Device/Firmware/docs/GUIDE.md)**, or run it on a Mac without a board: `Device/Firmware/tools/sim.sh`.

**[Print the case](Device/Case)**, or change it. It has two keys and a strap slot, and needs no screws.

<a href="Device/Case"><img src="Device/Case/parts.png" width="600" alt="The parts of the 3D-printed case: back, front and two keys"></a>

### Using another device?

This board is simply the one I used. I'm curious what the idea becomes on other devices, and the
[porting guide](Device/Firmware/docs/PORTING.md) shows what a new board needs. Please
[share your build and setup](https://github.com/berndpl/Idea-Recorder/issues), so that we can learn from each other and improve it together.

## Privacy

**No recording goes online unless you allow it.** If you do, recordings and text go to OpenAI, with your key and at your cost. What you
open in an agent or in ChatGPT goes to that service. The project has no server of its own.

**Know the limits:** while the Recorder is awake, anyone on the same Wi-Fi can read your notes and change some settings. The memory card
is not encrypted, and neither are the OpenAI key and Wi-Fi passwords stored on the board. See
[all known weaknesses and what you can do](Device/Firmware/docs/GUIDE.md#9-what-others-can-see-known-weaknesses).

## More

[Architecture](Device/Firmware/docs/ARCHITECTURE.md) · [Hardware facts](Device/Firmware/docs/HARDWARE-FACTS.md) ·
[Checks](Device/Firmware/docs/VALIDATE.md)

## Inspiration

- Josh Miller talking about [Clackety Clack](https://www.youtube.com/watch?v=aFz7-hwHdJg&t=2s)
- Paul Lagier’s [Pala Note](https://www.youtube.com/watch?v=3t0k7E7WiOQ)

## License

Free to use, change and share for noncommercial purposes, under the [PolyForm Noncommercial License 1.0.0](LICENSE). Work by others
keeps its own license, listed in [NOTICES.md](Device/Firmware/NOTICES.md).

**The case** is a modified version of the
[Waveshare ESP32-S3 ePaper 1.54 Case – Chaya2MQTT](https://makerworld.com/en/models/3505578-waveshare-esp32-s3-epaper-1-54-case-chaya2mqtt)
by [EyJunge1](https://makerworld.com/en/@eyjunge1), and like the original under
[CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). Thank you for sharing it!

This is an independent project, not connected to Waveshare, Espressif, OpenAI or Apple.
