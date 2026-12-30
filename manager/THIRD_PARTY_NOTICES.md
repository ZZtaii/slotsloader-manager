# Third-party notices

Slotsloader Manager's own code is under the personal-use license in `LICENSE`. The parts below are not; each keeps its own license.

## Code adapted from Slotsloader (MIT)

`src/ModFixes.cs` ports mod-file fixes (colour-file signatures, texture versions, mip tables) from Slotsloader's `patch.cpp` and `loader_core.cpp`, which build on [SF6 Slots Loader](https://github.com/Wael3rd/SF6-SlotsLoader) by Wael3rd. Those parts are used under the MIT License:

> Copyright (c) 2026 Wael
> Copyright (c) 2026 ZZtaii
>
> Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## bcdec (MIT)

The texture decoder used for the fighter portraits (`src/TexDecode.cs`) is a C# port of [bcdec](https://github.com/iOrange/bcdec) v0.985, used under the MIT License:

> Copyright (c) 2022 Sergii Kudlai
>
> Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## Vorbis codebooks (BSD) and vgmstream (ISC)

Stage music is decoded by the Manager's own code (`src/WwiseAudio.cs`). The Vorbis codebooks it needs (`assets/wwise-codebooks.bin.gz`) come from Aoyumi's aoTuV, a tuned version of the Xiph.Org Foundation's libvorbis, in the packed form that [vgmstream](https://github.com/vgmstream/vgmstream) carries. libvorbis and aoTuV:

> Copyright (c) 2002-2020 Xiph.org Foundation
>
> Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following conditions are met:
>
> - Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.
> - Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer in the documentation and/or other materials provided with the distribution.
> - Neither the name of the Xiph.org Foundation nor the names of its contributors may be used to endorse or promote products derived from this software without specific prior written permission.
>
> THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

vgmstream:

> Copyright (c) 2008-2025 Adam Gashlin, Fastelbja, Ronny Elfert, bnnm, Christopher Snowhill, NicknineTheEagle, bxaimc, Thealexbarney, CyberBotX, EdnessP, et al
> Portions Copyright (c) 2004-2008, Marko Kreen
> Portions Copyright 2001-2007  jagarl / Kazunori Ueno <jagarl@creator.club.ne.jp>
> Portions Copyright (c) 1998, Justin Frankel/Nullsoft Inc.
> Portions Copyright (C) 2006 Nullsoft, Inc.
> Portions Copyright (c) 2005-2007 Paul Hsieh
> Portions Copyright (C) 2000-2004 Leshade Entis, Entis-soft.
> Portions Public Domain originating with Sun Microsystems
>
> Permission to use, copy, modify, and distribute this software for any purpose with or without fee is hereby granted, provided that the above copyright notice and this permission notice appear in all copies.
>
> THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.

## Octicons (MIT)

The GitHub icon on the About cards (`src/BrandGlyphs.cs`) is the `mark-github` path from [Octicons](https://github.com/primer/octicons), used under the MIT License:

> Copyright (c) 2023 GitHub Inc.
>
> Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## 7-Zip (GNU LGPL, unRAR license restriction, BSD)

When no usable 7-Zip is installed and you click Install 7-Zip or Install dependencies (or convert RAR mods to ZIP), the Manager downloads `7z.exe`, `7z.dll` and `License.txt` from [7-Zip](https://www.7-zip.org) by Igor Pavlov, unmodified, from this project's `tool-7zip-26.00` release (size and SHA-256 checked) into its `7-Zip` folder, so RAR and 7Z archives can be read on a PC without 7-Zip installed. The Manager runs `7z.exe` as a separate program and does not link to it. 7-Zip's own license file, `7-Zip\License.txt`, ships beside them and applies to those files:

> 7-Zip Copyright (C) 1999-2026 Igor Pavlov.
>
> - 7z.dll: the GNU LGPL as main license for most of the code; the GNU LGPL with the "unRAR license restriction" for some code; the BSD 3-clause and BSD 2-clause licenses for some code.
> - All other files: the GNU LGPL.

The unRAR code may be used only to extract RAR archives, not to re-create the RAR compression algorithm. The 7-Zip source code is available at [www.7-zip.org](https://www.7-zip.org). The version and SHA-256 of the bundled files are listed in each release's `VALIDATION.txt`.

## Inter (SIL Open Font License 1.1)

Linux packages bundle unmodified Inter 4.1 Regular, Bold, Italic and Bold Italic by the Inter Project Authors. The original license is in `assets/fonts/OFL-Inter.txt` in source and `app/Fonts/OFL-Inter.txt` in Linux packages. The fonts come from the [official Inter 4.1 release](https://github.com/rsms/inter/releases/tag/v4.1); Windows continues to use its system Segoe UI font.

## Liberation Mono (SIL Open Font License 1.1)

Linux packages bundle unmodified Liberation Mono 2.1.5 Regular, Bold, Italic and Bold Italic. Copyright Google Corporation and Red Hat, Inc. The original license is in `assets/fonts/OFL-Liberation.txt` in source and `app/Fonts/OFL-Liberation.txt` in Linux packages. Fonts come from the [official Liberation 2.1.5 release](https://github.com/liberationfonts/liberation-fonts/releases/tag/2.1.5). Windows continues to use Consolas.

## Brand marks

The Discord, Nexus Mods and Patreon logos on the About cards and in the status bar are trademarks of their owners. They are used only to link to those services. ColorSync's mark is ZZtai's own. The BrewedVFX logo on the Credits card (`assets/brewedvfx.png`) belongs to BrewedVFX and is shown only to credit their testing and link to their page.

## At run time

The Linux installer uses Bottles to download Microsoft .NET Framework and GDI+ under their respective Microsoft licenses. GDI+ is verified and loaded privately by the installed application for smooth drawing. These Microsoft runtime files are not redistributed in the Manager package.

Fighter portraits and stage names are read from your own installed game and cached in `Data\portraits`; they are not part of this app. The optional Assistant sends your requests to Anthropic's API with your own key.
