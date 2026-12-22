#!/usr/bin/env python3
"""Collect documentation screenshots from a BlackBerry 10 phone running
Vaachak Leisure.

BB10 has no supported way to press on-screen controls from a computer, so
this is a guided run: the script reads a shot list, tells you which screen
to open, waits for you to press Volume Up + Down (the phone's own
screenshot shortcut), then copies the newest screenshot off the phone over
SSH and names it for the shot list. It never touches the app.

    scripts/bb10-screenshots.py run docs/screenshots/screens.txt --out docs/screenshots
    scripts/bb10-screenshots.py run docs/screenshots/screens.txt --dry-run
    scripts/bb10-screenshots.py run docs/screenshots/screens.txt --from reader-text
    scripts/bb10-screenshots.py run docs/screenshots/screens.txt --only audio-player
    scripts/bb10-screenshots.py run docs/screenshots/screens.txt --missing
    scripts/bb10-screenshots.py ping

Setup: Settings > Security and Privacy > Development Mode on (note the IP;
USB is 169.254.0.1). Needs `ssh` and `scp`, with a key already accepted by
the phone, or `sshpass` plus BB10_PASSWORD in the environment. Pillow is
optional: with it, shots are resized to --width (default 360, a crisp size
for the README and user guide; use 0 to keep the full 720x1280).

Shot list: one command per line; blank lines and # comments are skipped.

    shot <name> <instruction...>   show the instruction, wait for Enter,
                                   then fetch the new screenshot as <name>.png
    note <text...>                 print a reminder (setup steps)
    pause                          wait for Enter without taking a shot

The default shot directory is /accounts/1000/shared/camera (where BB10
saves screenshots); change it with --remote-dir if your OS build differs.
"""
import argparse
import os
import shlex
import subprocess
import sys
import time

DEFAULT_HOST = "169.254.0.1"
DEFAULT_USER = "devuser"
DEFAULT_REMOTE_DIR = "/accounts/1000/shared/camera"
IMAGE_FIND = r"\( -iname '*.png' -o -iname '*.jpg' -o -iname '*.jpeg' \)"


def ssh_prefix(args, tool):
    prefix = []
    if os.environ.get("BB10_PASSWORD"):
        prefix = ["sshpass", "-e"]
    base = [tool, "-o", "StrictHostKeyChecking=accept-new", "-o", "ConnectTimeout=8"]
    return prefix + base


def target(args):
    """user@host, or just host when --user '' so ~/.ssh/config decides."""
    return f"{args.user}@{args.host}" if args.user else args.host


def run_ssh(args, command):
    cmd = ssh_prefix(args, "ssh") + [target(args), command]
    env = dict(os.environ)
    if "BB10_PASSWORD" in env:
        env["SSHPASS"] = env["BB10_PASSWORD"]
    try:
        return subprocess.run(cmd, capture_output=True, text=True, env=env)
    except FileNotFoundError as e:
        sys.exit(f"Missing tool: {e.filename} (install openssh-client, and sshpass if using BB10_PASSWORD).")


def fetch(args, remote, local):
    cmd = ssh_prefix(args, "scp") + [f"{target(args)}:{remote}", local]
    env = dict(os.environ)
    if "BB10_PASSWORD" in env:
        env["SSHPASS"] = env["BB10_PASSWORD"]
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, env=env)
    except FileNotFoundError as e:
        sys.exit(f"Missing tool: {e.filename}.")
    if r.returncode != 0:
        raise RuntimeError(f"scp failed: {r.stderr.strip()}")


def newest_remote(args):
    """Return the newest image path under the remote dir, or None.

    BB10's shell is a small one without `head` or `find -iname`, so only plain
    `find -type f` and `ls -t` are used; the image filter happens here.
    """
    d = shlex.quote(args.remote_dir)
    r = run_ssh(args, f"find {d} -type f 2>/dev/null")
    if r.returncode != 0 and not r.stdout.strip():
        raise RuntimeError(f"ssh failed: {r.stderr.strip() or 'no output'}")
    files = [l.strip() for l in r.stdout.splitlines()
             if l.strip().lower().endswith((".png", ".jpg", ".jpeg"))]
    if not files:
        return None
    best = None
    # The phone has no `head`; `ls -t` sorts newest first and Python takes
    # the first line. Batched so the command line stays short.
    for i in range(0, len(files), 100):
        quoted = " ".join(shlex.quote(f) for f in files[i:i + 100])
        out = run_ssh(args, f"ls -t {quoted}").stdout.split("\n")
        top = next((l.strip() for l in out if l.strip()), "")
        if not top:
            continue
        if best is None:
            best = top
        else:
            out = run_ssh(args, f"ls -t {shlex.quote(best)} {shlex.quote(top)}").stdout.split("\n")
            best = next((l.strip() for l in out if l.strip()), best)
    return best


def parse(path):
    steps = []
    with open(path, encoding="utf-8") as fh:
        for n, raw in enumerate(fh, 1):
            line = raw.split("#", 1)[0].strip() if not raw.lstrip().startswith("note") else raw.strip()
            if not line or line.startswith("#"):
                continue
            parts = line.split(None, 2)
            cmd = parts[0]
            if cmd == "shot" and len(parts) >= 2:
                steps.append(("shot", parts[1], parts[2] if len(parts) > 2 else ""))
            elif cmd == "note":
                steps.append(("note", "", line[4:].strip()))
            elif cmd == "pause":
                steps.append(("pause", "", ""))
            else:
                sys.exit(f"{path}:{n}: cannot read '{raw.strip()}'")
    return steps


def finish_image(src, dst, width):
    if width and width > 0:
        try:
            from PIL import Image
        except ImportError:
            print("  (Pillow not installed; keeping full size)")
        else:
            with Image.open(src) as im:
                im = im.convert("RGB")
                if im.width > width:
                    im = im.resize((width, round(im.height * width / im.width)), Image.LANCZOS)
                im.save(dst, "PNG", optimize=True)
            return
    with open(src, "rb") as a, open(dst, "wb") as b:
        b.write(a.read())


def cmd_find(args):
    """List image files under a remote dir, newest first (to find where
    the phone saves screenshots)."""
    d = shlex.quote(args.remote_dir)
    r = run_ssh(args, f"ls -lt {d} 2>&1")
    print("\n".join(r.stdout.splitlines()[:15]) or r.stderr)


def cmd_run(args):
    steps = parse(args.script)
    shots = [s[1] for s in steps if s[0] == "shot"]
    if len(set(shots)) != len(shots):
        sys.exit("Shot names must be unique.")
    if args.from_shot and args.from_shot not in shots:
        sys.exit(f"No shot called {args.from_shot}.")
    only = set(args.only.split(",")) if args.only else None
    if only and not only <= set(shots):
        sys.exit(f"No shot called {', '.join(sorted(only - set(shots)))}.")
    if args.missing:
        absent = {s for s in shots if not os.path.exists(os.path.join(args.out, f"{s}.png"))}
        only = absent if only is None else only & absent
        if not only:
            print("Every shot has been taken.")
            return
    skipping = bool(args.from_shot)
    os.makedirs(args.out, exist_ok=True)
    total = len(only) if only else len(shots)
    done = 0
    for kind, name, text in steps:
        if skipping and not (kind == "shot" and name == args.from_shot):
            continue
        skipping = False
        if only and kind != "shot":
            continue
        if only and name not in only:
            continue
        if kind == "note":
            print(f"\nNOTE: {text}")
            continue
        if kind == "pause":
            if not args.dry_run:
                input("Press Enter to continue... ")
            continue
        done += 1
        print(f"\n[{done}/{total}] {name}.png\n  Open: {text}")
        if args.dry_run:
            continue
        before = newest_remote(args)
        input("  Press Volume Up + Down on the phone, then Enter... ")
        after = None
        for _ in range(6):  # the file can take a moment to land
            after = newest_remote(args)
            if after and after != before:
                break
            time.sleep(1)
        if not after or after == before:
            print("  No new screenshot found; try again.")
            if input("  Retry this shot? [Y/n] ").strip().lower() != "n":
                steps.insert(steps.index((kind, name, text)) + 1, (kind, name, text))
                done -= 1
            continue
        tmp = os.path.join(args.out, f".{name}.raw")
        fetch(args, after, tmp)
        finish_image(tmp, os.path.join(args.out, f"{name}.png"), args.width)
        os.remove(tmp)
        print(f"  saved {os.path.join(args.out, name + '.png')}")
    print("\nDone." if not args.dry_run else f"\n{total} shots listed.")


def cmd_ping(args):
    r = run_ssh(args, "echo ok")
    if r.returncode == 0 and "ok" in r.stdout:
        print(f"Phone reachable at {target(args)}.")
        return
    sys.exit(f"Cannot reach the phone: {r.stderr.strip() or 'no answer'}")


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("--host", default=os.environ.get("BB10_HOST", DEFAULT_HOST))
    p.add_argument("--user", default=os.environ.get("BB10_USER", DEFAULT_USER))
    p.add_argument("--remote-dir", default=DEFAULT_REMOTE_DIR)
    sub = p.add_subparsers(dest="cmd", required=True)
    r = sub.add_parser("run", help="walk a shot list")
    r.add_argument("script")
    r.add_argument("--out", default="docs/screenshots")
    r.add_argument("--width", type=int, default=360)
    r.add_argument("--from", dest="from_shot")
    r.add_argument("--only", help="comma-separated shot names to take, e.g. reader-text,audio-player")
    r.add_argument("--missing", action="store_true", help="take only the shots with no PNG in --out yet")
    r.add_argument("--dry-run", action="store_true")
    r.set_defaults(fn=cmd_run)
    sub.add_parser("ls", help="list the newest files in --remote-dir").set_defaults(fn=cmd_find)
    sub.add_parser("ping", help="check the SSH link").set_defaults(fn=cmd_ping)
    args = p.parse_args()
    try:
        args.fn(args)
    except RuntimeError as e:
        sys.exit(str(e))


if __name__ == "__main__":
    main()
