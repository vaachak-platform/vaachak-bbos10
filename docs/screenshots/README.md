# Screenshots

Images for the README and the [user guide](../user-guide.md) live here.
`screens.txt` is the shot list; `scripts/bb10-screenshots.py` walks it.

```bash
python3 scripts/bb10-screenshots.py ping
python3 scripts/bb10-screenshots.py run docs/screenshots/screens.txt --dry-run   # list the shots
python3 scripts/bb10-screenshots.py run docs/screenshots/screens.txt             # capture
python3 scripts/bb10-screenshots.py run docs/screenshots/screens.txt --from reader-text   # carry on from a shot
python3 scripts/bb10-screenshots.py run docs/screenshots/screens.txt --only audio-player,reader-text   # just these
python3 scripts/bb10-screenshots.py run docs/screenshots/screens.txt --missing   # the ones not taken yet
```

It is a guided run, because BB10 cannot be tapped from a computer. For each
shot the script says which screen to open; you press Volume Up + Down on the
phone (BB10's screenshot shortcut) and Enter, and the script copies the new
screenshot off the phone over SSH as `<name>.png` (resized to 360 px wide
when Pillow is installed; `--width 0` keeps 720x1280).

Needs Development Mode on, `ssh` and `scp` with a key the phone accepts (or
`sshpass` and `BB10_PASSWORD`), and optionally `pip install pillow`. Set
`BB10_HOST` / `BB10_USER` if the phone is not at `devuser@169.254.0.1`, and
`--remote-dir` if screenshots are not saved in `/accounts/1000/shared/camera`.

Capture on a Leap with the Paper theme and a few sample books, so shots look
alike from release to release. Commit only the PNGs the docs use.
