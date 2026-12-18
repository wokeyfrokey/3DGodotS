# 3DGodotS — Godot Engine 4 for Nintendo 3DS

## What is it?

**3DGodotS** is an active continuation of [SeleDreams/godot-4-3ds](https://github.com/SeleDreams/godot-4-3ds),
locked to the Godot **4.3**-era branch, targeting the fixed hardware of the Nintendo 3DS family.

The goal is to be able to develop 3DS homebrew games using the Godot Engine.

### Current status

- ✅ Compiles to a `.3dsx` and boots; GDScript runs headlessly.
- 🚧 **Renderer is not yet functional** — this is the primary work in progress.
- 🔇 Audio is stubbed via the `Dummy` driver (`ndsp` is not yet implemented).

See [ROADMAP.md](ROADMAP.md) for the development plan.

## Quick Start (Windows)

Three scripts in `tools\3ds\` handle onboarding, building, and testing:

```bat
tools\3ds\setup.bat    :: one-time: detects devkitPro, installs scons/devkitARM/3DS libs, verifies 3dsxtool & picasso
tools\3ds\build.bat    :: builds bin\godot.3ds.template_release.arm32.elf.3dsx (live output, tee'd to build_3ds.log)
tools\3ds\run.bat      :: boots the .3dsx in an emulator (Azahar preferred)
```

`setup.bat /check` runs verification only, without installing anything. To pin
custom paths (non-default devkitPro location, a specific emulator binary), copy
`tools\3ds\env.example.bat` to `tools\3ds\env.local.bat` — it is gitignored and
automatically loaded by all three scripts.

The repo is **emulator-agnostic**: [Azahar](https://azahar-emu.org) is the
preferred default, but Lime3DS and Citra are auto-detected as fallbacks, and
real hardware works via SD card (`SD:\3ds\`) or Wi-Fi streaming with `3dslink`.

## How does this work

The Godot runtime gets bundled in a `.3dsx` alongside a romfs filesystem (source in `platform/3ds/romfs`).

On startup, Godot is launched with:

```
--main-pack romfs:/Game.pck --display-driver 3ds --audio-driver Dummy
```

`platform/3ds/romfs/Game.pck` holds the bundled project. If you want to change the project
loaded by Godot on startup, you will need to replace the `Game.pck` bundled in the romfs directory.

## Is this legal?

Only open-source homebrew SDKs are used (`devkitPro` / `libctru`).
No proprietary Nintendo SDKs are used in any part of this port, so there are no legal issues with it.

## Building

### Prerequisites

- Python and SCons
- devkitPro with the `devkitARM` toolchain and `libctru`
- The following 3DS portlibs: `3ds-freetype`, `3ds-bzip2`, `3ds-libpng`, `3ds-zlib`

devkitPro install instructions are available at: https://devkitpro.org/wiki/Getting_Started

Ensure `devkitpro/tools/bin` is in your `PATH` so the build system can call `3dsxtool` and
`picasso`. You can check this by typing `3dsxtool` in the command line — if it isn't found,
add the path to your `PATH` environment variable.

### Build command

```
scons platform=3ds target=template_release devkitpro=/path/to/devkitpro
```

## Credits

- [SeleDreams/godot-4-3ds](https://github.com/SeleDreams/godot-4-3ds) — the original port this project continues
- [Godot Engine](https://godotengine.org) (MIT license)

---

# Godot Engine

<p align="center">
  <a href="https://godotengine.org">
    <img src="logo_outlined.svg" width="400" alt="Godot Engine logo">
  </a>
</p>

## 2D and 3D cross-platform game engine

**[Godot Engine](https://godotengine.org) is a feature-packed, cross-platform
game engine to create 2D and 3D games from a unified interface.** It provides a
comprehensive set of [common tools](https://godotengine.org/features), so that
users can focus on making games without having to reinvent the wheel. Games can
be exported with one click to a number of platforms, including the major desktop
platforms (Linux, macOS, Windows), mobile platforms (Android, iOS), as well as
Web-based platforms and [consoles](https://docs.godotengine.org/en/latest/tutorials/platform/consoles.html).

## Free, open source and community-driven

Godot is completely free and open source under the very permissive [MIT license](https://godotengine.org/license).
No strings attached, no royalties, nothing. The users' games are theirs, down
to the last line of engine code. Godot's development is fully independent and
community-driven, empowering users to help shape their engine to match their
expectations. It is supported by the [Godot Foundation](https://godot.foundation/)
not-for-profit.

Before being open sourced in [February 2014](https://github.com/godotengine/godot/commit/0b806ee0fc9097fa7bda7ac0109191c9c5e0a1ac),
Godot had been developed by [Juan Linietsky](https://github.com/reduz) and
[Ariel Manzur](https://github.com/punto-) (both still maintaining the project)
for several years as an in-house engine, used to publish several work-for-hire
titles.

![Screenshot of a 3D scene in the Godot Engine editor](https://raw.githubusercontent.com/godotengine/godot-design/master/screenshots/editor_tps_demo_1920x1080.jpg)

## Getting the engine

### Binary downloads

Official binaries for the Godot editor and the export templates can be found
[on the Godot website](https://godotengine.org/download).

### Compiling from source

[See the official docs](https://docs.godotengine.org/en/latest/contributing/development/compiling)
for compilation instructions for every supported platform.

## Community and contributing

Godot is not only an engine but an ever-growing community of users and engine
developers. The main community channels are listed [on the homepage](https://godotengine.org/community).

The best way to get in touch with the core engine developers is to join the
[Godot Contributors Chat](https://chat.godotengine.org).

To get started contributing to the project, see the [contributing guide](CONTRIBUTING.md).
This document also includes guidelines for reporting bugs.

## Documentation and demos

The official documentation is hosted on [Read the Docs](https://docs.godotengine.org).
It is maintained by the Godot community in its own [GitHub repository](https://github.com/godotengine/godot-docs).

The [class reference](https://docs.godotengine.org/en/latest/classes/)
is also accessible from the Godot editor.

We also maintain official demos in their own [GitHub repository](https://github.com/godotengine/godot-demo-projects)
as well as a list of [awesome Godot community resources](https://github.com/godotengine/awesome-godot).

There are also a number of other
[learning resources](https://docs.godotengine.org/en/latest/community/tutorials.html)
provided by the community, such as text and video tutorials, demos, etc.
Consult the [community channels](https://godotengine.org/community)
for more information.

[![Code Triagers Badge](https://www.codetriage.com/godotengine/godot/badges/users.svg)](https://www.codetriage.com/godotengine/godot)
[![Translate on Weblate](https://hosted.weblate.org/widgets/godot-engine/-/godot/svg-badge.svg)](https://hosted.weblate.org/engage/godot-engine/?utm_source=widget)
[![TODOs](https://badgen.net/https/api.tickgit.com/badgen/github.com/godotengine/godot)](https://www.tickgit.com/browse?repo=github.com/godotengine/godot)
