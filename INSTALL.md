# Installing Gnomad 2.0

This part is for a grown-up. You need an M-VAVE FM-1, a USB data cable and a computer with Python 3. Setting up Python takes a
few minutes, once. The install itself takes about a minute.

**Installing custom firmware is at your own risk.** Read "What has been tested" and "Going back" before you start.

## What has been tested

| | |
|---|---|
| Runs on | One FM-1 with the newer memory chip (UC25HQ80). The older chip is supported in the code. We haven't run 2.0 on one. |
| Installing from a **Mac** | Done several times with test builds of 2.0, over an earlier Gnomad. |
| Installing from **Linux** or **Windows** | Not tested by us. It's the same Python script. |
| Going to **M-VAVE's V15** and back | **Not done with 2.0 yet.** See "Going back". |
| Going to **Felucca** and back | Not tested by us. |

**If your FM-1 runs an older Gnomad and SAVE always says NOT SAVED**, it has the newer memory chip and the normal install
can't reach it. Read [issue 5](https://github.com/kpalaniuk/gnomad-firmware/issues/5) first.

## 1. Get the files

1. From this repository's [Releases](https://github.com/kpalaniuk/gnomad-firmware/releases), download `gnomad-2.0.fwsc` and
   `gnomad-2.0-source.tar.gz`. The installer is in the source.
2. Check the first file against `SHA256SUMS` on the same page:
   ```
   shasum -a 256 gnomad-2.0.fwsc              # macOS, Linux
   certutil -hashfile gnomad-2.0.fwsc SHA256  # Windows
   ```
3. Unpack the source, open a terminal in its folder, and put `gnomad-2.0.fwsc` there too.

## 2. Set up Python (once)

macOS and Linux:
```
python3 -m venv ~/gnomad-venv
source ~/gnomad-venv/bin/activate
pip install mido python-rtmidi
```

Windows (PowerShell):
```
py -3 -m venv $HOME\gnomad-venv
& $HOME\gnomad-venv\Scripts\Activate.ps1
pip install mido python-rtmidi
```

On Linux, `python-rtmidi` may need ALSA's development package first (for example `libasound2-dev`).

## 3. Check the synth is seen

Connect the FM-1 by USB, switch it on, and close every app that might be using it, such as a DAW or an editor page. Then:

```
python3 tools/gn_install.py --info
```

It prints what is on the synth, for example `FM-1_015  [running]  port: FM-1` for M-VAVE's own firmware. Gnomad V1 says
`FM-1_900` and Gnomad 2.0 says `FM-1_466623`.

If it says the FM-1 wasn't found, try another cable first. Some only charge.

## 4. Install

```
python3 tools/gn_install.py gnomad-2.0.fwsc
```

It asks `Install? ... [y/N]`. Type `y`. **Don't unplug the FM-1 while it writes, and keep the computer awake and unlocked.**
Partway through, the FM-1 restarts as a USB device called "Felucca Update". A Mac may ask whether to allow it, and a locked Mac
may hold it back until you unlock it.

It ends with `done: the FM-1 runs FM-1_466623`. The splash says SYNTH V2, and the creature is waiting for you.

**If it stops halfway**, plug the FM-1 in again and run the same command. The synth stays in update mode until the install is
finished, so nothing is lost by trying again.

Songs you saved with Gnomad V1 should still be there. One built in V1's Advanced mode may say MADE ON ANOTHER GRID on the loop
pages.

`gn_install.py` is Felucca's `fm1_install.py` with Gnomad's USB name added. The options are the same: `--port NAME` picks a MIDI
port by part of its name, and `--yes` skips the question.

## Going back

**This erases your songs, sounds and settings.** The script doesn't back them up, and M-VAVE's firmware can't open them.

### To M-VAVE's own firmware (V15)

**We haven't done this with 2.0 yet.** With Gnomad V1 we have done it once: the install stopped partway, and running the same
command again finished it.

1. Download `FM-1.fwsc` (V15) from M-VAVE: <https://www.m-vave.com/download>. It's their file, so we can't include it.
2. Check that its SHA-256 is this one. The installer refuses any other file, V16 too:
   `db1642b2b6fa5c2cccb11ffd13878068bb28601678d3644049f99dc40e7edb8a`
3. `python3 tools/gn_install.py FM-1.fwsc`

### To Felucca

Not tested by us. Download `felucca-1.0.1.fwsc` from
[Felucca's releases](https://github.com/hugelton/Felucca/releases) and run
`python3 tools/gn_install.py felucca-1.0.1.fwsc`.

### If the FM-1 won't start at all

After two failed starts within 30 seconds it should go to its built-in update mode. From there you need
[FM-1-transporter](https://github.com/kurogedelic/FM-1-transporter) by Leo Kuroshita, which uses a small extra board. See
[BUILDING.md](BUILDING.md).
