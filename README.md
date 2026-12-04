<h1 align="center">
  <img src="docs/readme/logo.svg" alt="" width="120"><br>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/readme/title-dark.svg">
    <img src="docs/readme/title-light.svg" alt="RAC-Board" width="460">
  </picture>
</h1>

<p align="center">
  Jak II's own board code, ported from OpenGOAL, running in OpenRAC's native port.
</p>

<p align="center">
  <a href="https://github.com/nickyyOO/RAC-Board/releases/latest"><img src="https://img.shields.io/github/v/release/nickyyOO/RAC-Board?label=download&color=e8731f" alt="Download"></a>
  <a href="https://github.com/nickyyOO/RAC-Board/actions/workflows/build.yml"><img src="https://github.com/nickyyOO/RAC-Board/actions/workflows/build.yml/badge.svg" alt="Build"></a>
  <a href="https://github.com/OpenRAC/OpenRAC"><img src="https://img.shields.io/badge/needs-OpenRAC-e8a317" alt="Needs OpenRAC"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/licence-MIT-blue" alt="MIT licence"></a>
</p>

<p align="center">
  <a href="#install">Install</a> ·
  <a href="#controls">Controls</a> ·
  <a href="#build">Build</a> ·
  <a href="docs/how-it-works.md">How it works</a> ·
  <a href="docs/jak2-parity.md">Jak II parity</a>
</p>

<p align="center">
  <img src="docs/readme/both-games.jpg" alt="Left: Ratchet grinds a rail in Kerwan on the orange board (Ratchet & Clank). Right: Ratchet grabs the blue board in a jump in Endako (Going Commando)" width="860">
</p>

## What is it?

A mod that gives Ratchet Jak II's JET-Board. It works in both games:

| Game | Discs | Board |
|---|---|---|
| Ratchet & Clank | PAL, NTSC-U | orange |
| Going Commando | PAL, USA v1.01, USA v2.00 | blue |

- **Jak II's real board logic.** The states, physics, tricks and collision are Jak II's code, ported line by line.
- **Its quirks too.** Hovers, extended flips and the other speedrun glitches work as in Jak II.
- **Grind any rail.** Every grind rail in the game can be ridden, plus any edge Jak could grind.
- **Tricks and combos.** Spins, flips, grabs, boosts, with Jak II's names and points on screen.
- **Rides into things.** Crates break and enemies get hit when he rides into them. Enemies can hurt and kill him on the board.
- **Combo records.** Your best combo on each planet is saved. Beat it and the game tells you.
- **Ratchet's own style.** He rides in clips made for him, with Clank on his back.
- **Nothing from the discs.** The board model, sounds and effects are made by this repo's tools.

<p align="center">
  <img src="docs/readme/ride.gif" alt="Ratchet does a flip and a spin on Pokitaru (Ratchet & Clank), then jumps and grabs the board in Endako (Going Commando)" width="100%">
</p>

## Install

1. Get [OpenRAC](https://github.com/OpenRAC/OpenRAC) with mod interface 1.12 or newer (Going Commando needs one with its `rac2.player.update` hook).
2. In the launcher, open the **Mods** tab.
3. Paste `https://github.com/nickyyOO/RAC-Board` and install.
4. Play Ratchet & Clank (PAL or NTSC-U) or Going Commando (PAL, USA v1.01 or USA v2.00) and press **D-pad Up** to get on. In Ratchet & Clank the board comes once you own the game's Hoverboard (Skid gives it on Aridia).

## Controls

The board takes these buttons only while Ratchet rides. On foot the game's controls are unchanged.

| Action | Pad | Jak II |
|---|---|---|
| Get on and off | D-pad Up (or D-pad Down, L2+R2, or R2) | R2 |
| Jump (hold for higher) | Cross | Cross |
| Spin (stick left or right), flip (stick up or down) | R1 or R2 | R1 |
| Grind a rail | Hold R1 or R2 with Cross | Circle or Square |
| Duck, duck jump, grabs in the air | L1 | L1 |
| Manual: land holding L1, balance with the left stick | L1 + left stick | (RAC-Board's own) |

- No weapons or gadgets on the board: his hand is empty while he rides, and Circle and Triangle do nothing. Square keeps the game's job. A weapon picked in the pause menu while riding goes to his hand when he gets off.
- In a trick a faint ring under Ratchet points where the board's nose is (the light orange pointer), and a dot shows where he is going: land with the two together for the boost. Within 40 degrees counts, and the board eases straight as it lands.
- **Manual.** Land holding L1 to ride on the board's tail. Each second adds points and the combo goes on into the next jump. Keep the mark in the middle of the bar with the left stick (push it the other way from the mark), or he bails and loses the combo. Let go of L1 to bank the points.
- The spin, grind and duck buttons can be changed in the mod's settings (Jak II's layout too).
- **Board camera** (off by default) is Jak II's camera. The right stick swings it round.
- On a keyboard, **B** gets on and off (you can rebind it).

## Build

```sh
python3 tools/fetch_sdk.py        # the OpenRAC SDK that sdk.lock pins, into .sdk/
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build
```

To build against an OpenRAC checkout instead, pass `-DOPENRAC_SDK=<checkout>/sdk`.

Push a tag `v<version>` and the build workflow publishes a release the launcher can install.

## Docs

| Page | What |
|---|---|
| [How it works](docs/how-it-works.md) | The frame, the folders, the rails |
| [Jak II parity](docs/jak2-parity.md) | What is the same as Jak II, what changed, what is missing |
| [Glitches](docs/glitches.md) | The board glitches the mod keeps |
| [Contributing](CONTRIBUTING.md) | Commit rules |

## Credits

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/readme/credits-dark.svg">
    <img src="docs/readme/credits-light.svg" alt="OpenRAC and OpenGOAL, with a heart between them" width="577">
  </picture>
</p>

- [OpenGOAL](https://github.com/open-goal/jak-project) for the decompiled Jak II code the board is ported from.
- [OpenRAC](https://github.com/OpenRAC/OpenRAC) for the native Ratchet & Clank and Going Commando and their mod interface.

## Licence

MIT ([LICENSE](LICENSE)). Files ported from OpenGOAL are also under OpenGOAL's ISC licence ([THIRD_PARTY.md](THIRD_PARTY.md)).
