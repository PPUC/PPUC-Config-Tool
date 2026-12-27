# Third-Party Notices

The PPUC Config Tool is licensed under the GNU General Public License, version 3 (`LICENSE`). Its
packages contain the following software of others, under their licenses.

## Qt

The Qt framework (Qt Core, Qt Gui, Qt Widgets, Qt Network, Qt Qml, Qt Multimedia, Qt Multimedia
Widgets, Qt PDF and Qt PDF Widgets where built in, Qt WebView on macOS, and their platform, media
and web view plugins), by The Qt Company and
contributors, under the GNU Lesser General Public License, version 3. Source: https://www.qt.io/.
Qt Multimedia's media plugin may bring FFmpeg's libraries (LGPL 2.1 or later,
https://ffmpeg.org/) as Qt builds them. Qt PDF contains PDFium (BSD 3-Clause and Apache 2.0,
https://pdfium.googlesource.com/pdfium/).
The packages contain Qt's libraries unmodified, as shared libraries (frameworks on macOS), so
that they can be replaced.

## yaml-cpp

YAML parser and emitter, https://github.com/jbeder/yaml-cpp, linked statically.

Copyright (c) 2008-2015 Jesse Beder.

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and
associated documentation files (the "Software"), to deal in the Software without restriction,
including without limitation the rights to use, copy, modify, merge, publish, distribute,
sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or
substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT
NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT
OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## miniz

Zip and deflate library, https://github.com/richgel999/miniz, linked statically.

Copyright 2013-2014 RAD Game Tools and Valve Software
Copyright 2010-2014 Rich Geldreich and Tenacious Software LLC

All Rights Reserved.

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and
associated documentation files (the "Software"), to deal in the Software without restriction,
including without limitation the rights to use, copy, modify, merge, publish, distribute,
sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or
substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT
NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT
OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## WS2812FX

The LED effect library io-boards runs, linked statically for the LED effect preview
(`libs/WS2812FX`): https://github.com/PPUC/WS2812FX at commit `0f99243`, a fork of
https://github.com/kitesurfer1404/WS2812FX. MIT license:

The MIT License (MIT)

Copyright (c) 2016 Harm Aldick

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## Blockly

Google's Blockly 12.5.1 and its Lua generator, built into the app and ppuc-config to turn a
rule's blocks into its Lua, and into the app's blocks editor (`libs/blockly`):
https://github.com/RaspberryPiFoundation/blockly. Copyright Google LLC and the Raspberry Pi
Foundation. Licensed under the Apache License, Version 2.0
(https://www.apache.org/licenses/LICENSE-2.0); the software is distributed on an "AS IS"
basis, without warranties or conditions of any kind. The PPUC blocks and toolbox beside it
(`libs/blockly/ppuc-blocks.js`, `ppuc-toolbox.js`) are config-tool's, under this project's
GPL-3.0.

## ppuc's rules simulator

`libs/ppuc-lua/sim.lua`, from https://github.com/PPUC/ppuc (`lua/sim.lua`), under the GPL-3.0 as
this project.

## The GCC runtime (Windows packages)

libstdc++, libgcc and libwinpthread of MinGW-w64, under the GNU General Public License with the
GCC Runtime Library Exception, and the MinGW-w64 licenses.

## Lua

The Lua 5.5 compiler, https://www.lua.org/, linked statically: the rules editor compiles rules
with it to check them.

Copyright (C) 1994-2026 Lua.org, PUC-Rio.

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and
associated documentation files (the "Software"), to deal in the Software without restriction,
including without limitation the rights to use, copy, modify, merge, publish, distribute,
sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or
substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT
NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT
OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
