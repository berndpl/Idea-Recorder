# Offer the downloads

For the owner. Makes the two files that [INSTALL.md](INSTALL.md) asks for. Nothing here publishes before step 5, and step 5 needs the
owner's yes each time.

| File | Made by | Needs |
|---|---|---|
| `Idea-Recorder-firmware.zip` | `tools/download.py firmware` | ESP-IDF v6.1.1 ([GUIDE.md](GUIDE.md), chapter 2). Any Mac or Linux computer |
| `Ideas-mac.zip` | `Apps/Ideas/release.sh` | The owner's Mac with Xcode, the Developer ID certificate and Apple's notary service |

## Versions

| | App | Firmware |
|---|---|---|
| **Version**, for people | `MARKETING_VERSION` in `Ideas.xcodeproj`, such as 1.2. Goes up when users can do something new, not for refinements | `version.txt`, such as 0.1.0, by the same rule |
| **Build number** | `CURRENT_PROJECT_VERSION`. One more for every build that leaves the project folder, never used twice | None. `kit.json` in the download names the exact source |
| **Changelog** | `Apps/Ideas/CHANGELOG.md`: one entry per build, in words for users | None yet. Starts with its first download |
| **Release on GitHub** | Tag `ideas-1.2-9`: version and build. Its text comes from the changelog | Added to the same release later |

Before a release: raise the numbers, replace "not released yet" in the changelog by the date, commit.

**The app comes first.** The firmware download follows once it was tried on a real Recorder. Until then the README offers only the app, and
INSTALL.md says so at its top. With the firmware: remove that note, and link INSTALL.md from the README, GUIDE.md and DEPLOY.md. From
then on every release holds both files, because the links in the README lead to the latest release.

## The app alone

1. Merge, so that `main` holds what is released. At the top of the repository, on the owner's Mac: `Apps/Ideas/release.sh`.
   `NOTARY_PROFILE` names the stored access to Apple's notary service if it is not called `ideas`.
2. Unpack `Apps/Ideas/dist/Ideas-mac.zip` and open the app once.
3. With the owner's yes, publish the source with `tools/public.py main "..."` and the push it shows, then at once:

   ```bash
   gh release create ideas-1.2-9 --repo berndpl/Idea-Recorder --target main --title "Ideas 1.2 for the Mac" --notes-file NOTES.md Apps/Ideas/dist/Ideas-mac.zip
   ```

4. Try the link in the public README.

## Both files

1. **Commit everything.** Both tools refuse to pack changes that are not committed.
2. **Firmware**, in `Device/Firmware`:

   ```bash
   tools/build.sh release && tools/build.sh selftest && tools/download.py firmware
   ```

3. **App**, at the top of the repository. Once per Mac, store the access to the notary service: `xcrun notarytool store-credentials ideas`.

   ```bash
   Apps/Ideas/release.sh
   ```

   `Apps/Ideas/release.sh unsigned` tries the same build without an Apple account.
4. **Try both files as a stranger would**, following only INSTALL.md: a Recorder, and if possible a Mac or an account that has never
   seen the project. Write what was tried and what was not into the text of the release.
5. **Publish**, only with the owner's yes. First the source of the same commit, with `tools/public.py main "..."` and the push it shows;
   the links in the README lead nowhere until the release exists. Then, in `Device/Firmware`:

   ```bash
   gh release create v0.1.0 --repo berndpl/Idea-Recorder --target main --draft --title "Idea Recorder 0.1.0" out/downloads/Idea-Recorder-firmware.zip ../../Apps/Ideas/dist/Ideas-mac.zip
   ```

   This makes a draft that only the owner sees. Write the text, look at it on GitHub, then press **Publish release**. Keep both file names:
   the guide counts on them. Do not tick "pre-release", or the link to the latest release does not find it.

## What the tools check

`tools/download.py` looks into every file of a finished download, as it leaves the computer. It deletes its own if it finds keys, tokens, home folder
paths, e-mail addresses, device names, a word from `.local/private-words.txt`, a missing license, or leftovers of the Finder.
Look into any other file with `tools/download.py look FILE.zip`.

- **The archives of Ideas 1.2 up to build 8 are not for others.** They contain the path of the owner's home folder, no license,
  and `._` files that can break the signature. They were built in the project folder; `release.sh` builds in a neutral one.
- **The signature names the owner.** Every notarized app shows the name on the Developer ID certificate and the team number. That
  cannot be avoided.
- **A download never holds settings.** Wi-Fi, key and pairings lie in other parts of the flash, which no image contains. A file made by
  `deploy.py backup` does contain them: never offer one.

## Licenses

- **Firmware:** everything in the image allows being passed on, see [NOTICES.md](../NOTICES.md). Several licenses ask for their text, so the
  download holds `LICENSE`, `NOTICES.md` and `licenses/`. Only the standard image: one with an MP3 encoder has other duties.
- **Installer:** `esptool` is under the GPL. It is not in the download; the reader gets it from its makers.
- **App:** contains no code by others. `LICENSE.txt` lies beside it.

`Apps/Ideas/release.sh` ran in full on the owner's Mac on 2026-12-31, for Ideas 1.2 (build 9): notarized, valid after unpacking with
`ditto` and `unzip`, no findings.

## Not tried yet

- `Idea-Recorder-firmware.zip` on a real Recorder. Its installer was tried with the pretend board only (`tests/download.py`).
- INSTALL.md with a person who does not know the project, and on Linux with a real board.
