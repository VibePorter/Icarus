# Video playback (2026-12-31)

## Scope and evidence

The engine now streams CRI USM from the installed archive. The AMD Gaming Evolved
logo starts on ordinary title boot, and the opening sequencer video ID `0x7cf7`
starts when New Game reaches its video action. Escape or Space skips either.
Video events are delivered to the sequencer; a missing or unsupported asset is
reported and counts as started and over at once, so that graphs go on.

Like retail, a skipped video sends "skipped" (`0x814A81`) and then "ended", which
retail sends for every video that goes away (`0x813D46`). All 39 graphs that
wait for videos wait for "ended", two of them also for "skipped".

The picture follows the sound while some is queued, else the time of the game
(`VideoClock`). In four of the 63 installed videos the sound ends about a second
before the picture. Unknown chunks whose name starts with `@` are passed over:
six videos have cue points (`@CUE`). Sound that cannot be decoded leaves the
picture running. While a video shows, the game gets no input, and the key that
skipped it does nothing else until it is released.

The gfxvideo DTP record contains a source AVI path at offset `0x60`. Replacing
the extension with `.usm` resolves the installed video under
`pc-w\design_database\videos`. The installed opening USM contains MPEG-2 video,
eight `@SFA` audio channels and subtitle chunks. This implementation decodes
audio channel 0 as unencrypted mono or stereo ADX, here 44,100 Hz stereo. Its header declares
9,273,204 samples per channel, and the full local stream decodes to that count.
Channel 0 has music and effects, and channel `1 + language` the speech of a
language, which the tracks of the record confirm (0x812AB0). `AudioMixer.h` adds
the English speech to channel 0 with the volumes of the record (2027-01-01). So
the opening video should have its voices now; nobody has listened to it. The last ADX frame is an end marker. The silent audio
backend and `ICARUS_VIDEO_SMOKE` decode audio but intentionally use no output
device. Ordinary playback uses a dedicated XAudio2 voice, its played-sample
clock for picture timing, and the Dialog volume setting for the mixed track.

`AdxDecoder` validates the header, stream format, complete stereo frame groups,
frame scales and declared sample count. PCM remains in owned buffers until
XAudio2 finishes them. Skipping and shutdown destroy the voice before buffers.
The output probe submits a two-second slice and checks that the voice consumes
it. The synthetic test uses no installed assets. The probe reads local assets
without writing any into the tree.

## Decoder

`Mpeg2Decoder` uses `3rdParty/pl_mpeg` on all systems. Windows had Media Foundation until
2027-01-01. Outside of Windows `VideoAudio` uses miniaudio instead of XAudio2. Linux gets the
same code, but was not tried.

The videos are MPEG-1 by syntax: none of the 63 has the sequence extension of MPEG-2.
They differ from the standard in one point. Their intra DC coefficients have 11 bits
instead of 8. The encoder notes that in the user data, as `IDCPREC` with the value 3.
A decoder that ignores it shows blocks with far too much contrast. The decoder of
macOS (VideoToolbox) does that, so it is not used. Media Foundation was worse: in the opening
video nothing but smeared red and blue areas was left, and some frames came out of order. The quantization matrices also change within
some videos. `3rdParty/pl_mpeg/README.md` lists what was changed in the library.

Checked on macOS arm64 on 2026-12-31:

* All 63 videos decode completely: as many frames as packets, rising times, and all
  declared samples of channel 0. One frame of each was looked at. Decoding takes about 1 ms
  per 1280x720 frame.
* Parts of five videos decode without reports from the address and undefined
  behavior sanitizers.
* `ICARUS_VIDEO_SMOKE=boot`: the logo ends at 6.067 seconds. `full`: the opening video
  ends at 210.250 seconds. Both match Windows. With `ICARUS_VIDEO_AUDIO_SMOKE=1` the
  audio clock ran.
* In a normal run the opening video played for 20 seconds with its picture in the window and
  sound samples reaching Core Audio. Other keys did nothing, Escape skipped it, and the level
  went on.

Checked on Windows on 2027-01-01, x64 and x86: all 63 videos decode completely, with as many
frames as packets and rising times. Four frames of the opening video were looked at next to those
of Media Foundation, and are right. In the accelerated run it ends at 210.250 seconds, with the same hash
of the first frame on both widths (`75c4351ce7591a84`). All four test suites pass. Not checked: the picture
in the window at normal speed, and sound. Hashes and frame counts in the older checks below are from Media Foundation.

## Checks

Toolchain: MSVC 19.44, Ninja, `RelWithDebInfo`, x64 and x86, Rust disabled.
Build directories were configured with `cmake -S . -B
<build>-engine<width> -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
-DICARUS_TESTS=ON -DICARUS_DX11_PROBE=ON -DICARUS_RUST=OFF` and
`cmake -S tests -B <build>-tests<width> -G Ninja
-DCMAKE_BUILD_TYPE=RelWithDebInfo`, inside the corresponding Visual Studio
developer shell.
The focused and full checks used these commands for each architecture, with
`<arch>` set to `amd64` or `x86`, and `<width>` to `64` or `86`:

```powershell
cmd /c 'call "<Visual Studio BuildTools>\Common7\Tools\VsDevCmd.bat" -arch=<arch> >nul && cmake --build <build>-tests<width> -j 3'
ctest --test-dir <build>-tests<width> -R video_container --output-on-failure
ctest --test-dir <build>-tests<width> -j 3 --output-on-failure
cmake --build <build>-engine<width> --target dxhr -j 3
ctest --test-dir <build>-engine<width> -j 3 --output-on-failure
```

Focused `video_container` passed x64 and x86. With the final ADX and audio clock
edits, full engine suites passed 41/41 x64 and 43/43 x86, including the available
DX11 probes. Full standalone suites passed 38/38 x64 and 40/40 x86.

Sanitizer: configured `tests` as Debug with MSVC `/fsanitize=address /Zi`,
built `video_checks`, and ran `ctest -R video_container`. It passed on x64 and
x86. This is a non-graphics parser and ADX check, not an engine ASan run.
The commands were `cmake -S tests -B
<build>-asan<width> -G Ninja -DCMAKE_BUILD_TYPE=Debug
-DCMAKE_CXX_FLAGS="/fsanitize=address /Zi"`,
`cmake --build <build>-asan<width> --target video_checks -j 3`, and
`ctest --test-dir <build>-asan<width> -R video_container
--output-on-failure` in each developer shell.

With `BIGFILE` set to the installed `BIGFILE.000`, the local probes were:

```powershell
$part = [IO.Path]::ChangeExtension($env:BIGFILE, '.002')
<build>-tools64\usm_decode_probe.exe $part 127326208 160238336 --audio
<build>-tools86\usm_decode_probe.exe $part 127326208 160238336 --audio
<build>-tools64\usm_decode_probe.exe $part 127326208 160238336 --audio-output
<build>-tools86\usm_decode_probe.exe $part 127326208 160238336 --audio-output
```

Both widths decoded 9,273,204/9,273,204 samples with identical PCM hash
`6396416600662117143`. The output probes decoded 88,288 samples, reported the
same hash `17486366844001594367`, and XAudio2 consumed 2.002 seconds with
zero buffers pending on each width. These are decoding and device-consumption
checks; the output was not assessed by ear.

`usm_decode_probe $part 127326208 160238336 --all` also parsed the entire
opening USM and decoded 6,301/6,301 MPEG-2 frames and all declared ADX samples
on both widths. The last decoded frame is timestamped about 210.210 seconds.

The installed first-level smoke was run with `BIGFILE`,
`ICARUS_MENU_SMOKE=first-level`, `ICARUS_VIDEO_SMOKE=1`, `ICARUS_AUDIO=silent`
and an isolated `ICARUS_SETTINGS_FILE`. Both engine widths exited 0 after 600
world frames. Each logged ADX 44,100 Hz, 2 channels, 9,273,204 samples, and a
first DX11 frame at 0.067 seconds with the same readback hash
`11c645af4599fb84`. The smoke stops before the 210-second video ends.
The AMD logo reached its natural end at 6.067 seconds and returned to the menu
on both widths in the earlier boot smoke.
With `ICARUS_VIDEO_SMOKE=full`, `ICARUS_MENU_SMOKE=first-level`, and
`ICARUS_AUDIO=silent`, the opt-in accelerated run advances video time by 0.25
seconds per world frame and requires the opening video to end before its 900
frame limit. Both engine widths logged completion at 210.250 seconds and the
sequencer path observed the natural end. This is a timing and event check; it
does not model real-time audio output.

With `ICARUS_VIDEO_AUDIO_SMOKE=1` and `ICARUS_AUDIO=miniaudio`, the first-level
smoke also ran the engine's XAudio2 cutscene output on both widths. Both exited
0 with the same DX11 frame hash. At the accelerated 600-frame stop, the audio
clock had advanced 3.800 seconds on x64 and 4.730 seconds on x86, with 28 and
32 buffers still queued respectively. Those different clock values reflect
wall time in independent runs; they are not a cross-architecture audio comparison.
The x86 smoke also passed with `ICARUS_AUDIO=fmod`: its XAudio2 cutscene clock
reached 10.000 seconds, 33 buffers remained queued at the accelerated stop,
and the first DX11 frame hash matched.
For each width the engine invocation was `Start-Process -FilePath
<build>-engine<width>\dxhr.exe -WorkingDirectory
<build>-engine<width> -WindowStyle Hidden -Wait -PassThru` with the
environment above and a separate `ICARUS_SETTINGS_FILE` outside the tree.

After the review and the merge with briefings: 42/42 tests on x64 and 44/44 on
x86, and all standalone tests under AddressSanitizer, 39/39 and 41/41. The
opening video reached its end at 210.250 seconds in the accelerated run on both
widths. The survey of the 63 videos read their containers only. Not run: a video
whose sound ends early or that has cue points in the engine, skipping by key,
and the level runs. Synthetic tests cover the clock, cue points and mono sound.

## Gaps

Embedded subtitles are detected but not displayed. Speech is always English.
Encrypted ADX is unsupported. Manual viewing and
listening, real-time whole-video playback, and retail synchronization comparison
remain to be done. The DX11 readback checks
the uploaded texture, not the presented backbuffer. Vulkan has only a
standalone probe; this video path has no Vulkan or Switch implementation. Linux
was not built with it.
