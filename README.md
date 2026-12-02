# KnightDrum

KnightDrum is a drum machine plugin (VST3 / AU) inspired by the LinnDrum, by **Knightsnare**. It has three machines in one (1980, 1982 and 1984), 297 factory beats, the original way of programming with live record, error correct, timing and songs, plus step record, an 808-style step sequencer, 378 swappable sound chips (PROMs) and individual outputs.

All sounds are synthesised by KnightDrum itself. It contains no samples from any other machine.

## Get KnightDrum

**Ready-to-use installers.** Signed and notarised for Mac, plus Windows and Linux, at [knightsnare.com](https://knightsnare.com). Buying a copy is what keeps KnightDrum developed.

**Build it yourself.** It's free under the licence below.

## Building

You need CMake 3.22+ and a C++17 compiler. JUCE 8.0.4 is downloaded automatically on the first build.

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

The plugins end up in `build/KnightDrum_artefacts/Release/`.

**Linux** also needs these packages:

```
sudo apt-get install libasound2-dev libfreetype6-dev libfontconfig1-dev libx11-dev libxrandr-dev \
  libxinerama-dev libxcursor-dev libxcomposite-dev libxext-dev libgl1-mesa-dev
```

**Mac installer.** Run `./make_installer.sh` to build a universal AU + VST3 and package it as a `.pkg`.
- Without an Apple Developer ID, you get an installer for your own Mac.
- With a Developer ID, the installer is signed and notarised. The notarisation login is read from a `notarytool` keychain profile on your Mac and is never stored in this repository.

**Tests.** Configure with `-DKD_BUILD_TEST_HOST=ON` and run `KnightDrumWorkflowTest`.

## Contributing

Bug reports and pull requests are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md).

## Licence

KnightDrum is free software. You can redistribute it and/or modify it under the terms of the GNU Affero General Public License, version 3 or later. See [LICENSE](LICENSE).

It's built with [JUCE](https://juce.com), used here under the AGPLv3, and the VST3 SDK (MIT).

**Names and logo.** "KnightDrum", "Knightsnare" and the KnightDrum logo are not covered by the licence. If you distribute a modified version, please give it a different name so people aren't confused about where it came from.

LinnDrum, LM-1, Linn 9000 and the other machines mentioned are trademarks of their respective owners. They're named only to describe the style of the sounds, and KnightDrum is not affiliated with them.

Copyright © 2026 Knightsnare
