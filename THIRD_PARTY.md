# Third-party material

## Factory samples: MuseScore_General.sf2 v0.2 (MIT)

`assets/samples/musescore_general/` holds 105 attack transients (including a
drum kit) and loops cut
from MuseScore_General.sf2 v0.2 with `tools/extract/sf2_extract.py`
(job: `tools/extract/jobs/musescore_general.json`). They are compiled into
the plugin.

Source: https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/

The full license, including the notices that must accompany every
derivative work, is in
[assets/samples/musescore_general/LICENSE.md](assets/samples/musescore_general/LICENSE.md);
the per-preset sample credits are in `SAMPLE_SOURCES.csv` next to it.

- FluidR3 (original version) by Frank Wen, Copyright (c) 2000-02
- Mono conversion (FluidR3Mono) by Michael Cowgill, Copyright (c) 2014-17
- Adaptation for MuseScore_General.sf2 by S. Christian Collins, Copyright (c) 2018-19
- Temple Blocks instrument provided by Ethan Winer, Copyright (c) 2002
- Drumline Cymbals provided by Michael Schorsch, Copyright (c) 2016

Released under the MIT license. The grand piano samples are public domain
(AKAI "Splendid Grand", per SAMPLE_SOURCES.csv).

## Fonts

`assets/fonts/` holds the fonts of the editor; they are compiled into the
plugin.

- Roboto Condensed (Regular, Bold), Copyright 2011 Google Inc., Apache
  License 2.0: [assets/fonts/LICENSE-RobotoCondensed.txt](assets/fonts/LICENSE-RobotoCondensed.txt).
  Source: https://github.com/openmaptiles/fonts (roboto)
- Roboto Mono (Regular), Copyright 2015 The Roboto Mono Project Authors,
  SIL Open Font License 1.1: [assets/fonts/OFL-RobotoMono.txt](assets/fonts/OFL-RobotoMono.txt).
  Source: https://github.com/googlefonts/RobotoMono

## Build dependencies (git submodules / fetched at build time)

| Project | License | Shipped in the binary |
|---|---|---|
| JUCE (develop, 9.0.x) | AGPL-3.0 (or commercial) | yes |
| clap-juce-extensions | MIT | yes (CLAP wrapper) |
| CLAP SDK (via clap-juce-extensions) | MIT | yes |
| Steinberg VST3 SDK (via JUCE) | MIT | yes |
| Pamplejuce cmake helpers (sudara/cmake-includes) | MIT | no |
| Catch2 3.8.1 (tests only) | BSL-1.0 | no |
