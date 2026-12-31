# Gnomad 2.0

**Free firmware that turns the M-VAVE FM-1 into a synth for kids. Adults may play too, if they act like kids.**

![Three screens: a striped creature with three eyes singing a chord, a whoopee cushion, and a band playing a song](docs/gnomad/release-2.png)

Press a key and a round fellow in a pointy hat sings it, in that note's own color. Hold three keys and he grows a
third eye. The four knobs change the sound and his body with it.

- **57 sounds** in ten families: gnome, organ, bells, laser, whale, choir, cloud, piano, funny and drums.
- **Every note has a color**, and the bubble shows its letter.
- **Five songs** with their notes on a staff, played by his band. You can play along or take them apart.
- **Record your own loops**, four parts each, and keep four songs.
- **No score, no levels, no account.** You need a computer once, to install it.

**[How to play it](docs/GUIDE.md)** · **[Install it](INSTALL.md)** · [What's new](CHANGES.md)

## Will it run on my FM-1?

Tested on: one FM-1 with the newer memory chip (UC25HQ80). The older chip is supported in the code, but we haven't run
2.0 on an FM-1 that has it. If you have one, please [tell us how it went](https://github.com/kpalaniuk/gnomad-firmware/issues).

Installing custom firmware is at your own risk. [INSTALL.md](INSTALL.md) says what we have tested and what we haven't,
going back included.

## What 2.0 leaves out

The Advanced mode of Gnomad V1 is gone: 2.0 is the easy screens all the way through. If you want every setting on the synth
itself, use [Felucca](https://github.com/hugelton/Felucca), the firmware Gnomad is built on, or stay on
[Gnomad V1](https://github.com/kpalaniuk/gnomad-firmware/releases/tag/v1.0.0-r12).

## What's in this repository

This is the complete source of Gnomad 2.0. [BUILDING-GNOMAD.md](BUILDING-GNOMAD.md) has the commands that make the
released file again, byte for byte. [FORK.md](FORK.md) records every change made to Felucca, and
[FELUCCA-README.md](FELUCCA-README.md) is Felucca's own README, unchanged.

The app for iPhone and iPad isn't out yet. If you want it, say so in
[Discussions](https://github.com/kpalaniuk/gnomad-firmware/discussions).

## Credits and licence

Gnomad is based on **[Felucca](https://github.com/hugelton/Felucca) 1.0.1 by Leo Kuroshita / Hügelton Instruments**, the
open multi-engine firmware for the FM-1. Thank you, Leo. Like Felucca, Gnomad is free software under the
**GNU General Public License v3.0 only** ([LICENSE](LICENSE)). The other parts (DSP ports, fonts, icons, samples, the FM
kernel) carry their own licences, listed in [LICENSING.md](LICENSING.md) and [LICENSES/](LICENSES/).

Gnomad is made by Kyle Palaniuk. It isn't affiliated with or endorsed by M-VAVE or Hügelton Instruments. FM-1 is a product
of M-VAVE. "Felucca" and "Hügelton Instruments" are Hügelton's names.
