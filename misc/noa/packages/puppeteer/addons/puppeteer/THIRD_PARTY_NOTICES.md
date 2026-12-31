# Third-party notices

Puppeteer's own code is under `LICENSE-NOA.md`. The parts below were written after the work of other projects, which are
licensed under the MIT License. Their copyright notices and the licence text are kept here, as the licence asks.

## layered-avatar-studio (ideas, and the option names and defaults of the lip track)

Puppeteer's chain physics, speech cues, lip track and calm idle are our own code (since 0.28.1 to 0.28.4) and take nothing from
layered-avatar-studio (https://github.com/ushifuton/layered-avatar-studio) except what is listed here: the idea of computing the
mouth of a whole sound in advance with windows centred on each moment, so that it can run ahead of the sound; the names and
default values of the two options `smooth` (0.08 s) and `lead` (0.02 s) of `speech/puppeteer_lip_track.gd` and
`puppeteer_speaker.gd`; and the idea of a calm idle in which the eyes lead and the head follows (`speech/puppeteer_calm_idle.gd`).
The licence of that project is kept here because of these:

```text
MIT License

Copyright (c) 2026 Tenshi Hinanawi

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

The sample model that comes with layered-avatar-studio has its own licence (no redistribution, no
AI training) and is **not** part of Puppeteer and was never copied.

## mesh-avatar-studio

layered-avatar-studio is derived from mesh-avatar-studio (https://github.com/shinshin86/mesh-avatar-studio), and the cue file
format is the one of its `my-avatar` performer, so the same sender can feed both. Its licence: The deformation check (`editor/rig_check.gd`) takes the kinds of measurement (flipped triangles, area ratio, stretch, vertex displacement and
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
