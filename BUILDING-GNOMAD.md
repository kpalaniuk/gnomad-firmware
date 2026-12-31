# Building Gnomad

Gnomad builds the way Felucca does. The toolchain and the SDK files are explained in Felucca's [BUILDING.md](BUILDING.md), and
you need everything it lists. This page has the steps that are Gnomad's own.

## 1. Prerequisites

Follow [BUILDING.md](BUILDING.md), "Prerequisites": Python 3 with Pillow and fontTools, the JieLi toolchain
(`tools/get_toolchain.sh`) and the three JieLi AC79 SDK files. On macOS you also need Docker.
`.github/actions/jieli-deps/action.yml` shows which toolchain and SDK versions we use, and checks them.

2.0 was built on Ubuntu 24.04, x86-64, with Python 3.12, Pillow 12.3.0 and fontTools 4.69.1. Other versions may draw the fonts a
little differently, and then the file differs too.

## 2. The released file, byte for byte

In a checkout of the tag `v2.0.0`, or in the unpacked `gnomad-2.0-source.tar.gz`:

```
export JIELI_TOOLCHAIN=~/.jieli/toolchain AC79_SDK=~/fw-AC79_AIoT_SDK      # where yours are
python3 tools/gn_build.py
mkdir -p build/upstream
curl -fsSL -o build/upstream/felucca-1.0.1.fwsc \
  https://github.com/hugelton/Felucca/releases/download/v1.0.1/felucca-1.0.1.fwsc
python3 .github/ci/released_package.py build/upstream/felucca-1.0.1.fwsc \
  7ff22a3532e75b881de0f879b5103387fb666980766f1768d8b8012e067e8fae 609849 \
  e671adf0ce6e4f69ac8514087c8833b1969fa4c470645786f19968e90b9a630f \
  build/gnomad-2.0.fwsc build/felucca-1.0.1-loader-ota.bin
shasum -a 256 build/gnomad-2.0.fwsc
```

It should print `9a8ebd7c80ff5f341ac1a1252defe28552b7918c8de1d6c2c8b7b9d793a7ab82`.

- `tools/gn_build.py` is Felucca's build with Gnomad's name and package number. Both are written once, in
  `firmware/src/gn_hooks.h`, and so is the release's date, so the day you build doesn't matter.
- `released_package.py` packs the app with the **update loader from Felucca 1.0.1's published package**, so every install runs
  Felucca's own released loader. It checks that package's size and SHA-256, and the loader's. The loader built from this source is
  the same file: `cmp build/loader/ota.bin build/felucca-1.0.1-loader-ota.bin`.

## 3. A build of your own

```
python3 tools/gn_build.py --name "GNOMAD MINE"
```

The name is what ABOUT shows: 16 capitals, digits, spaces, dots and dashes at most. **If you publish a build of your own, give it a package
number of its own as well** (`GN_FM1_ID` in `firmware/src/gn_hooks.h`), so that installers can tell it from this one.

`WL_BOD` in `firmware/src/gn_wild.c` chooses the creature's body: 0 is the released one, 1 a gnome who is all hat, 2 a gnome whose beard
is the sound, 3 a squeezebox.

`python3 .github/ci/build_info.py` prints the sizes and checks the shipping configuration as compiled.

## 4. The sounds

Nothing in the released file is a recording. The synth works its sounds out while it plays. The three samples it carries, `tine.pcm`,
`string.pcm` and `knocks.pcm` in `firmware/gnomad-content`, come from `tools/gen_factory_pcm.py`, which adds up sine waves and
filtered noise. `python3 tools/gen_factory_pcm.py --check` makes them again and compares.

The CC0 samples in `assets` are Felucca's (see [LICENSING.md](LICENSING.md)). Gnomad 2.0 doesn't use them.

## 5. Tests

```
tests/run_tests.sh          # Felucca's host tests (see BUILDING.md; CI runs them on a GN_ENGINES 0 build)
tests/run_fork_tests.sh     # Gnomad's tests (needs the build from step 2)
tests/gn_skin_tests.sh      # the Advanced skin's tests (need the base's sources; see FORK.md)
```

FORK.md, section "CI", describes exactly which build each runner is used against.

## CI

Our own workflow isn't in this repository. The steps are the ones above, in that order, and the scripts it calls are in
`.github/ci/`. **If you add CI to a fork, use GitHub-hosted runners** (for example `runs-on: ubuntu-24.04`). Never use a self-hosted
runner on a public repository, because a pull request could run code on that machine.
