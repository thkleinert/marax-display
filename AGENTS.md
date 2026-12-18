# Notes for coding agents

The [README](README.md) explains the hardware, the build, the API, the simulator and the
tests; [`timer-p4/README.md`](timer-p4/README.md) explains the firmware's layout. Read
them before changing code.

## Changes

- Work on a branch and open a pull request against `master`; don't push to `master`.
- Run the host tests (the `g++` lines under "Simulator and Tests" in the README) after
  changing anything in `timer-p4/src`, and add a test for new logic there.
- When a screen changes, render it with the simulator (`make -C sim -j4`) and update the
  README's pictures with `tools/bezel.py`.
- Keep the README in step with the code: the status table, the API and the checklist.
- Add a line to the `Unreleased` section of [`CHANGELOG.md`](CHANGELOG.md) for anything a
  user would notice.
- `timer-p4/secrets.h` holds the WiFi and OTA passwords: never read it, print it or commit
  it. The build output contains them too: delete `timer-p4/build` after flashing, and
  never upload a firmware file anywhere.

## Releases

The firmware's version is `git describe` of the commit it was built from, so a release is
a tag on `master`. Versions follow semantic versioning: a new feature raises the minor
number, a fix the patch number, a change of hardware the major number (v1 is the
ESP8266 with the OLED, v2 the ESP32-P4 display).

Tag a release only once its changes have run on the machine. Then:

1. In `CHANGELOG.md`, rename `## Unreleased` to `## [X.Y.Z] - YYYY-MM-DD`, start a new
   empty `## Unreleased` above it, and add the link at the bottom:
   `[X.Y.Z]: https://github.com/thkleinert/marax-display/releases/tag/vX.Y.Z`.
   Merge that through a pull request.
2. Tag the merge commit on `master` and push the tag:

   ```bash
   git checkout master && git pull
   git tag -a vX.Y.Z -m "vX.Y.Z"
   git push origin vX.Y.Z
   ```

3. Create the GitHub release with the version's section of the changelog as its notes,
   and end them with the line about the missing firmware file:

   ```bash
   gh release create vX.Y.Z --title "vX.Y.Z" --notes-file notes.md
   ```

   > No firmware file is attached: the WiFi and OTA passwords are compiled in, so build
   > your own as described in the README.

4. Never attach a firmware file (`.bin`, `.elf` or anything from `timer-p4/build`) to a
   release: it contains the passwords from `secrets.h`.
5. After the next flash, `/diag` on the display should show `vX.Y.Z` as its version.
