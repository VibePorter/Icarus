# Audio

Sound banks, the device interface, miniaudio and end types. The newest section is first. Test counts are those of the day a section was written.

## Groups, pitch and reverb (2027-01-01)

Every sound belongs to a group. The table is in `globalsoundinfo.drm`, behind the object's tuning data: 93 groups in a tree, 43 reverb presets, and which groups the volumes of the options change. `cdcSound/SoundGroups.cpp` follows the code of retail (0x5F29F0, 0x5F86A0, 0x5F0620):

* Volumes and reverb multiply down the tree, pitches add up, and a paused group pauses all below it. A sound without a group counts as an effect. Main group 0 has a volume of 0.7, so **everything is quieter than before**.
* Scripts fade volume, pitch, filter and reverb of a group or pause it (`soundgroup` 1 to 9), and steps 0x1F and 0x20 of uber objects fade volume and pitch. A new level puts the groups back, except those of the options.
* The filter is stored but not heard. Retail's update of voices does not use it either.
* An Assignment now applies its pitch, its reverb and its group, next to its volume. Pitch is in semitones.
* `reverb` 1 and `reverbpreset` 1 choose the room. FMOD uses its own reverb. For miniaudio there is `cdcSound/Reverb.h`, fitted to measurements of FMOD: in 16 rooms the level differs by up to 4.2 dB while it is within 25 dB of its start. Early reflections alone end sooner than in FMOD. Sounds whose reverb is below 0.2 get none.

Missing: delays, distances and the limit of how many may play at once of an Assignment, and the group changes of sequencers (0x604FD0).

Checks: `sound_layout` covers the table with malformed cases, `native_methods` the script functions, `audio_compare` pitch and reverb against FMOD. In a 20-second run of the opening level without a sound device, the table loads on both widths, and a line of Megan gets the voice group at 0.7. Nobody has listened to any of it.

## Sound through doors

Read in retail and tested with made-up rooms. Nobody has heard it.

A level can have rooms for sound (`Level` +28): boxes joined by portals. A door usually is a small room of its own, with an openness from 0 to 1 that step 0x36 of its object changes (0x70C4C0). `cdcSound/SoundRooms.cpp` finds the way from the listener to each sound (0x5E2AC0, 0x5E5B90):

* The way bends around the edges of the portals. Its length replaces the straight distance, and the sound comes from where the way begins.
* Each time the openness of a room halves, the way gets 4740.834 units longer. That is more than the usual radius, so a half closed door already silences most sounds. At 0.0001 or less nothing passes.
* Up to three ways count for the direction, the shortest one for the distance. Without a way there is silence.
* Sounds with flag 0x200, and levels without rooms, use the straight line.

The usual radius (3160.556), the distance of full volume (158.028) and the three curves now come from `globalsoundinfo.drm` (+30). Before, 4000 was assumed for all sounds. Sounds that bring their own radius use it, and a radius of 0 means heard everywhere (0x5E69C0).

Different from retail: it also joins the rooms of two levels. Here sound between two levels takes the straight line.

## Stitching and volumes (2027-01-01)

Automatic fire is a Stitching (type 16): a wave that repeats, and a second one for its end. `SoundPlexStitching` was a stub and plays it now. From the code of the installed 32-bit executable (0x771030, 0x7711F0, 0x770FA0 and 0x5F8A90):

* The first wave begins after the delay of its part. Only the first part is ever played.
* End goes over to the second wave. It takes the first point whose time and window are not over yet, in the current round of the first wave. If the mixer is past it, one of the next has to do.
* The first wave stops and the second begins on the same tick of the mix clock. There is no crossfade. Without a point left, the first one just stops.
* Times of points are rounded to ticks of 1/48000 s, but the time that has passed and the step from one point to the next are cut off. The very end of a round still belongs to it. Ours rounded everything and was often one tick off. This was compared with the code of retail, see [COMPARE](COMPARE.md).
* End types 0, 2 and 3 cancel it before the first update. Type 6 stops it at once, all others let the end play. Unloading a unit therefore uses type 6 for its markers now, as its samples go away.

For this, `AudioChannel` has `StopAt` next to `StartAt`, in all three devices. In FMOD it is FMOD_DELAYTYPE_DSPCLOCK_END.

**An Assignment now applies its volume**, with its random variation (0x5F4140, 0x5F00E0). Volumes multiply down the tree, and `SoundOwner::controls` begins with 1. Until now all sounds were played at full volume, so **most effects and voices are quieter than before**, and their balance changes. Streams keep the volume they had when they started. The stream of the main menu is started past its Assignment, so it stays as loud as it was.

All sounds of the installed archives were read with a separate script (15511 archives with resources, 102161 Assignments and 19 Stitchings, counting copies). All of them fit the checks of the converter. About half of the Assignments have a volume of 1.0, 0.8 and 0.6 are the next most common, and 128 are above 1, which the devices limit to 1. All Stitchings have one part with nine points.

Missing from Assignment: delay, distances, the time until it ends, and how many of a group may play at once. Envelope and TimeIn are still stubs.

Checks: MSVC 19.44, RelWithDebInfo, Rust off. All configured tests pass, 49 for x64 and 51 for Win32, and 45 and 47 with AddressSanitizer. Linux was not run.

* `sound_layout` holds the trigger for 1 frame up to 3 seconds at 30, 60 and 144 updates per second. Each time the number of shots heard is the number fired, and the end begins where the first wave stops. It also covers all end types, volumes that multiply, absent waves and points, and 9 new malformed cases (49 in all).
* `audio_compare` has two new cases in which miniaudio and FMOD stop on the same sample.
* Nothing was listened to and the game was not run.

## Main menu background stream

The main menu played no background sound because `EngineMenu` only handled ActionScript `PlaySound` requests. Its idle movie made none in a 180-frame standalone trace. The installed Director's Cut menu descriptor includes sound DTP 87189, named `scaleform/pausemenu/mainmenu.snd` in the local DTP index. In the loaded data it is an assignment, then an envelope, then a stream named `scaleform\pausemenu\pausedambience`. The stream file is present in the installed archive. This is the authored menu background cue; the `menutheme` streams in the map selector and pause menu paths are not in this menu's sound list.

`EngineMenu` now starts that stream once on title activation, routes it to the Music volume, stops it when New Game starts or the menu is destroyed, and starts it again on return to title. It follows the two wrappers in the loaded native data and checks that a voice was made. It reports an absent or unsupported cue instead of inventing one. The general `SoundPlexEnvelope` is still a stub, so this direct stream path does not reproduce any envelope shaping it might have applied. The retail executable's timing and audible mix have not been compared by ear.

Verification on 2027-01-01: MSVC 19.44, RelWithDebInfo, Rust off. `cmake --build <icarus-ui-engine64> --config RelWithDebInfo --target dxhr --parallel 8` and the matching Win32 build passed, both with `ENABLE_FMOD=OFF`. With `BIGFILE` pointing to the locally installed archive, `ICARUS_AUDIO=silent` and `ICARUS_MENU_SMOKE=idle`, both widths started the stream and passed. On x64, `newgame` started the stream, entered the level and completed 90 world frames. On both widths, `pause-title` started it on initial title and each of two returns, with zero live units at each return and exit code 0. Full standalone suites passed 44/44 x64 and 46/46 Win32, including the Win32 FMOD comparison. The first incremental Win32 suite build failed to link `script_exec` from stale objects; a fresh build through the source junction passed. No audible check was made; these runs verify loading and voice creation on the silent backend.

An additional x64 `idle` run with `ICARUS_AUDIO=miniaudio` selected the real miniaudio device, started the same stream and exited 0. It was not monitored by ear.

An x64 AddressSanitizer engine build with `/fsanitize=address` for C and C++ also linked. Its `pause-title` run with the locally owned archive and silent audio completed both title returns with exit code 0 and no sanitizer report. This exercises stream ownership in the DX11 menu loop; no hardware audio output or retail executable was compared. Win32 ASan and Linux were not run.

Commands (the source junction points at this checkout; its path avoids the apostrophe in the installation path for MSBuild):

```powershell
cmake --build "$env:TEMP\icarus-ui-engine64" --config RelWithDebInfo --target dxhr --parallel 8
cmake --build "$env:TEMP\icarus-ui-engine86" --config RelWithDebInfo --target dxhr --parallel 8
cmake --build "$env:TEMP\icarus-ui-tests64" --config RelWithDebInfo --parallel 8
ctest --test-dir "$env:TEMP\icarus-ui-tests64" -C RelWithDebInfo --output-on-failure
cmake -S "$env:TEMP\icarus-source\tests" -B "$env:TEMP\icarus-menu-tests86" -G "Visual Studio 17 2022" -A Win32
cmake --build "$env:TEMP\icarus-menu-tests86" --config RelWithDebInfo --parallel 8
ctest --test-dir "$env:TEMP\icarus-menu-tests86" -C RelWithDebInfo --output-on-failure
cmake -S "$env:TEMP\icarus-source" -B "$env:TEMP\icarus-menu-asan64" -G "Visual Studio 17 2022" -A x64 -DENABLE_FMOD=OFF -DCMAKE_CXX_FLAGS=/fsanitize=address -DCMAKE_C_FLAGS=/fsanitize=address
cmake --build "$env:TEMP\icarus-menu-asan64" --config RelWithDebInfo --target dxhr --parallel 8
# Run the built engine from its build directory with BIGFILE set to an owned archive:
$env:ICARUS_AUDIO='silent'; $env:ICARUS_MENU_SMOKE='pause-title'; .\RelWithDebInfo\dxhr.exe
```

## Sound end types and missing animations

SoundPlexWave::End compared the wrong bits, so end types 0, 2 and 3 never cancelled a wave. The low four bits of the state are a number. The End, Update and constructor code of the installed 32-bit executable shows the intended behavior:

* A wave starts in state 2, and Update moves it to 3 unless bit 0 of the control flags pauses it. Without a voice it starts in state 5.
* End types 0, 2 and 3 only cancel a wave in state 2. One that already plays finishes by itself. Types 1, 4, 5 and 6 stop it in any state.

SoundOwner::controls is now zeroed, because the pause bit was uninitialized. Envelope and TimeIn still have End stubs, and SoundPlexStream::End does nothing.

AnimFragmentNode::SetAnimData read before the tracker array for an animation that is not loaded. An animation id of zero crashed in the next Update. Both now leave the pose unchanged. The inspector can trigger both.

tests/sound.cpp and tests/anim.cpp cover this and failed before the fixes. On 2026-12-29 the main-menu work in progress did not compile, because game/Gameloop.cpp line 5 lacked `Gameloop::` before both uses of MainMenuAction. The checks therefore ran on a copy of the tree with that line corrected, using MSVC RelWithDebInfo with Rust off:

* CTest passed 24/24 x64 and 26/26 Win32. The sound, audio and animation tests passed under AddressSanitizer on both widths.
* The hangar and Sarif HQ ran two cycles on both widths, with and without AddressSanitizer. All eight runs exited with 0, had no reports and drew the same frames as before.

## Sound banks and miniaudio

The engine can now play sound without FMOD. cdcSound/SoundBank.cpp reads FSB4 banks and cdcSound/MiniaudioDevice.cpp plays them behind the interface below. 3rdParty/miniaudio is version 0.11.26, unmodified, from commit 877ea4a7c2601c7b0f2a44e83dfac42e6470fea6 of github.com/mackron/miniaudio, public domain or MIT-0.

miniaudio provides the output device and the MP3 decoder. The mixer is ours, because the engine depends on details of FMOD Ex. They were measured by letting the bundled library render to a file:

* 2D gain per speaker is sqrt(front^2 + center^2 / 2 + back^2 / 4). Side and LFE are dropped on stereo.
* 3D is constant power by x / (|x| + |z|). Height and distance have no effect, and the speaker mix is ignored.
* Occlusion is two equal one-pole low-pass filters at 22050 * (1 - q)^2 Hz, for 3D only. Below q = 0.17 FMOD is weaker. That part is a fit to measured values, not a known formula.
* Gains change over 64 frames, resampling is linear, and volume is limited to 1.
* Sample rate and loop points come from the bank. Those of the engine are ignored, except that a loop end turns looping on.

tests/audio.cpp plays 78 cases on both libraries and compares every sample (audio_compare, MSVC x86). All of them match, with differences below 0.001 of full scale outside of volume changes. Two deliberate differences: FMOD starts compressed sounds 1024 frames late, and it does not always decode the same MP3 or ADPCM data to the same sound. The test allows for the delay and repeats FMOD up to 20 times until it matches. miniaudio gave the same output every time.

Supported are 8 and 16 bit PCM, Xbox IMA ADPCM and MPEG layer 2 and 3, mono and stereo. Layer 2 has no fixture. Other codecs, encrypted banks and more channels are rejected with a message, and the sound is then missing. Which of these the game uses is still unknown.

FMOD stays the default on x86. ICARUS_AUDIO selects fmod, miniaudio or silent when the engine starts. ENABLE_MINIAUDIO is ON everywhere. Without a usable output the engine falls back to the silent device.

Known limits:

* Sounds are decoded completely when loaded. FMOD kept them compressed, so MP3 sounds take roughly ten times the memory. This matters for Switch.
* The output is stereo, like FMOD's default here.
* All voices are mixed. FMOD mixes only the most important ones.
* The mixer holds a mutex that the engine takes for short changes.
* Music streams go through the same interface and were not tested with real data.

Verified on 2026-12-29 with the same matrix as in NATIVE_DATA.md: 20/20 CTests on MSVC Win32 Rust off and on, 18/18 on MSVC x64 Rust on and GNU x64 Rust off, 17/17 under AddressSanitizer on x86 and 15/15 on x64. One case in audio_checks (two sounds ending in the same update) was added afterwards, and only the audio and sound tests were run again, in all six. sound_bank also covers 24 damaged headers, every truncation and 60000 random corruptions. The x64 scan is unchanged at 9 failing files, now of 284. The x86 engine with -DENABLE_FMOD=OFF was built, and all three engines reached the missing BIGFILE diagnostic, which comes before audio starts.

`audio_checks output` opens the real audio device at volume 0. It is not in CTest. On this Windows machine a sound of 100 ms ended after 134 ms on x64 and 128 ms on x86. The audio tests compile and link for x86-64 and ARM64 Linux with zig but were not run there. Nothing was listened to, and no game sound was played.

Next for audio: check real banks (codec, flags, loop points) once assets are available, and compare fmod and miniaudio by ear.

## Audio device interface

cdcSound/AudioDevice.h is now the only thing the engine sees of an audio library. Sample, Voice, snd.cpp and the music menu use it, and no FMOD type is left outside FmodAudioDevice.cpp. There are two devices:

* FmodAudioDevice.cpp wraps the bundled FMOD Ex 4.26 with the calls the engine made before. It stays the reference and the default on x86.
* SilentAudioDevice.cpp plays nothing and needs no library. It does not read sound banks, so it does not know lengths: a sound ends at the first update after it starts, and one with a loop end goes on until stopped. Anything that waits for a sound continues right away.

The CMake option ENABLE_FMOD is ON for x86 and OFF otherwise. Turning it on for x64 is an error, because the bundled libraries are x86 only.

Behavior changes in the x86 engine, none exercised with game assets:

* VoiceCollection::Remove lowers the voice count. It never did, so all sound stopped for good after 512 voices.
* Uploading or playing a sample goes through one more virtual call, and each voice has one more allocation.

tests/audio.cpp runs the engine's Sample and Voice on a recording device (audio_checks), then on the silent one. On MSVC x86 it also runs them on the real FMOD library without output (audio_fmod), with a synthetic FSB4 bank. FMOD accepting that bank makes it a usable fixture for our own parser. The test also shows that FMOD loops a sound if either the bank or the engine says so. sound_layout now plays waves through the real SoundPlexWave, Voice and Sample.

Verified on 2026-12-29 with the same matrix and commands as in NATIVE_DATA.md: 18/18 CTests on MSVC Win32 Rust off and on, 17/17 on MSVC x64 Rust on and GNU x64 Rust off, 15/15 under AddressSanitizer on x86 and 14/14 on x64. The check for the loop setting was added afterwards, and only the audio and sound tests were run again, in all six. dx11_resources and dx11_draw also passed under AddressSanitizer on x64. A third x86 engine, configured with -DENABLE_FMOD=OFF, built without fmodex.dll. All three engine binaries reached the missing BIGFILE diagnostic, which comes before audio is initialized. Nothing was played audibly, and the Linux branch of the build was not configured.

## Sound on x64

cdcSound/SoundConvert.{h,cpp} builds native SoundPlex trees from the untouched payload. Nodes that are referenced from several places stay shared, and stream names are borrowed. It checks blocks, node types, that names end, the position of a choice list, and that no tree contains itself or is deeper than 256 nodes. cdcSound/SfxMarkerConvert.{h,cpp} converts a marker with its sounds and triggers, and checks that Start and End triggers only name sounds the marker has. cdcResource/SectionBlock.h holds the checked payload access that the scene and sound converters share.

* DTPDataSection converts resources of type 13, which are a SoundPlex by themselves. Their native root exists before any relocation is resolved, so others can refer to it in any order.
* ObjectSection converts the sounds in the base data. They used to keep serialized addresses.
* The string table in localstr.cpp keeps its offsets and has a separate list of pointers.

Behavior changes in the x86 engine, none exercised with game assets:

* An absent sound is skipped instead of dereferenced: in SoundPlexCollection::Create, in the sound tree UI, when a marker starts it, and when an assignment without a playable child ends.
* WaveSection ignores ids above 4095 and releases of unloaded waves.
* Sample::Upload clears all of FMOD_CREATESOUNDEXINFO. It left the last four bytes, ignoresetfilesystem, undefined.
* localstr_get returns an empty string before the table is loaded, which used to crash.

tests/sound.cpp (sound_layout) plays every known node kind through SoundPlexCollection and runs a marker through SFXMARKER_ProcessAllMarkers as the listener moves. The same expectations run on the x86 payload in place and on the converted data. It covers shared nodes, a second owner, unload and reload, the string table and 40 malformed cases. Waves and streams were stand-ins, so no audio was produced.

Verified on 2026-12-29 with the same matrix and commands as in NATIVE_DATA.md: 16/16 CTests on MSVC Win32 Rust off and on, MSVC x64 Rust on and GNU x64 Rust off, 13/13 under AddressSanitizer on x86 and x64. The 40th malformed case was added afterwards, and only sound_layout was run again, in all six. dx11_resources and dx11_draw also passed under AddressSanitizer on x64. Both engine binaries reached the missing BIGFILE diagnostic. No game assets were used.

A syntax-only MSVC x64 pass with ICARUS_NATIVE_RESOURCES now compiles 271 of 280 engine files, without pointer truncation warnings. The other 9 stop at Billboard.h (7, including those through LensFlareAndCoronaID.h), animationstategraph.h and the guard in Resolve.cpp.

Compiling is not enough. These structures hold pointers, compile for x64 and still have only their serialized x86 layout: Level, ADMD, Intro, IMFRef, UnitData, Terrain, IntermediateMesh and ScriptSound. Only the guard in Resolve.cpp keeps the x64 engine from using them now, so it must stay until they are converted. (Since then all but IntermediateMesh and ScriptSound were converted, see Level on x64.)

Known limits:

* convertSfxMarker is called by the Level conversion above, which was added later.
* The layouts of node types 9 to 15 are unknown, so their data still refers to the payload. Of Envelope only the first pointer is converted, of Assignment that and its delay and volume, of Wave only the id. The engine uses no more than that today.
* m_soundData and sfxmarker::sounds are null after conversion. No engine code uses them.
* A sound resource that is referenced by offset instead of by id gets a second copy, with its own choice list position.
* References by id are looked up while playing. A cycle through them would still hang or overflow the stack, as before.
* Sounds inside scripts (ScriptSound) are not converted. Only the decompiler uses them.
* Whether real sounds satisfy the strict checks is unknown. x86 does not apply them.

Existing behavior found on the way, left unchanged: SFXMARKER_Create never frees its handles, and starting a sound that cannot be played leaks its SoundOwner. Streams also leaked; since 2026-12-31 they are freed when their voices end.

Next independent step: Level with ADMD, Intro, IMFRef, UnitData and Terrain, which connects the scene cell and marker conversions. Billboards and the animation state graph remain after that. Validating x86 and the converters with locally owned game assets is the other open item.
