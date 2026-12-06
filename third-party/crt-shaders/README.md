# The CRT shaders

Files of the libretro `slang-shaders` repository, **unmodified**, at commit `02bf134555c4595bd6b69be89feaff923da83754`. The paths are those of the repository (`crt/...`). **Do not edit them**: `SOURCES.txt` holds the SHA-256 and size of every file, and `ctest slang` compares them. Git keeps their bytes as they are (`.gitattributes`).

| Preset | Shaders | Author and licence |
|---|---|---|
| `crt/crt-guest-advanced-ntsc.slangp` | 19 passes: `crt/shaders/guest/advanced/*.slang`, `.../ntsc/*.slang`, `crt/shaders/guest/hd/*.slang`, the lookup textures `.../lut/*.png` | Copyright (C) 2018-2025 guest(r), GNU GPL version 2 or later |
| `crt/zfast-crt-composite.slangp` | `crt/shaders/zfast_crt/zfast_crt_composite.slang` | Copyright (C) 2017 Greg Hogan (SoltanGris42), blur by metallic77, GNU GPL version 2 or later |
| `crt/crt-aperture.slangp` | `crt/shaders/crt-aperture.slang` | CRT Shader by EasyMode, "License: GPL" (version not stated) |

The licence text is `COPYING-GPL-2.0.txt`; `slang-shaders-README.md` is the repository's own README.

The shaders are **not part of this project's own code**: they are separate files that the program is to read and hand to the graphics driver (`docs/shader-readers.md`). Each keeps its own licence header. Before any release this has to be looked at again (ADR-0001, ADR-0012).
