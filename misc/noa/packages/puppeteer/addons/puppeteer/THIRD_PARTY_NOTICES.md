# Third-party notices

Puppeteer's own code is under `LICENSE-NOA.md`. The parts below were written after the work of other projects, which are
licensed under the MIT License. Their copyright notices and the licence text are kept here, as the licence asks.

## mesh-avatar-studio

The project is https://github.com/shinshin86/mesh-avatar-studio (MIT). The cue file layout (a list of timed expressions and motions) is the one of its `my-avatar` performer, so the same sender can feed both; no code is taken for it. The deformation check (`editor/rig_check.gd`) takes the kinds of measurement (flipped triangles, area ratio, stretch, vertex displacement and
jitter over stress poses and motions) from its `docs/quality.md`; the code is written for Puppeteer's figures. The idea of a skill that lets an AI agent build avatars follows its `create-avatar` skill; `skills/create-figure/SKILL.md` is written for Puppeteer's own tools and copies none of its text.

`speech/puppeteer_vowel_detector.gd` is a GDScript port of its vowel detector, `packages/runtime/src/engine/vowel-detector.ts` (the
loudness gate, the reduction to about 8 kHz with a windowed-sinc filter, the pitch search 55-425 Hz, the order-10 linear prediction with
the Levinson-Durbin recursion, the Goertzel bands, the voiced-harmonics test and all the thresholds that tell a, i, u, e and o apart).
The constants and the algorithm are taken over; the code is new. The licence is the one printed below.

```text
MIT License

Copyright (c) 2026 Yuki Shindo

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
```

## Keshin2D

The lip analysis behind the vowel files (`js/lipsync.js` of Keshin2D, https://github.com/rotejin/Keshin2D, ported to Python
in layered-avatar-studio's `tools/voice/analyze_vowels.py`) is the origin of the vowel format and of the constants above.
Its licence:

```text
MIT License

Copyright (c) 2026 ろてじん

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
```
