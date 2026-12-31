# Video playback (worktree milestone, 2026-12-31)

## Scope and evidence

The engine now streams CRI USM from the installed archive. The AMD Gaming Evolved
logo starts on ordinary title boot, and the opening sequencer video ID `0x7cf7`
starts when New Game reaches its video action. Escape or Space skips either.
Video events are delivered to the sequencer; a missing or unsupported asset is
reported and uses the existing explicit skipped-event fallback.

The gfxvideo DTP record contains a source AVI path at offset `0x60`. Replacing
the extension with `.usm` resolves the installed video under
`pc-w\design_database\videos`. The installed opening USM contains MPEG-2 video,
eight `@SFA` audio channels and subtitle chunks. This implementation decodes
audio channel 0 as unencrypted stereo ADX, 44,100 Hz. Its header declares
9,273,204 samples per channel, and the full local stream decodes to that count.
Channel 0 is treated as the default soundtrack; its language has not been
verified by listening. The last ADX frame is an end marker. The silent audio
backend and `ICARUS_VIDEO_SMOKE` decode audio but intentionally use no output
device. Ordinary playback uses a dedicated XAudio2 voice, its played-sample
clock for picture timing, and the Dialog volume setting for the mixed track.

`AdxDecoder` validates the header, stream format, complete stereo frame groups,
frame scales and declared sample count. PCM remains in owned buffers until
XAudio2 finishes them. Skipping and shutdown destroy the voice before buffers.
The output probe submits a two-second slice and checks that the voice consumes
it. The synthetic test uses no installed assets. The probe reads local assets
without writing any into the tree.

## Checks

Toolchain: MSVC 19.44, Ninja, `RelWithDebInfo`, x64 and x86, Rust disabled.
Build directories were configured with `cmake -S C:\Icarus-video -B
C:\Icarus-video-engine<width> -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
-DICARUS_TESTS=ON -DICARUS_DX11_PROBE=ON -DICARUS_RUST=OFF` and
`cmake -S C:\Icarus-video\tests -B C:\Icarus-video-tests<width> -G Ninja
-DCMAKE_BUILD_TYPE=RelWithDebInfo`, inside the corresponding Visual Studio
developer shell.
The focused and full checks used these commands for each architecture, with
`<arch>` set to `amd64` or `x86`, and `<width>` to `64` or `86`:

```powershell
cmd /c 'call "<Visual Studio BuildTools>\Common7\Tools\VsDevCmd.bat" -arch=<arch> >nul && cmake --build C:\Icarus-video-tests<width> -j 3'
ctest --test-dir C:\Icarus-video-tests<width> -R video_container --output-on-failure
ctest --test-dir C:\Icarus-video-tests<width> -j 3 --output-on-failure
cmake --build C:\Icarus-video-engine<width> --target dxhr -j 3
ctest --test-dir C:\Icarus-video-engine<width> -j 3 --output-on-failure
```

Focused `video_container` passed x64 and x86. With the final ADX and audio clock
edits, full engine suites passed 41/41 x64 and 43/43 x86, including the available
DX11 probes. Full standalone suites passed 38/38 x64 and 40/40 x86.

Sanitizer: configured `tests` as Debug with MSVC `/fsanitize=address /Zi`,
built `video_checks`, and ran `ctest -R video_container`. It passed on x64 and
x86. This is a non-graphics parser and ADX check, not an engine ASan run.
The commands were `cmake -S C:\Icarus-video\tests -B
C:\Icarus-video-asan<width> -G Ninja -DCMAKE_BUILD_TYPE=Debug
-DCMAKE_CXX_FLAGS="/fsanitize=address /Zi"`,
`cmake --build C:\Icarus-video-asan<width> --target video_checks -j 3`, and
`ctest --test-dir C:\Icarus-video-asan<width> -R video_container
--output-on-failure` in each developer shell.

With `BIGFILE` set to the installed `BIGFILE.000`, the local probes were:

```powershell
$part = [IO.Path]::ChangeExtension($env:BIGFILE, '.002')
C:\Icarus-video-tools64\usm_decode_probe.exe $part 127326208 160238336 --audio
C:\Icarus-video-tools86\usm_decode_probe.exe $part 127326208 160238336 --audio
C:\Icarus-video-tools64\usm_decode_probe.exe $part 127326208 160238336 --audio-output
C:\Icarus-video-tools86\usm_decode_probe.exe $part 127326208 160238336 --audio-output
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
C:\Icarus-video-engine<width>\dxhr.exe -WorkingDirectory
C:\Icarus-video-engine<width> -WindowStyle Hidden -Wait -PassThru` with the
environment above and a separate `ICARUS_SETTINGS_FILE` outside the tree.

## Gaps

Embedded subtitles are detected but not displayed. Other audio channels and
encrypted ADX are unsupported and explicitly excluded. Manual viewing and
listening, real-time whole-video playback, and retail synchronization comparison
remain to be done. The DX11 readback checks
the uploaded texture, not the presented backbuffer. Vulkan has only a
standalone probe; this video path has no Vulkan or Switch implementation.
