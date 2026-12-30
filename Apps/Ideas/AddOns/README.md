# Voice add-on (Mac, optional)

Ideas reads reflections aloud in Apple's voices and needs nothing else. If you have another speech program on your Mac, a small
script can offer its voices too. It is off until you install a script **and** turn it on.

1. Open Ideas ▸ Settings ▸ Voice Add-on and choose **Show Folder**
   (`~/Library/Application Scripts/<the app's bundle identifier>/`).
2. Put a script named `voices` there and make it executable (`chmod +x voices`). [voices.example](voices.example) works as it is
   and shows the shape.
3. Turn on **Use Voice Add-on**. Settings shows how many voices it found.

## What the script does

| Call | Input | Output |
|---|---|---|
| `voices list` | none | JSON on stdout: `[{"id": "…", "name": "…", "languages": ["en"]}]`. The first voice of a language is its default. |
| `voices speak ID LANGUAGE` | the text on stdin (UTF-8) | a WAV file on stdout, nothing else |

- Exit with an error code if something fails. Messages belong on stderr.
- `list` has 20 seconds, `speak` three minutes. If the script fails on a new reflection, Apple's voice reads it.
- The script starts with a bare environment: use full paths to programs, or set `PATH` in the script.

## Good to know

- The script runs **outside** Ideas' sandbox, with your own rights. Only install one you have read. Ideas can't write to that
  folder, so it can never install or change a script itself.
- It receives the reflection's text. If your speech program is an online service, that text leaves your Mac.
- The program and its voices have their own licenses; some voices are for noncommercial use only. Apple's own voices, `say`
  included, are for personal, noncommercial use: don't publish what they read.
- A program that loads a large model on each call takes a few seconds per reflection.
