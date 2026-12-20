# Third-party software in Aravel

Aravel by Studio9 is free software under the **GNU General Public License, version 3** (see `LICENSE`). It contains
the third-party components below. The full licence texts are in the `licenses/` folder that comes with every
download (and in `build/licenses/` after a build); the source code of all components is public.

| Component | What it is used for | Licence | Licence files (`licenses/`) |
| --- | --- | --- | --- |
| [JUCE](https://juce.com/) 9 | application framework, audio I/O, the FLAC and Ogg Vorbis codecs listed below | dual licence: GNU Affero General Public License v3 or the commercial JUCE 9 licence; Aravel uses the AGPLv3 option | `JUCE-LICENSE.md`, `JUCE-JUCE.spdx.json` (JUCE's inventory of the third-party code inside it) |
| [LAME](https://lame.sourceforge.io/) 3.100 | MP3 encoder (statically linked) | GNU Library / Lesser General Public License, version 2 or later (`LAME-COPYING.txt` is the Library GPL, version 2) | `LAME-*` |
| libFLAC (inside JUCE) | FLAC encoder / decoder | BSD-style licence (Xiph.Org Foundation) | `libFLAC-*` |
| libogg and libvorbis (inside JUCE) | Ogg Vorbis encoder / decoder | BSD-style licence (Xiph.Org Foundation) | `libogg-*`, `libvorbis-*` |
| libopus (inside JUCE 9) | Opus codec; not used by Aravel's features, its licence is shipped because JUCE may compile it in | BSD-style licence (Xiph.Org Foundation and others) | `libopus-*` |
| Steinberg ASIO SDK 2.3 (Windows builds only) | ASIO audio drivers | GNU General Public License, version 3 (the open-source option of the dual licence) | `ASIO-SDK-LICENSE.txt`, and `third_party/ASIOSDK/` in the source |

## Notes

- **LAME** is licensed under the LGPL (version 2 or later), which allows it to be combined with GPLv3 code. It is built
  from the unmodified LAME source (only the encoder, `libmp3lame`; LAME's decoder and command line program are not
  used) and linked statically. The LAME source is downloaded by the build (see `cmake/Lame.cmake`) and is available at
  <https://lame.sourceforge.io/>. Because the complete source code of Aravel is public, anyone can rebuild Aravel with
  another version of LAME (`-DTS9_LAME_DIR=<folder>` or `-DTS9_LAME_VERSION=<version>`).
- **libFLAC, libogg, libvorbis** are BSD-style licensed; their copyright notices and conditions are in the licence files
  listed above and must stay with every copy of the program, in source and in binary form. Their names may not be used
  to endorse or promote Aravel without permission.
- **MP3:** the patents on MP3 encoding have expired (the licensing programme ended in April 2017), so no fee is due for
  the encoder. "MP3" is used as a plain format name; the MP3 logo is not used.
- The word "ASIO" and the Steinberg ASIO logo are trademarks of Steinberg Media Technologies GmbH (see README,
  *Trademarks and disclaimer*).

If you distribute a build of Aravel, include this file and the `licenses/` folder, and make the source code of that build
available under the terms of the GPLv3.
