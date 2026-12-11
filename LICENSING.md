# Licensing

FM1-LA is a fork of FM1-GM (https://github.com/jartificer/fm1-gm) with a new sound engine. The LA engine (`firmware/src/dsp/gm.c`, `la_types.h`), the PCM bank generator (`tools/gen_la_pcm.py`), the patches (`tools/gen_la_patches.py`) and the level tools are new to FM1-LA, under the same licence. Every sound of FM1-LA is synthesized by its own code: no samples are taken from any instrument, and the patches and their names are original. FM1-LA is not affiliated with Roland; "D-50" names the instrument whose style it follows.

The notes below are FM1-GM's. FM1-GM is free software under the GNU General Public License, version 3 only (`LICENSE`).

It is built on, and includes code from:

- [Felucca](https://github.com/hugelton/Felucca) by Leo Kuroshita (@kurogedelic), Hügelton Instruments, GPL-3.0: the FM-1 hardware layer, the update loader, the package tools, the installer and the rescue tool.
- [X0X](https://github.com/charlesvestal/fm1-x0x) and [FoMni](https://github.com/charlesvestal/fm1-fomni), GPL-3.0: the platform interface, the panel map, the flash store and the host test harness.

The GM engine, the sequencer, the song storage and the UI are new to this project. The General MIDI program and drum names are the standard GM1 names.

FM1-LA does not use FM1-GM's SoundFont (`assets/soundfont/fm1gm.sf2`, still in the tree for FM1-GM's tools), a reduced version of the Fluid R3 GM SoundFont, Copyright (c) 2000-2002, 2008 Frank Wen and 2008 Toby Smithe, MIT License (`assets/soundfont/LICENSE`).

Fonts in `assets/fonts/`:

- Barlow Semi Condensed, SIL Open Font License 1.1 (`Barlow-OFL.txt`).
- Terminus, SIL Open Font License 1.1 (`Terminus-LICENSE.txt`).

The JieLi toolchain and the AC79 SDK are not part of this repository; the build fetches them.

M-VAVE and FM-1 are trademarks of their owner. This project is not affiliated with M-VAVE.
