# Working in this repository

**Treat this repository as public**, also while it is only on one computer. Everything committed here, including old versions and
commit messages, may be read by anyone.

- **Keep out of Git:** passwords, keys, tokens, signing files, network names, device addresses and serial numbers, home folder
  paths, e-mail addresses, and the owner's real notes, recordings, transcripts and screenshots.
- **Use invented examples** in code, tests, documents and pictures, as the simulator does.
- **Private material belongs in `.local/`**, which Git ignores. Read it when needed; do not copy or describe its
  content in committed files.
- **Before the first commit in a new copy**, run `git config core.hooksPath .githooks`. Every commit is then scanned.
- **If the scan stops a commit**, remove the finding. If it is a false alarm, ask the owner before adding an exception to
  `Device/Firmware/tools/scan.py`. Never use `--no-verify`.
- **The scan knows patterns, not meaning.** Read the staged changes yourself for names, places and private thoughts.
- **If something private was already committed**, tell the owner at once. Deleting it in a new commit leaves it in the history.
- **Push, publish or add a remote only when the owner asks for it.** Daily work goes to a private repository. The public one gets
  snapshots without history, prepared by `Device/Firmware/tools/public.py`, and each push there needs the owner's yes.

**Commit only what cannot be recreated.** Source, tests, documents, pinned versions and settings belong in Git. Builds, downloaded tools,
packages, caches, logs and working notes do not. When something new is needed to build, write its exact version and how to get it into
`Device/Firmware/docs/GUIDE.md`, chapter 2, in the same commit. The few generated files kept on purpose are listed there with the
reason. The scan stops the usual kinds of build output and files over 2 MB.

**Two branches.** `main` holds the project, `website` is `main` plus the site (`docs/`, `Showcase/`). Work on everything else on `main`.
A hook (`.githooks/follow-main`) then merges `main` into `website`, or says why it could not. Never merge `website` into `main`.
A commit on `website` that touches anything but the site is stopped (`.githooks/site-only`).

**Credit what others made.** When you add or remove code, values, a font, picture, sound, library or service that is not this
project's own, change `Device/Firmware/NOTICES.md` in the same commit: who made it, where it is used (the file's path), its source
and its license, with the text in `Device/Firmware/licenses/` if the license asks for it. Name the source in the code as well.
Check first that its license allows use here; GPL code does not fit. The scan stops a commit whose code names a source that
`NOTICES.md` does not list, but it cannot see borrowed work that names none.

**Decisions and changes** go into the owner's private log, `.local/References/Log/LOG.md`, if you have it. The owner picks what becomes
public: never copy from it into committed files, and don't start a public list of decisions.

Project status and documents: `Device/Firmware/docs/STATUS.md`. The app for the Mac (iPhone in progress): `Apps/Ideas/PRD.md`. Keep the signing
team that is selected in Xcode. All checks: `Device/Firmware/tools/validate.py`.
