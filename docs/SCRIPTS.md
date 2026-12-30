# Script interpreter and native functions

What runs of the game's scripts, and what is missing. The newest section is first. Test counts are those of the day a section was written.

## Scripts that start and wait

Level units and instances now start their scripts, and scripts can sleep, wait and run in parallel. Behavior follows the 32-bit DXHRDC.exe.

* A function with a call type runs as a ScriptSequence (cdcScript/ScriptExec.cpp). It keeps its arguments and locals while it waits, and waits until everything it started has ended. SLEEP, WAIT, START, SSEQ1 to 5 and U, and PSEQ1 to 5 and U work. WAIT carries time that was too long over to the next wait.
* CALL starts an event on its own, so the caller neither waits for it nor stops with it.
* ScriptObject::Start runs the function of the current state. ScriptObject::Stop ends every sequence that runs on the object, also those that others started there, and allows no new ones until the next Start. Nothing resumes into scripts that were unloaded.
* spinnycube.cpp calls ScriptManager::Process each frame with the measured time, before the uber objects.
* An instance uses the script type of its intro, else of its objects, else the default. A unit uses its own or the default. The defaults are at 0xBC (instance) and 0xC0 (unit) in the data of "generalbank", see getDefaultScripts in game/GlobalData.cpp.
* Instances start when they are created, and the unit after all of them. On removal both stop.
* ScriptConvert.cpp now converts the state functions. It had dropped them.

Gaps:

* Native sequences (sound 27 uses, instanceref 14, cinematic 10, playerref 1 in the shipped types that were counted) stop the script with an error. So do STATE, TSSTART, TPSTART, TEND and NEW. No counted type uses the first four.
* Retail sends an instance messages before its script starts and when it stops, runs destructors in scripts, and pauses scripts in one game state. All of this is missing.
* An error in a sequence also stops the sequences that wait for it. Limits that retail does not have: 200 calls or sequences inside each other and 5,000 sequences at a time.
* Instances are still introduced after STREAM_FinishLoad, so the unit script starts there too.

tests/scriptexec.cpp covers timing, order, events, garbage collection, stopping and failures, tests/script.cpp the converted state functions, tests/level.cpp units and tests/globals.cpp the defaults. Verified on 2026-12-29 with MSVC RelWithDebInfo and Rust off:

* `cmake --build <build-dir> --clean-first` and `ctest --test-dir <build-dir> -j 4 --output-on-failure` passed 27/27 x64 and 29/29 Win32. After a last change to stream.cpp and tests/level.cpp both were built again without cleaning, with the same result. The ten memory-related tests passed under AddressSanitizer on both widths after clean builds.
* The hangar and Sarif HQ ran two cycles on both widths, exited with 0 and drew the same frames as before.
* A temporary counter on x64 showed what starts there. In Sarif HQ 2,235 scripts start per load, 482 of them of the default type. 34 have a state function and 24 of these wait. The unit scripts of both levels have no state function. After one processed frame nothing waits anymore. Each load of Sarif HQ reports 31 calls of missing native functions: instance 17 (17 times), modelmarker 1 (8) and playerref 4 (6). The hangar reports 7: instance 17 (4) and 9 (1) and actorsensor 0 (2). So these states run, but not yet to a visible result.
* The temporary script program, under AddressSanitizer, now runs sequences over up to 200 frames. In 140 DRMs 140 of 31,823 called sequences and 752 states waited, all ended, and both widths printed the same. 40,462 functions ran to the end or to their first wait and 19,234 stopped. These numbers cannot be compared with those below, where sequences ran as plain functions.
* Not run: long waits in a level (the scene runs draw only a few frames), startup without a scene, the interactive menu, Rust, GNU, Linux, and a comparison with retail at run time.

These three functions, the native sequences of sound, cinematic and playerref, and use by the player came later, see GAMEPLAY.md.

## Native functions, first batch

Scripts can now call the native functions whose engine side already exists. Behavior follows the 32-bit DXHRDC.exe.

* corebase 0 to 9, 13, 15 to 17, 19 and 20, and gamebase 2, 7 to 10, 23 to 25, 28 and 29 (cdcScript/NativeFunctions.cpp): empty debug output, random numbers, small math and the 256 sound variables. These two types still create no objects, because Instance::ScriptAndUberInitCommon writes to whatever object it gets.
* playerref 0, 2 and 3, objective 2 to 13 and mission 2 to 6 and 8 to 12 (game/script/game/NativeMethods.cpp). They use ObjectiveManager of the current player.
* stickybool, stickyint and stickyfloat can be stored and read. Setting one is not implemented and stops the script, so reading returns the default, zero.
* Every other native function still stops the script with an error.

Differences from retail and gaps:

* Random numbers come from another generator. An index outside the sound variables is reported, where retail reads or writes past the table. No sound reads the variables yet.
* Objectives and missions are looked up by id each time instead of caching a pointer. One whose data is not loaded counts as not assigned, and changing it is reported and does nothing.
* Changing an objective still gives no experience or money, sends no messages and does not save. These were TODOs in ObjectiveManager.cpp before.

Fixed in ObjectiveManager.cpp: cancelling a mission walked its objective list while each cancelled objective was moved in it, a use after free that AddressSanitizer found with the new test. A mission without data no longer crashes when it changes state.

tests/natives.cpp runs the player methods on the engine's ObjectiveManager, and tests/scriptexec.cpp covers the rest. Verified on 2026-12-29 with MSVC RelWithDebInfo and Rust off:

* CTest passed 26/26 x64 and 28/28 Win32. The nine memory-related tests passed under AddressSanitizer on both widths.
* The hangar and Sarif HQ ran two cycles on both widths, exited with 0 and drew the same frames as before. Levels do not start their scripts yet, so this only shows that nothing else broke.
* The temporary program described below, now with these functions and objective data, called the same 59,696 shipped functions under AddressSanitizer. 27,256 ran to the end instead of 23,776, and both widths printed the same, including errors and mission states. This does not show that results match retail.
* Not run: startup without a scene, the interactive menu, Rust, GNU, Linux, and a comparison with retail at run time.

Next: 15,600 of the remaining 32,440 stops need a native function. uberobjectbase 1 and 0 cause 5,440 of them. They send events to an uber object and ask for the states of its sections, see GAMEPLAY.md. actor 8 and 9, smartscript, briefing and scenarioref also need systems that do not exist here. Starting scripts, sleeping and waiting come after that.

## Native values in scripts

Scripts can now hold and copy values of native types and call their methods (CALLU, MOVEU, MOVEAU). cdcScript/NativeValues.cpp has a table of 26 plain types with their layouts, defaults and initial records, taken from the 32-bit DXHRDC.exe. ScriptConvert.cpp uses the same table for the records on x64.

* Types: symbol, vector, rotation, instanceref, unitref, scenarioref, objectref, damagetype, soundendtype, aistate, tvshow, trophy, hudgroup, pickup, accesscode, goal, barkevent, lookat, objective, mission, briefing, uberobjectevent, uberobjectquery, uberobjectsectionid, uberobjectcommand and waypointnode.
* Methods: comparisons of symbol, instanceref, unitref, scenarioref, objectref, damagetype, soundendtype, aistate, pickup, goal, uberobjectevent and waypointnode, validity of a goal, and the numbers in uberobjectevent and waypointnode. Every other method stops the script with "this native function is not implemented yet".
* instanceref method 7 and unitref method 10 return the script object of an instance or level unit. They are in _NativeScripts.cpp. stream.cpp now creates the script object of a unit from UnitData::m_scriptTypeID after loading, and drops it when the unit is removed.
* A new type derives from NativeScriptType, sets `size` and implements InitValue, CopyValue, DestroyValue and AttachValue. On x64 its initial record also needs a conversion in ScriptConvert.cpp. Values that refer to collected objects need marking, which does not exist yet.
* Copying an objective, mission or briefing does nothing, because the retail copy function is empty.

tests/scriptexec.cpp covers defaults, records, copies, arrays, arguments, null values, events and failures. tests/level.cpp covers the script object of a unit. Verified on 2026-12-29 with MSVC RelWithDebInfo and Rust off:

* CTest passed 25/25 x64 and 27/27 Win32 after clean builds. The range, collector, script, animation, sound, level and intro tests passed under AddressSanitizer on both widths, 8/8 each.
* The hangar and Sarif HQ ran two cycles on both widths, exited with 0 and drew the same frames as before. Both units got their script object in each cycle.
* The temporary program described below called the same 59,696 shipped functions under AddressSanitizer. 23,776 ran to the end instead of 14,486, and both widths printed the same. References found nothing there, because it loads no instances or units. This does not show that results match retail.
* Not run: startup without a scene, the interactive menu, Rust, GNU, Linux, and a comparison with retail at run time.

## Script interpreter, first part

ScriptObject::CallFunction now runs bytecode (cdcScript/ScriptExec.cpp), and objects have storage for their members with initial values (cdcScript/ScriptStorage.cpp). Behavior follows the interpreter in the 32-bit DXHRDC.exe.

* Works: constants, locals, members, fixed arrays of plain types, assignments, arithmetic, comparisons, conversions, jumps, type checks, all five direct calls to native and script functions, and returns. Strings are copies owned by their slot. The collector follows object members, and arguments and locals of running scripts.
* Not supported: native value types without an implementation, see above, dynamic arrays, maps, structs, creating objects (NEW), sequences (START, SSEQ*, PSEQ*, SLEEP, WAIT, and functions whose callType is not 0) and changing state. Such a script stops with an error on stderr that names the script, function and instruction, together with the scripts that called it. CallFunction then returns false. What the script did before stays done.
* Members of unsupported types stay zero, reported once for each script type. Native functions without an implementation also stop the caller.
* Limits that retail does not have: 10 million instructions for one call from the engine and 200 calls inside each other.
* Script offsets are for 4-byte pointers. x64 doubles every offset, stride and size, so each slot can hold a pointer. Native functions that get an address of script data have to use slotScale from ScriptStorage.h.
* ScriptConvert.cpp now converts the parent tables that CALL2, SSEQ2 and PSEQ2 refer to. Before, these operands pointed into the serialized data on x64. The test fixture had assumed a script type there.

tests/scriptexec.cpp covers this with synthetic bytecode, including failures, collection during a call and freeing everything. Verified on 2026-12-29 with MSVC RelWithDebInfo and Rust off:

* CTest passed 25/25 x64 and 27/27 Win32. The script, collector, animation, sound, level and intro tests passed under AddressSanitizer on both widths.
* The hangar and Sarif HQ ran two cycles on both widths with unchanged checksums. These scenes hardly run any scripts, so this only shows that nothing else broke.
* A temporary program, not in the repo, loaded 140 shipped DRMs under AddressSanitizer and called every script function with zeroed arguments and without native functions, 59,696 calls. 14,486 ran to the end and 45,210 stopped at something listed above. None failed a stack, bounds or operand check, and both widths printed the same. This does not show that results match retail.
* Not run: startup without a scene, the interactive menu, Rust, GNU, Linux, and a comparison with retail at run time.

Of 5,625 shipped functions with bytecode, 4,565 use CALLU and only 80 use SLEEP or WAIT.

The interpreter in the 32-bit DXHRDC.exe dispatches at 0x5dde68 through a table of 133 entries at 0x5df420. This is the reference for opcode behavior. The rrika/dxhr repo (baf5e73) helps with operands, stack effects and the built-in array and map calls in tools/decompiler.py, but leaves opcodes unknown. It has no license file, so use it as a reference and do not copy its code.
