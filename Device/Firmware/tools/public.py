#!/usr/bin/env python3
"""PUBLIC: prepares the public copy of this project in a folder of its own. It never pushes.

    tools/public.py main "What is new, for readers"
    tools/public.py website "What is new on the site"

Takes the committed files of one branch, without their history, and adds them as one commit to the repository ../Idea-Recorder,
beside this project: `main` whole, and from `website` only the finished pages, listed in Showcase/public.txt on that branch. Then it scans them and
shows what changed.
That folder always shows `main`, exactly as visitors see it. `website` is only a branch there, put together in a temporary folder.

Why a second repository: a push from here reaches only the private repository, whose history stays private. The public folder may know
its repository, but a plain "git push" there is refused (push.default is "nothing"): the branch has to be named. Publishing is that
one command, shown at the end, and it needs the owner's yes each time.
"""
import os, pathlib, re, shutil, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
SITE_README = """# The website of the Idea Recorder

The finished pages are in `docs/`. The project itself, its credits (`Device/Firmware/NOTICES.md`) and its documents are on the
branch `main`. The license is in `LICENSE`; `docs/case.js` has its own, named at its top.
"""


# While the landing page is not on the list, the site's address leads to the simulator. A link to it shows the same
# picture and words as a link to the simulator, as social networks may not follow the redirect.
FRONT = """<!doctype html>
<html lang="en">
<meta charset="utf-8">
<title>Idea Recorder</title>
%s
<meta http-equiv="refresh" content="0; url=simulator.html">
<p><a href="simulator.html">Open the simulator</a></p>
</html>
"""


def git(*a, cwd=HERE, **k):
    return subprocess.run(["git", *a], cwd=cwd, check=True, capture_output=True, **k).stdout


def main():
    if len(sys.argv) != 3 or sys.argv[1] not in ("main", "website") or not sys.argv[2].strip(): sys.exit(__doc__)
    branch, message = sys.argv[1:]
    home = pathlib.Path(git("rev-parse", "--path-format=absolute", "--git-common-dir").decode().strip()).parent
    code = home.parent / "Idea-Recorder"
    if not (code / ".git").exists():
        if branch == "website": sys.exit("Prepare main first.")
        code.mkdir(parents=True, exist_ok=True)
        if any(code.iterdir()): sys.exit(f"{code} is not empty and not the public copy. Look at it first.")
        git("init", "-q", "-b", "main", cwd=code)
        git("config", "push.default", "nothing", cwd=code)
        for key in ("user.name", "user.email"): git("config", key, git("config", key).decode().strip(), cwd=code)
    if git("config", "--default", "", "push.default", cwd=code).strip() != b"nothing":
        sys.exit('A plain "git push" in the public folder would publish. Run there: git config push.default nothing')
    if not git("config", "user.email", cwd=code).strip().endswith(b"@users.noreply.github.com"): sys.exit("The public folder would show an e-mail address.")
    # Ignored files count as well: "add -f" below would publish them. Only what the Finder leaves behind is removed.
    for f in code.rglob(".DS_Store"): f.unlink()
    if git("status", "--porcelain", "--ignored", cwd=code): sys.exit(f"{code} has files of its own. Look at them first.")
    if branch == "main":
        if git("symbolic-ref", "--short", "HEAD", cwd=code).strip() != b"main": sys.exit(f"{code} is not on main.")
        return prepare(home, code, code, branch, message)
    with tempfile.TemporaryDirectory() as t:
        folder = pathlib.Path(t) / branch
        known = git("branch", "--list", branch, cwd=code).strip()
        git("worktree", "add", "-q", *([str(folder), branch] if known else ["--orphan", "-b", branch, str(folder)]), cwd=code)
        try: prepare(home, code, folder, branch, message)
        finally: git("worktree", "remove", "--force", str(folder), cwd=code)


def prepare(home, code, folder, branch, message):
    # Only what is committed. The old files go first, so that a removed one does not stay.
    if git("ls-files", cwd=folder): git("rm", "-rq", ".", cwd=folder)
    paths = []
    if branch == "website":
        lines = git("show", f"{branch}:Showcase/public.txt", cwd=home).decode().splitlines()
        paths = ["LICENSE", *(l.strip() for l in lines if l.strip() and not l.startswith("#"))]
    archive = git("archive", branch, *paths, cwd=home)
    subprocess.run(["tar", "-x", "-C", str(folder)], input=archive, check=True)
    if branch == "website":
        shutil.rmtree(folder / "docs/images", ignore_errors=True)          # the README's, not the site's
        if not (folder / "docs/index.html").exists(): \
            (folder / "docs/index.html").write_text(FRONT % "\n".join(re.findall(r'<meta (?:property="og:|name="(?:description|twitter:)).*?>|<link rel="canonical".*?>', (folder / "docs/simulator.html").read_text())))
        (folder / "README.md").write_text(SITE_README)
    git("add", "-A", "-f", cwd=folder)
    if not git("status", "--porcelain", cwd=folder): return print("Nothing new.")
    # UTC, so that the time zone does not tell where the owner is.
    git("commit", "-q", "--no-gpg-sign", "-F", "-", cwd=folder, input=message.encode(), env={**os.environ, "TZ": "UTC"})

    print(git("log", "--format=%h  %an <%ae>  %ad%n%B", "-1", cwd=folder).decode())
    print(git("show", "--format=", "--stat=110", "--summary", "-1", cwd=folder).decode()[-6000:])
    if subprocess.run([sys.executable, "-B", str(code / "Device/Firmware/tools/scan.py")]).returncode: sys.exit("NOT READY: the scan found something.")
    print(f"\nPrepared in {code.name}, branch {branch}, not published. Only with the owner's yes, from that folder:\n"
          f"    git push origin {branch}")


if __name__ == "__main__":
    main()
