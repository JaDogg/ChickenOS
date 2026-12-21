![Chicken OS](ui/chicken-os.png)

**[Open the patcher](https://jadogg.github.io/ChickenOS/)**

Consider supporting me by purchasing or donating on my [itch.io page](https://pandabunnytech.itch.io/).

# Chicken OS

Chicken OS is an unofficial firmware extension for the Sonicware SmplTrek. It patches a **stock 3.2.174** update image in your browser—this repository does **not** ship Sonicware firmware. You provide your own stock file; the patcher checks its hash and applies the published recipe.

** ☣️ Please consider this software to be alpha level.**

**AI Usage:**
Models used and for what - Grok 4.7 medium (implementation), Composer 2.5 (implementation), Sonnet 5.5 low (orchestration, planning, UI, implementation, basic reviews), Muse Wonder (review, research, orchestration, graphics), Sol 6.2 medium (planning)

## Features

- **Macro synth** — vector synthesis UI with oscillators, FM/Wavetable, filters, envelopes, LFOs, and engine presets
- **STK kit** — build 15-pad kits from the synth or from WAVs (notes, chords, slice modes)
- **SMF export** — export Standard MIDI from the live project sequences, and few utilities
- **Presets** — vector and engine preset slots on SD
- **Skipback** — record the last ~16 seconds of output and save a WAV to the pool
- **Bounce** - bounce a clip or scene to WAV

The manual is [ChickenOS_Manual.PDF](ChickenOS_Manual.PDF).

## Patch your stock firmware

Open **https://jadogg.github.io/ChickenOS/**, or serve this folder yourself (`python3 -m http.server`, then `http://localhost:8000/ui/`).

1. Choose your **own** SmplTrek **3.2.174** stock `.bin` or `.zip`
2. Download the patched container and flash it using Sonicware’s normal update process

Keep a backup of your original stock update file.

## Build from source

Everything needed is in this repository, except Sonicware's firmware and the compiler, which you build once.

You need macOS or Linux with Python 3, `curl`, `tar`, `patch`, `make`, `gcc`, `g++`, `flex` and `bison`.

```sh
python3 manage.py toolchain   # once: downloads GNU sources, builds toolchain/tic6x (10-30 minutes)
                              # put your stock 3.2.174 .zip or .bin in firmware/
python3 manage.py build       # build/patched.bin, ui/recipe.json and the patcher page
```

To use an existing `tic6x-elf` toolchain, set `TIC6X` to its folder. `python3 manage.py ui` refreshes only the build line in `ui/index.html`.

## Warning

Chicken OS is **unofficial** and **not affiliated with Sonicware**. Flashing modified firmware can brick or destabilize your device. You assume all risk. Always keep your original stock update file and understand what you are installing.

## Credits

Chicken OS builds on the work of others. Thank you to:

- doom-os, for the Roland SP-404MKII: the inspiration for Chicken OS.
- [smpltrek-re](https://github.com/seawaffle/smpltrek-re) by seawaffle: the SmplTrek reverse engineering this patch relies on, and the TI C6x toolchain scripts.
- [Enaga](https://github.com/seawaffle/enaga) by seawaffle: the DSP library behind the synth.
- [STRATA](https://github.com/Devko/STRATA) by Devko and contributors: the scale tables.
- [Hako](https://github.com/chalkwalk/hako) by chalkwalk: found the GCC C6x scheduling bug and its fix.
- [GNU binutils](https://www.gnu.org/software/binutils/) and [GCC](https://gcc.gnu.org/): the compiler and tools.

SmplTrek is a Sonicware product. Chicken OS is not affiliated with or endorsed by Sonicware.

## License

MIT, see [LICENSE](LICENSE). Parts with their own terms:

- `src/vendor/enaga`: see its `LICENSE`.
- `toolchain/scripts`: MIT, see `toolchain/LICENSE`. The patches in it modify GNU binutils and GCC and are GPL-3.0-or-later, like those projects.
