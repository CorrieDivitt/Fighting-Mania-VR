# Hypothesis ledger: Fighting Mania VR

The coordinator reads this first every session. V = verified (with how), U = unverified.
Seeded 2026-12-20 from `docs/handoff.md` as left at 2026-11-24 21:05 (v0.32 locked in: fork sys573 23684a11, game repo 5ec6edd).
On 2026-12-20 the working tree showed only `game/game.toml` (the `multitap_analog` line, never committed) and the psxrecomp submodule
as modified. Ask the owner whether anything happened since 2026-11-24 before planning.

Correction 2026-12-20: the fork's lock-in commit is a95974bd (git log; the game repo 5ec6edd points at it), not 23684a11.
Nothing found on disk is newer than the lock-in; both repos are 1 commit ahead of the last known remote state.

## S4: PIVOT 2026-12-20 (owner): a native Steam Frame version (ACTIVE, ahead of the open list)
Owner: "just do a native frame implementation. NO arcade kit import". F:\ArcadeKit and F:\Keyboardmania are read-only references.
- V: both have Steam Frame scripts and commits saying they ran there (ArcadeKit c1fd4e0, Keyboardmania 5cab02d; git logs)
- U: our OpenXR/GL scene can be built for the Frame from the code behind the Quest build (arm64)
- U: which form suits the Frame best: a Linux arm64 program, or the Quest APK adapted
| # | Question | Test | Budget | Result | Verdict |
|---|----------|------|--------|--------|---------|
| F1 | what does the Frame need from a native OpenXR program, and how do the two projects build, send and run there? | read only + Valve's public docs | 40 tool calls | Linux arm64 OpenXR + desktop GL (4.6 core through Zink) runs there, with Godot's program | answered, except which GL binding we can use |
| F3 | does our kind of program get a desktop GL session through Xlib/GLX, through EGL (XR_MNDX_egl_enable), or both; is GLES offered? | SDL3 probe run on the Frame (port/frame/) | 1 build, 1 owner run | run 2 (2026-12-20 14:14, program 5e4ac7d9): GL 4.6 core through X11/GLX showed red/blue (owner saw it), 432 frames in 6.0 s; GL 3.3 request also OK | PASSED: use X11 + GLX, GL 4.6. Run 1 was a build fault |
| F4 | does Fighting Mania build and run flat on Linux arm64 with no source change (PSX_OPENXR=OFF)? | WSL cross-build, then a run on the Frame | 1 build, 1 owner run | 2026-12-20 15:13: owner saw and heard the game; log: GL 4.6 Zink/Turnip, "GL GPU pipeline ready", bios game_entry at frame 358, 240 s, timer end | PASSED, no source change |

F1 details (report 2026-12-20; "log" = F:\ArcadeKit\build\frame\logs\frame_kit.txt):
- V: the Arcade Kit (Godot, GL) showed its picture and played sound on the Frame (owner, ArcadeKit ledger, 2026-12-19)
- V: XR_KHR_opengl_enable, XR_MNDX_egl_enable, hand tracking and XR_VALVE_frame_controller_interaction were accepted at instance creation (log)
- V: XR_KHR_opengl_es_enable does not appear in the logs read. U: whether GLES is offered at all
- U: the Godot GL session bound through Xlib (inferred from DISPLAY=:0)
- V: the controller profile in use is /interaction_profiles/valve/frame_controller_valve (Keyboardmania's frame_kit.txt:206-207)
- U: no bare-hand tracking on the Frame (joints are marked "source controller"; ArcadeKit docs\steam_frame.md says none)
- U: refresh-rate requests are refused for a native program (seen only with VibRibbon's Android APK in Lepton)
- V: exported static libstdc++ symbols crashed SteamVR's client in the kit; needs --exclude-libs,ALL and an export map (kit notes)
- V: WSL Ubuntu 26.04.1 has aarch64 gcc 15.2 and glibc 2.43; missing aarch64 g++ and the arm64 GL/EGL/X11 libraries
- V: the GitHub build route would need our generated game code online: ruled out by the no-game-code rule. Build locally in WSL
- U: our scene's speed on GL through Zink (Godot scenes held 72 Hz; the kit's den later logged a 120 fps median at eye scale 0.80, frame_kit.txt:445)
- Fallback only: the Quest APK in Lepton. Ours has minSdk 32 and Lepton is API 30, so it should refuse to install without a rebuild
- Starting from the Steam library is unsolved in the other projects; starting over ssh works
- V: a non-Godot arm64 OpenXR program (VibRibbon, Vulkan) also started there by hand (frame-native-logs.txt:270-286)
APPROACH (skeptic review 2026-12-20: direction sound, F3 redesigned; followed): local WSL cross-build, desktop GL, no shared edit until F3 passes.
- F3 = a probe outside the fork, with the game's SDL3 3.4.10: GLX and forced EGL, GL 4.6 and 3.3; logs the video driver, GL strings,
  extensions and swapchain formats; shows a different solid colour in each eye. Owner question: "did you see a different colour in each eye?"
  Stop: one build, one run (one rerun only for a script fault). No GL or GLES frame shown = stop the GL approach, no shared edits.
- F3 tries six routes: x11-glx-gl46, x11-glx-gl33, x11-egl-gl46, x11-egl-gl33, wayland-egl-gl46, x11-egl-gles32.
  Run: port\frame\run_frame_probe.bat <address>; log work\frame\logs\frame_probe.txt
- V (run 2 log, work\frame\logs\frame_probe.txt): SteamVR/OpenXR 2.19.7 wants GL 4.3-4.6; eyes 1728x1728, 3 images; swapchain formats
  0x8c41 0x8c43 0x81a5 0x81a6 0x8cac; GL is Zink on Turnip Adreno 750; XWayland; DISPLAY=:0 opens over ssh with no XAUTHORITY
- V: the 3.3 request was given a 4.6 context too, so it is not a separate proof of 3.3
- U: the log ends after attempt 2 of 6 with no summary (ask the owner: stopped by hand?). EGL, Wayland and GLES stay untested; not needed
- V: run 1's X11 failure was ours: the sysroot had only -dev packages, so SDL was built to dlopen libX11.a and five other .a names
  (build config and strings in the program). Fix: arm64 runtime packages, fresh build folder, a check for .a names in build_probe.sh
- V: run 1's Wayland attempt stopped because WAYLAND_DISPLAY was unset (no wayland-* socket found)
- V: the Frame's runtime offers XR_KHR_opengl_enable and XR_MNDX_egl_enable (investigator, log reading)
- U: the Frame has the X11 libraries and :0 accepts a program started over ssh (the kit's GL run with the same DISPLAY method suggests so)
- Rebuild for the rerun: program md5 5e4ac7d98c656e8e2fe3ff24b5720fb2 in work\frame\out (run 1's kept as frame_probe_run1). V, checked on
  the PC: aarch64, SDL loads libX11.so.6 and the other .so names, no .a names, glibc 2.43 at most, no exported symbols. Not yet run.
  build_probe.sh's own check was wrong (grep -q under pipefail; reproduced, fixed), not the build
- WSL start fault (HCS ERROR_NO_SYSTEM_RESOURCES, 2026-12-20): cured by restarting the PC; cause not found. C:\Users\corri\.wslconfig
  (memory=16GB, owner-approved) is still there
- V (F4 log): the program loaded PipeWire for sound; panel 119.9 Hz, the game keeps its own 59.94 Hz pacing. U: frame rate (the heartbeat
  file was empty on Linux, so no frame counts)
- The first data push (tar | ssh from Windows PowerShell) corrupted main_flash.bin and lost card1.bin: Windows PowerShell passes piped
  data as text (reproduced on the PC). Push now uses scp. The .bat scripts pipe through cmd, which is safe (program md5 matched)
- F5 (VR, FM only) BUILT 2026-12-20, not run: work\frame\out\FightingManiaVR_vr md5 777d30c98b2f0f3616f8429f9bec7a8a. Fork changes
  (uncommitted): openxr_dependency.cmake (option PSX_OPENXR_LINUX, default OFF; only lifts the check for a Linux target) and
  psx_openxr.c +144 lines, all in Linux-only blocks; Touch refusal non-fatal on Linux only; Frame controller profile suggested.
  Containment: preprocessed Windows / Android / Linux-without-OpenXR output identical (stub headers, weaker than real ones);
  coordinator read the hunks next to existing #if blocks. Still owed before lock-in: PC flat, PC VR and Quest builds + one owner run each.
  Run: push_frame_vr_assets.bat <addr> once; run_frame_vr.bat <addr> 300 [plain]; log work\frame\logs\frame_vr.txt
- F5 RUN 2026-12-20 (owner): "It worked however there were some graphical glitches, I think related to FPS drops"; plain run stopped
  early "because it wouldn't even keep 40fps". Investigator, run A log (speed settings on), frame_vr_before.txt:
  V: SteamVR ran the app at 72 Hz (switched from 120); eyes 1728x1728 (render target scale 0.64 of 2160); DYNRES moved (0.77-0.90 late on)
  V: mostly 72.0 fps; SteamVR: 21,551 frames, 0 dropped, 907 reprojected (4.2%)
  V: half-rate bursts of ~20 frames (27-28 ms) about every 20-50 s; xrWaitFrame takes ~25 ms in them, our draw+end 2-3 ms
  V: separately, the game's own picture fell to 37-48 fps for ~4 s while the headset held 72 (emu_gap ~30 ms)
  U: our "gpu" column (GL_TIME_ELAPSED, 6-13 ms) vs SteamVR's ApplicationTime GPU 3.3 ms: 3x apart; which is right unknown (tile GPU?)
  V: run B's log stops at PROGRAM OUTPUT START: the script collects nothing when stopped early (fix: collect on exit)
  Owner (2026-12-20): glitches = "flickering/camera warp, mostly in the right side of my field of vision. worsened when moving my
  head around quickly"; affects "the whole room"; the 40 fps was read "from the performance monitor".
  Headset logs and SteamVR CSVs copied to work\frame\logs\headset_1220\. F6 (investigator): cause of the flicker; H1 = reprojection of late frames
  F6 verdict: H1 OPEN. V: run A's half-rate bursts are the runtime's (xrWaitFrame 24-26 ms, our draw+end 2-3 ms), ~23 frames each.
  V: ~634 non-startup reprojections vs our 282 late slots, so ~350 single late frames are not seen by our counter.
  V: run B was late on OUR side (draw+end 31-44 ms, XR 22-32 fps, XR LOST 27.6-58 s) but differed in room, hands, CRT and glow
  too: not a one-change comparison. Ruled out in code: per-eye pose/FOV, image index, imageRect, culling.
  INFERRED candidate: eye 1 (right) is drawn last and released after only glFlush (gpu_gl_renderer.c:9174, psx_openxr.c:1481).
  Missing: our app's SteamVR CSV (not copied; name has spaces). Owner questions: one eye or both; spells or continuous; did Headmaster flicker
  Owner's answers (2026-12-20, from memory): eye "I think right eye"; "short spells"; Headmaster at 15:42 "was clean".
  Reading (guess until a run confirms it): probably eye 1 only, which fits the eye-1 sync candidate better than whole-view reprojection;
  "short spells" fits the burst timing. Headmaster being clean shows only that the headset can run clean at 72 Hz (its engine and
  graphics API are unknown). Our app's two SteamVR CSVs are now in headset_1220\ (15-48-10 = run A, 15-53-39 = run B).
- F8 (investigator, SteamVR CSV of run A, 1 row/s): V: SteamVR's reprojection spells coincide with our 10 bursts (843 of 907
  reprojections in burst windows, 22 at start-up, 42 elsewhere); in each the CSV shows throttle=36, fps=36, reprojected 31-36/s.
  V: the row where each burst starts has peakGpu 14.7-19.9 ms, over the 13.9 ms budget at 72 Hz; GPU clock steady at 903 MHz.
  V: width falls 1728 -> 1210 right after each burst, then climbs back (ours or SteamVR's adaptive resolution: unknown).
  V: no per-eye data in the CSV. INFERRED: GPU spikes over budget make SteamVR drop the app to half rate and reproject for ~2-3 s;
  the owner's "short spells" fit this. U: why the reprojection looks worse in the right eye. U: what the fdm_injection layer is.
  Headmaster (appId 621010) also had one half-rate spell at 63-66 s yet looked clean to the owner.
- F9 (investigator, Arcade Kit + Keyboardmania notes; owner thought the kit "may have had a similar issue"): REFUTED as the same
  issue. V: the kit's only Frame warp was whole-view, constant, both eyes, from Godot's subsampled Vulkan images (fixed by turning
  them off; owner: "NO warping", ArcadeKit docs\HYPOTHESES.md:341-350, 482): cannot happen in our GL program.
  V: kit's half-rate spells also followed GPU peaks of 12-15 ms; its den held 72 Hz at 11-12 ms peaks. fdm_injection = Valve's
  foveation layer; with GL it reported "no depth for GL swapchain" (frame_kit.txt:1258). GUESS (untested in either project):
  without depth, SteamVR's reprojection may be rotation-only, which could warp on fast head turns during the spells.
  Untested levers: depth layer (XR_KHR_composition_layer_depth); per-app throttling/motion-smoothing settings; VK_LOADER_LAYERS_DISABLE=*fdm*
- F7 (builder, in parallel with the owner's answers): Linux-only switches FM573_XR_EYE_ORDER (right first) and FM573_XR_FINISH
  (glFinish before release); run script fetches logs even when stopped early, plus our CSV; room/hands/CRT/glow pinned per run
  BUILT (not run): FightingManiaVR_vr md5 9c08ae0b585e2e29be810fb7497d2633 (F5 kept as _vr_f5). Fork: psx_openxr.c +~32, gpu_gl_renderer.c +7,
  Linux-only, preprocessed Windows/Android identical (gpu_gl_renderer.c only __LINE__ shifts). Modes: finish, rl, nofdm, plain, own.
  Scene pinned to run A per run (copy in ~/fightingmania/user_run). Logs in work\frame\logs\run_<stamp>\. Two prompts per run.
  F10 PLAN (one change per run, same scene, 180 s each): baseline, finish, rl, nofdm. Owner question per run: did the right-eye spells happen?
  F10 RESULTS (owner, 2026-12-20 ~16:42 and ~16:50): baseline: "Flicker happened during heavy gameplay moments, only showed in right
  eye". finish: "No flicker." ONE unblinded run each, from memory (skeptic): an observation, NOT V. It also counts against reprojection
  alone causing the flicker: the finish run had 4-5x more reprojection and no flicker was reported.
  Supports the eye-1 sync candidate (right eye released unfinished). rl and nofdm not run yet. Not yet known: the frame-rate cost of finish.
  Log fetch: works by hand (finish run's logs in work\frame\logs\run_20261220_165012\). INFERRED cause of the failure: step 2's password
  prompt came while the owner wore the headset; the headset's sshd drops a login left waiting (~2 min). Fixed: run_frame_vr.bat waits the run
  time first (timeout, fallback ping), then asks. Not yet tried by the owner.
  V: the finish run ended with exit 137 (killed 15 s after SIGINT: the game did not quit on SIGINT). F11 (investigator): cost of finish + the kill.
  F11 verdict (NOT a one-change comparison: finish run = F7 build, run A = F5 build; same scene): finish run 56% of seconds at 72 vs 91%;
  889 vs 176 reprojected/min; 82 s at half rate in 23 spells vs 13 s in 6; peakGpu median 12.4 vs 9.4 ms; peakCpu median 18.9 vs 5.6 ms;
  width median 1210 (floor) vs 1426. Gap far outside run A's minute-to-minute spread (87-95%). INFERRED: glFinish serialises CPU and GPU.
  So: finish removes the flicker but costs too much; a cheaper sync (fence, or right eye only) is the next candidate. Same-build baseline
  (16:42 run) still on the headset.
  Exit: V: OUR run_vr.sh killed it (timeout -k 15): SteamVR logged the process disconnected at SIGINT time, the process lived 15 s more.
  V: the SIGINT handler calls exit(0) inside the signal handler (crash_trace.c:1101-1107) while other threads run. NOT SUPPORTED (skeptic): the flat F4 run
  used the same handler and quit cleanly (124), so the hang is VR-specific; SteamVR logged the exit at SIGINT time, the process lived 15 s more. CORRECTED (skeptic): options are saved on change (main.cpp:22512-22514); NVRAM/RTC every 300 frames + at exit; fm_board.c:159-160 does
  remove() before rename() (a kill between leaves only .part). Kit (5d1be45): different cause (SteamVR killed Godot after EXITING; fix =
  react to instance_exiting/session_loss_pending, stop, save, quit). V (skeptic): run B reached EXITING and kept running; by design,
  service_loss() falls back to the flat picture on EXITING (psx_openxr.c:1063-1074). Risks of a SIGINT flag: PGO scripts and Windows'
  console handler rely on exit(0); keep any change Linux-only with an _exit fallback.
- SKEPTIC CHECKPOINT 2026-12-20 (followed): a fence costs about what glFinish does (both block the CPU); right-eye-only finish saves at
  most one bubble. Order: (1) fetch the 16:42 same-build baseline; (2) ONE blind run (mode t1 = rl), 180 s, same scene; owner question: "In
  the heavy moments, did anything flicker, and if so in the left eye, the right eye, or both?" Left = last-released-eye sync confirmed;
  right = stop the sync line, try nofdm; neither = one rerun at most, then ask whether it's acceptable. Hold the exit fix until the hang is
  located: run_vr.sh dumps /proc/<pid>/task/*/{comm,wchan} 5 and 10 s after SIGINT. Open list not shrinking: one more run on this line at most.
- F12 SAME-BUILD COMPARISON (F7 build, 16:42 baseline vs 16:50 finish, 10-178 s, time-weighted, an2.py): V (one run each): finish costs
  far beyond noise: 72 Hz seconds 94% vs 63% (every minute worse); reprojected/min 186 vs 971; half-rate 6 spells 11 s vs 23 spells 62 s;
  peakCpu median 5.9 vs 18.9 ms; width median 1554 vs 1210 (floor all run). glFinish is NOT shippable. V: baseline quit cleanly (124);
  only the finish run hung (137, plus "Presenting stale swapchain image"): the hang may be finish-specific. Baseline spells: 14-18 LATE
  frames, PERF scr spikes 2-6 ms and cpu 3-6.6 ms at spell starts, wait-frame ~25 ms. U: the two runs did different things (menus vs punching).
  TOOL: in-app PERF "xr fps" shows median 72 even with 1064 LATE frames: it hides drops.
- PROGRESS CHECK (5 reports since the last): new: flicker is right-eye/last-drawn-ish in heavy moments; finish is too costly; exit hang
  seen only with finish. Ruled out: SteamVR killing us; glFinish as a fix. Direction: one blind rl run (t1) next, then stop or change line.
- F13 BLIND RUN (t1 = rl, right eye drawn and released first, 17:17, 180 s; logs run_20261220_171722\): owner, blind: "That time it flickered
  heavily and only in the left eye". The flicker MOVED with the draw order: V (blinded, plus 2 earlier runs): the eye released LAST shows
  unfinished GPU work. Right eye as such is ruled out; nofdm no longer needed. Exit 124 (clean); the fetch fix worked.
  Note: "OpenXR test switches" logged twice in the console (lines 117 and 529 of report.txt): U, possibly a session restart.
  NEXT: F14 investigator: cheapest sync for the last-released eye that doesn't block the CPU like glFinish (both eyes in one swapchain or
  array, release order + flush placement, fence waited later, or Zink/SteamVR GL settings).
- F14 (investigator, design, read only): our loop is spec-correct; the fault is SteamVR's GL/Zink interop (eye images are Vulkan images
  imported into GL; release takes 0.01 ms). INFERRED: SteamVR's release-time signal is deferred by Zink until the next flush, so eye 0's is
  pushed out by eye 1's glFlush and the last eye's waits a frame. Ranked: (f) glFlush right after each release (free, ~3 lines);
  (b) one fence after the last eye's draw, waited before the last release (cost between baseline and finish); (e) mesa_glthread=false;
  (c)/(a) one release for both eyes (both might race); (d) delayed release rejected (a frame of latency).
  CORRECTED: "test switches" twice = the report's KEY LINES excerpt, not a session restart. NEW (V): the 17:17 run's "clean 124" hid a
  crash after SIGINT: psx_last_run_report.json reason "signal_11", "timeout: the monitored command dumped core" (report.txt 80-81, ~514).
  V: fm_vr.c 5312-5718 does once-per-frame work only on eye==0, but the flicker followed the release order, not eye 0, in both orders.
  DECISION: build (f) FM573_XR_RELFLUSH and (b) FM573_XR_FENCE as Linux-only env switches, default off, in one build; test one per run, blind
  (names t2/t3). Accept: no flicker and seconds at 72 >= 85% (baseline 94%, finish 63%). Skeptic checkpoint of 17:00 covered Linux-only
  switches; this is platform-contained, not one game's hook.
- F15 BUILT (program md5 70b392852210d08bdf3b1d23a9de8d30; F7 kept as FightingManiaVR_vr_f7). BLIND RUNS 18:07 (t2 = RELFLUSH) and 18:11
  (t3 = FENCE), logs run_20261220_180753\ and run_20261220_181112\. Owner: t2 "right eye stutter"; t3 "seems like the solution. when it
  slowed down I could tell but there was no flicker or anything uncomfortable". V (blind): the fence removes the flicker; RELFLUSH does not
  (the deferred-signal guess is NOT supported). Both quit cleanly (124, reason atexit). t3 fence wait avg ~11 ms, max ~20 ms, 0 timeouts:
  F16 investigator measures its rate cost against the 16:42 baseline (accept >= 85% of seconds at 72).
- F16 (an2.py checked, 10-178 s): % seconds at 72 / reprojected per min / half-rate spells: base 94 / 186 / 6 (11 s); glFinish 63 / 971 /
  23 (62 s); t2 84 / 338 / 7 (27 s); t3 82 / 395 / 8 (30 s). t3 peakCpu median 15.3 vs 5.9 ms. BUT scenes differ (V, play logs): base had
  0 PUNCH events (autoplay after 24.7 s); t1 22, t2 80, t3 105; t3's long spells line up with punching (GPU 13-15 ms, 495k tris vs ~9 ms,
  180k in base). So t3 vs base is confounded: t3 is below the 85% bar but NOT shown worse than baseline under the same load.
  INFERRED: the fence wait (~11 ms) is mostly idle CPU; its cost is lost CPU/GPU overlap, felt once GPU time passes ~12 ms.
  All exits 124 except glFinish (137). t2 CSV has a 5 s gap (slightly penalises t2).
  NEXT: matched pair, same routine (autoplay 60 s, then steady punching to the end): baseline then t3. Compare %72 per minute.
- OWNER DECISION 2026-12-20 (matched pair declined): "I don't have to play more than a minute to know without the fix is not viable.
  with T3 is the only one that's looked decent so far". Adopt FENCE as the Frame default (owner's judgement, not a measured win).
  Open after adoption: frame rate under heavy punching (GPU 13-15 ms > budget), a separate line.
- SKEPTIC CHECKPOINT (adoption, followed): sound, low risk. Timeout 50 ms -> fence deleted, eye released anyway (no hang, no leak); last
  eye picked by loop index (right with EYE_ORDER and quad). Applies to all desktop Linux SteamVR, not only the Frame (accepted). Untested
  with the fence: dashboard, quad fallback, session loss/restart, game switch, EXITING, PM2. Stats line skipped in quad mode. Fix rests on
  nothing U; its rate cost under equal load is U (separate line). DO: default on (FM573_XR_FENCE=0 turns it off), keep EYE_ORDER, FINISH
  (marked not shippable), RELFLUSH off. Smoke run with no env: open/close the dashboard, switch games, timer quit; check the "on" line,
  no TIMED OUT, exit 124 + reason atexit. Owner question: "Any flicker after coming back from the dashboard or switching games?"
  F17 builder: flip the default.
- F17 BUILT (md5 9b244bc87bfa378f333efa671a30992d; F15 kept as _f15). SMOKE RUN 19:06 (run_20261220_190629\, 180 s, no mode). Owner did
  NOT do the dashboard / game-switch steps. V from logs: default took effect ("fence wait before last release on (default)", env unset);
  ~55 "XR fence wait" lines, all timeouts 0 (avg 10.8-13 ms, one window 16.5; max up to 34 ms); two focus dips
  (FOCUSED->VISIBLE->SYNCHRONIZED->VISIBLE->FOCUSED, console 119-122 and 500-503) passed with the fence on, 0 timeouts after; exit 124,
  reason atexit, exit_origin signal_sigint (clean); 204 PUNCH events. Still untested with the fence: the dashboard on purpose, game
  switch, PM2.
  Owner on the smoke run: "it looked good though, just some slowdown but no flicker". FLICKER LINE CLOSED (fence default on Linux).
  OPEN: (1) slowdown under heavy punching (GPU 13-15 ms > 13.9 budget; fence removes CPU/GPU overlap); (2) dashboard/game switch/PM2
  with the fence; (3) before lock-in: PC flat, PC VR and Quest rebuild + one owner smoke each (containment shown by preprocessing only).
- S5 SLOWDOWN LINE (owner chose it, 2026-12-20). F18 (investigator): "scales with triangles" REFUTED. V (3 runs, PERF lines): tris flat
  ~180-193k while punching; the 495k is hand 2 (leather gloves, 307k tris) chosen in-run (play logs: HAND 2 then tris 495k). PERF gpu tracks
  lamp count: lamps 4 ~6.5 ms, 6-7 ~8.5, 12-13 ~14 ms; lamps 13 = all six pads lit (lite mode: one lamp per lit pad, fm_vr.c:2466-2474).
  Lighting is per pixel, one branch per lamp (fm_vr.c:430-441); chunks ~1 m so pad lamps reach most chunks. res at its 0.70 floor; cpu
  0.2-1.2 ms. Spikes throttle SteamVR to 36 for 7-9 s. TOOL: PERF gpu = 2 x one eye's GL_TIME_ELAPSED around scene_draw_inner only;
  tris = eye 0 only; SteamVR peakGpu runs 3-5 ms above it. U: GL_TIME_ELAPSED accuracy on a tiler. The "pinned" scene wasn't: hand changed
  in-run, autoplay on in t3. Candidates: (1) merge/cap pad lamps in lite mode (~4-5 ms guess, small, Frame-only possible); (2) finer lamp
  chunks; (3) lighter hand 2 on the Frame; (4) lower dynres floor. Existing test: FM573_VR_SWEEP=2 (stage 1 caps lamps at 4).
  Owner question: does the slowdown start when all six pads light up, or when the gloves are chosen?
  Owner: "Both cause slowdown. The leather gloves cause it really bad so I purposely put them on when we were testing. I'd be OK with
  removing them from both the quest and frame builds. The lights do need tuned down too". DECISIONS: (A) hand 2 (leather gloves) removed
  from the Quest and Frame builds (kept on PC); (B) pad-lamp merge in lite mode as a Linux switch, default off, for one test run.
  F19 builder. Not a skeptic checkpoint: VR layer (port), not the shared runtime; (B) is a test switch, not yet adopted.
- F19 BUILT (md5 3b3daaede195a90dbe8db3eb78d2bd97; F17 kept as _f17; ~8 min build). (A) fm_vr.c hands_load skips "realistic" (= "Leather
  boxing gloves", vr_hand_realistic.fmm 11.6 MB, checked in data573/vr_hands.txt) on __ANDROID__||__linux__; saved slot numbering stays
  the PC's (saved 2 -> hand 1, 3+ shifted on load/save). (B) FM573_VR_PADLAMP_MERGE=1 (Linux, default off): >=3 lit pads -> one lamp at
  the centroid, reach 0.20 m + spread, colour matched at 0.3 m, one-sided. Containment (clang -E): Windows identical; Android only (A).
  Windows fm_vr.c compiles. Game repo diff: port/fm_vr.c +91. Quest APK not built. TEST: default then t4, compare PERF gpu at >=3 pads lit.
- F20 RUNS 19:45 (merge off) / 19:48 (t4, merge on), no gloves. Owner: t4 "felt a little smoother", nothing looked wrong.
  Investigator: INCONCLUSIVE. Off had 5.3 s of six lit pads (lamps 7->13, gpu 8.5 -> 10.4-14.3 ms, spell 6.4 s); on had only 0.2 s
  (lamps 8, gpu 8.6-9.6). CSV off/on: 88/90% at 72, spells 9 (20 s) / 8 (18 s), peakGpu p90 13.6/12.7: within noise. Runs not matched
  (off 50 punches, on 0 punches + autoplay; room light differed; on had tris 336k 28.8-59.3 s, see-through pads set 31-34 s?).
  BUG (V): run_vr.sh --detach stamp (194828) and the child's console stamp (194829) differ by a second, so --collect missed
  console_vr_20261220_194829.txt (still on the headset).
- PROGRESS CHECK: new: fence fixed the flicker (closed); slowdown = lamps x pixels plus the gloves (removed on Quest/Frame). Ruled out:
  triangles from punching; RELFLUSH; glFinish. Direction: owner-played A/B runs can't match load; switch to an in-run A/B: force six pads
  lit and toggle merge every 10 s in one run (F21 builder), plus fix the stamp bug.
  Owner confirmed: changed the pads see-through setting in the t4 run (~30-60 s). So tris 336k (vs ~180k) there coincides with see-through
  pads, and that stretch had t4's half-rate spells (32, 37, 45 s): V that the owner changed it; U that see-through causes the cost.
  Candidate for a later item: see-through pads' extra draw cost on the Frame.
- F21 BUILT (md5 cdd99b356e52f25591866c55534c5913; F19 kept as _f19): FM573_VR_LAMPTEST in-run A/B + run_vr.sh stamp fix (worked: console
  came back). RUN 20:19 (run_20261220_201948\, lamptest, red gloves). Owner: "hard to tell a difference and the lights weren't lighting up
  correctly. I could see illumination but not the actual light inside the pad" (V, code: the test forces only the scene lamps; the pad
  LEDs stay on the game's real lamp bits; same meshes in both states, so the on/off comparison is fair).
  F22 VERDICT: merge saves NO measurable GPU time (REFUTED as a fix). PERF gpu on/off 9.35/9.52 ms (lamps 6.7 vs 11.9: the merge took
  effect); per-window spread 11.7-25.4 (gpu/res^2) >> the ~0.6 on/off difference; in the steady TEST-mode stretch after 130 s no merge step
  at all. lpt (lamps shaded per triangle) ~3.1 vs ~3.0: the merged lamp's wider reach shades as many triangles. CSV on/off 77/66% at 72
  but confounded (attract-content LIT sweeps, XR lost 107-121 s, pause menu 124-131 s, pad-lamp brightness changed at 53.6 s).
  INFERRED: cost follows lamps-per-triangle (lpt) and pixels, not the total lamp count. Two reports in a row without shrinking the list:
  skeptic checkpoint.
- SKEPTIC CHECKPOINT (S5, followed): F18 "gpu tracks lamp count" CONFOUNDED (partly reverse causation: in lamptest gpu swings 5.7-16 ms
  at fixed lamps/lpt; high gpu is an effect of spells). TOOL NOT TRUSTWORTHY: PERF gpu = elapsed time of scene_draw_inner only (misses
  ~2-3 ms vs the 11 ms fence wait; inflated by other GPU work and by SteamVR's reprojection during spells); res^2 scaling adds nothing.
  Spell length 7-9 s = SteamVR's throttle holding. Not ruled out: where the owner looks (pixel coverage; head pose not logged); a throttle
  feedback loop; slowdown = the GAME running slow (36-52 fps in spells; game pace change at ~34-36 s); fence-off runs also had spells;
  content (LED dot pass, CRT/glow, attract lamp sweeps). DECISION: stop this as a hunt. Free step: ask the owner what "slowdown" means.
  Optional single run: lamptest, head still at the pads 20 s / at the screen 20 s, twice; >= 2 ms gpu change with view -> pixel coverage ->
  shorter lamp reach (owner wants dimmer lights anyway); else stop. Then PC/Quest checks. Before lock-in remove PADLAMP_MERGE and LAMPTEST;
  keep fence default, stamp fix, hand-2 removal. Future gpu claims need a whole-frame timer.
  Owner on "slowdown": "Game goes slow-motion" (V, owner). So the symptom is the game's own speed dropping, not judder: the emulated game
  seems to advance per rendered XR frame (36-52 fps in spells). F23 investigator: how the game is paced in VR on the Frame vs PC/Quest.
- F23 VERDICT: "game stepped per XR frame" REFUTED. XR runs on its own thread (gpu_gl_renderer.c:9231-9300); the game hands frames over
  without waiting (9052-9096); the emulator is wall-clock paced at 59.94 Hz with catch-up (main.cpp:10515, frame_pacing.c:31-66); same on
  PC/Frame/Quest. V: run_180753 emulated speed 40-48/s while XR held 72.0 with 0 late (88-91 s, 123-128 s; emu_gap 27-36 ms): the game
  slows on its own, not via XR. PERF "game" = emulated time (cycles) per XR time. The desktop mirror's vsync is ON off-Android (Frame logs:
  "AB old: desktop mirror waits for the monitor's vsync"); Quest turned it off because a waiting swap kept the XR thread in step with the
  game (gpu_gl_renderer.c:9797-9812). INFERRED: shared GPU/queue stall (vsynced mirror swap and/or emulator GL work behind XR work on one
  zink queue). Audio: guest-clock driven, so slow game -> gaps, not lower pitch (guess). SURPRISE: reported game speed ~74 for 0-34 s of
  run_201948 (counter suspect at boot).
  NEXT (no build): existing switch FM573_VR_AB=30 alternates mirror vsync off/on every 30 s in one run; I added mode word `abtest` to
  run_vr.sh / run_frame_vr.bat (dry-run ok). Compare emu speed / emu_gap / XR spells between "ab fix" and "ab old" PERF windows.
  Owner question: does the sound crackle or cut out during slow-motion?
- F24 ABTEST RUN 21:07 (run_20261220_210717\, FM573_VR_AB=30, blocks old/fix/old/fix/old/fix). Owner: "I didn't notice any slowdown".
  VERDICT: mirror vsync off does NOT help (REFUTED as a fix): CSV old 82% at 72 / 8.2 s half-rate; fix 71% / 18.6 s; but the owner's punch
  bursts (73 punches at 95-103 s, 47 at 167-173 s) fell in fix blocks and match the two long spells exactly; B2 (fix, no load) still had a
  2.8 s spell. Game speed during punch spells ~46-55 for a few seconds (owner didn't notice). Spells/min in all-old runs 2.8-3.4.
  V: punching load, not the mirror, decides the spells. NEW (V, cycle counter): the game runs fast (~74-90/s) for ~30 s after boot, then
  60: INFERRED catch-up after boot stalls (gaps >= 667 ms). Owner question: does the game look fast in the first ~30 s?
- S5 STOPPED (skeptic's stop condition met: lamp merge refuted, mirror vsync refuted, owner noticed no slowdown in the last run).
  Remaining cost under punching is accepted for now. Next: remove PADLAMP_MERGE and LAMPTEST, then PC flat / PC VR / Quest checks before
  lock-in. Mirror vsync stays as is (off-Android on). abtest mode word stays in run_vr.sh (uses an existing switch).
- F25 BUILT (pre-lock-in): PADLAMP_MERGE and LAMPTEST removed (fm_vr.c diff = hand skip only, +31; Windows preprocess byte-identical to
  HEAD). Frame program md5 9e340a6a7f960fa674a5e701a1d10fac (F21 kept as _f21). PC exe build\port\FightingManiaVR.exe md5
  99045c8469c5a217657913ad2c1d1175 (was c6f640a0...), clean. Quest APK: cloud bench, not built yet. Owner smoke runs: Frame, PC flat, PC VR.
  SMOKE RUNS (owner): "All three fine but I couldn't switch to punchmania 2". F26 (investigator): EXPECTED. The switch needs
  FM573_SWITCH_FILE, set only by play_vr_games.bat and the Quest activity (fm_vr.c:4455-4462, 4718-4720); PC VR log 214942 lines 165-189:
  "GAME SWITCH: not available ... start with play_vr_games.bat" x8. Flat has no VR menu. The Frame build is FM-only (no game_pm2, no PM2
  data, no switch file). PM2 exe build\port_pm2\PunchMania2VR.exe is from Nov 24 (older than today's shared code). The Frame smoke run's
  logs: run_20261220_215143\ (CORRECTED: they were fetched). Frame smoke: fence on, hand skipped, 18 fence lines 0 timeouts, exit 0.
- F27 BUILT: PC PM2 build\port_pm2\PunchMania2VR.exe md5 92214f8f993706dd49a33eea9ca0ef58 (was bd0f9f6e..., Nov 24), clean.
  Quest APK v0.33 (versionCode 33, "0.33-vr", debuggable, same dev key as v0.32) work\quest\FightingManiaVR.apk md5
  2c424cf27a905898aed6a227547e14ec (v0.32 kept as -v0.32.apk, e2ac9953...). NEW ROUTE (U until the owner's run): built on Windows with
  the PC's Android NDK 27.3.13750724 (android.toolchain.cmake, android-29, c++_static) and build-tools 35.0.1, not the old cloud kit;
  classes.dex reused from v0.32; bundle game.toml from HEAD; staged in work\quest033; make_manifest.py version bumped (uncommitted).
  Containment: libmain.so / libmain_pm2.so contain "hand skipped", not "FM573_XR_FENCE". Later item: PM2 on the Frame.
- F28 BUILT (2026-12-21, launcher, owner's ask: browse window starts in the launcher's folder): port\fm_launcher.cpp MAME
  folder picker starts in g_root when no MAME folder is chosen (else the chosen one, as before; dangling c_str fixed); marquee picker
  starts in g_root\ when no image is set; port\fm_setup.cpp folder picker starts in the setup exe's folder. tinyfd's Windows folder
  picker is SHBrowseForFolder: the folder is preselected in a tree, not an Explorer-style view. build\port: Launcher.exe
  e53270848d17225324d1af3e4dd930d9 (was 9deade21...), setup.exe bf4fa08aea39fab873e3c1a31d559b9e (was 2e7d09a4...). NOT yet seen
  by the owner. NOTE for lock-in: fm_launcher.cpp, fm_setup_core.cpp/.h are untracked and fm_setup.cpp already held an older
  uncommitted refactor (to fm_setup_core) before this change.
- F29 BUILT (2026-12-21, owner: "make it the newer explorer window"): new header port\fm_pick_folder.h: IFileOpenDialog
  FOS_PICKFOLDERS + SetFolder(start), COM init/uninit only if ours, falls back to tinyfd's tree picker if the dialog can't be created
  (cancel = no fallback); non-Windows branch = tinyfd (checked with aarch64 g++ -fsyntax-only). Used by the launcher's CHOOSE and
  fm-setup. Launcher.exe 17e456bf2a5459826ec346426cf0a108, setup.exe 760ad267482ccc7baba73af50d155f46, clean. V (owner
  2026-12-21): "great, it's working" (launcher CHOOSE). RPC_E_CHANGED_MODE path untested.
- 2026-12-21 owner: Quest v0.33 dev ran fine standalone; launcher tested in PCVR on both headsets (no logs read).
- F30 (investigator, read-only): PLAYER APK route. build_apk.sh is cloud-only; release = make_manifest.py --release (debuggable
  false) + work\quest\keys\fmvr-release.keystore (alias fmvr). Same package id as dev with another key -> dev must be uninstalled
  (wipes files/{data,game,data_pm2,game_pm2,user,logs}); back up files/user with run-as BEFORE (release is not debuggable, so a
  restore needs a dev build again: INFERRED). Import: FightingManiaActivity.java importAll (line 193): files/import (PM2:
  import/pm2) take SETUP'S OUTPUT files (8 FM / 9 PM2), checked by size + SHA-256, NOT the MAME zips/CHD; STATUS.txt written.
  install_to_quest.ps1 -Data <setup output> -Apk <apk> (FM only; PM2 pushed by hand). Old FightingManiaVR-release.apk is v0.21, no
  PM2. FLAG for owner: README.md:36 says the APK ships none of the game's code, but libmain.so is the recompiled game.
- F31 BUILT: player APK work\quest\FightingManiaVR-release-v0.33.apk md5 41541ca9d075049ffce00c1775c04e0e (35,513,808 B), v33
  0.33-vr, debuggable false, release cert sha256 4174929c... (dev 0522bfaf...); libmain/libmain_pm2/classes.dex/game.toml entries
  identical to dev v0.33; staged work\quest033r (pkg copy + --release manifest + zipapk.py + apksigner 35.0.1). Not installed.
- OWNER DECISION 2026-12-21: "Build raw-MAME import first": the Quest app should take fghtmn.zip, sys573.zip, the CHDs (and PM2's)
  directly, like the PC launcher, before the player-APK test. S6 opened.

## S6: raw MAME import on the Quest (owner's choice 2026-12-21, ACTIVE)
- F32 (investigator, design, read-only): fm_setup_core (fm_setup_core.h:11-13; writes only after every hash passes :301; .part+rename
  :124-135; re-check :326) has no Windows-only code; libchdr/miniz/iso_reader/cue_sheet/psx_sha256 already in the Android build
  (runtime.cmake:501-515,1768; work\quest033\build_fm.txt). Must be a NEW libfmsetup.so: SDL is linked into each game lib and the
  Activity loads only one (FightingManiaActivity.java:283; PM2 chosen only once its files exist :224). PLAN: port\android\
  fm_setup_jni.cpp nativeSetup(game, src, out) -> "rc\nlog", logcat tag fm573-setup; CMake if(ANDROID) shared lib; Java importAll:
  prepared-files import first, then if still missing and fghtmn.zip/pnchmn2.zip in import/: nativeSetup -> files/data[_pm2], exe to
  game[_pm2]/, import again; raw files kept. Push flat into import/ (adb-made subfolders unreadable to the app, handoff.md:1279).
  CHDs FM 240.9 MB, PM2 103.6 MB. Peak RAM ~180 MB (PM2, INFERRED). U: Quest setup time 10-30 s; blocking onCreate that long without
  ANR; app can read adb-pushed files; what the headset shows meanwhile. Note: pnchmn2.zip in tools\gamefiles (4,586 B, older u1 form)
  differs from tools\mame\roms (4,567 B, 0.289 form); setup accepts both.
- SKEPTIC (S6 checkpoint, approach): shape OK, ORDER wrong. A1 (app reads adb-pushed files in import/) NOT SHOWN: no "import
  <name>: imported" line in any logcat (work\quest\logcat_all.txt); dev runs used run-as. A2 on bionic unbuilt; A5 setup time a
  guess; A6 UI-thread block before super.onCreate (Java:246 vs :279) unknown. Risks: skip_permission_denied turns "unreadable" into
  "not found" (fm_setup_core.cpp:208); re-import would copy an all-zero m48t58 over the RTC (Java:168-176); STATUS text (:200)
  wrong for raw files, must carry Result.problems; libfmsetup needs --exclude-libs,ALL + version script (android-arm64.cmake:26-28);
  if setup > ~5 s use a ':setup' process activity (like ':restart', make_manifest.py:44-47). Uninstall also deletes import/.
  install_to_quest.ps1 -Mame already takes raw files via the PC (untested). TOP: test 1 = prepared-files import on dev v0.33 (no
  build); test 2 in parallel = Android build of fm-setup, timed on the headset from /data/local/tmp, md5s vs PC. FOLLOWED.
- F33 BUILT (bench): fm-setup for Android arm64 with no source change (tinyfd + fm_pick_folder non-Windows branch link fine):
  work\quest\bench\FightingManiaVR-setup-android md5 dbf275f6db2d0ce6735d638ce0aafa9c (PIE, needs libc/libm/libdl only). Configure
  gotcha: unset RETCOMM_TOOLCHAIN_DIR and its bin from PATH or CMake finds the host SDL3. PC reference outputs work\quest\bench\
  pc_out_fm (8) / pc_out_pm2 (9), md5 lists pc_fm.md5 / pc_pm2.md5. Scripts (parse-checked, untested on a device):
  work\quest\test_import_prepared.ps1 (test 1, dev v0.33, backs up files/user first) and work\quest\test_setup_bench.ps1 (test 2,
  /data/local/tmp/fmbench, deleted in finally). Waiting for the owner's runs.
- F34 (investigator, test1_20261221_165943 / test2_20261221_170134, Quest 3): A1 V: every FM + PM2 prepared file "imported",
  no WRONG/COULD NOT COPY/MISSING, STATUS "All ... in place" for both, import/ emptied. A6: UI thread blocked ~0.56 s (process
  start 46.483 -> "starting Fighting Mania" 47.042), no ANR; an "Activity pause timeout" warning (harmless; owner: "The game
  loaded right away, I didn't see anything out of the ordinary"). A2 V on bionic: Android fm-setup "Setup complete" FM + PM2, all
  8 + 9 outputs md5-identical to the PC. A5 V: FM 1.27 s, PM2 2.77 s real. /data/local/tmp/fmbench deleted (coordinator adb check).
  Backup work\quest\backup_user_20261221_165943 (13 files). Tool note: setup_run.txt shows stderr as PowerShell errors (not failures).
- DECISION: setup < 5 s, runs once -> keep it inline in importAll (no ':setup' process); libfmsetup.so via JNI as F32 with the
  skeptic's fixes. Owner asked (2026-12-21): files placed in the right folder are found automatically? -> yes, that is the design.
- F35 BUILT v0.34: port\android\fm_setup_jni.cpp + fm_setup_jni.map (exports Java_*/JNI_OnLoad only) -> libfmsetup.so
  (CMakeLists if(ANDROID), --exclude-libs,ALL); FightingManiaActivity.java importAll: prepared import, then raw setup per game when
  files still missing and fghtmn.zip/pnchmn2.zip under import/ (<=3 deep), output straight into files/data[_pm2], exe moved to
  files/game[_pm2], re-count; STATUS.txt names both routes + raw result verbatim; fm_setup_core.cpp: "found but unreadable" /
  "folder cannot be read" wording only when find_file finds nothing; make_manifest 0.34/34. Java rebuilt locally (javac --release 11,
  android-35 android.jar, d8 35.0.1). Dev work\quest\FightingManiaVR-v0.34.apk 23aa11a54ba1de651b0a6e7892773353, release
  FightingManiaVR-release-v0.34.apk 3c3ebb7982d52685e1d301a1860ccd85; libmain*.so identical to v0.33; libfmsetup.so 9c99a81a...
  PC Launcher 2f63993fe87fef6771474b7d7a43ad37, setup 2d1caa944b62d3139cb1e9e81930f3b8. Test: work\quest\test_raw_import.ps1
  (install -r, backup user, move data/game dirs to files/aside_<stamp>, push raw files flat, run, md5 vs PC; -Restore). Untested.
- OWNER DECISION 2026-12-21: "do the folder picker after the test": after the v0.34 raw-import test, let the player keep the
  MAME files elsewhere and point the app at them. Preferred route (coordinator, from Android knowledge, U on Quest): Storage Access
  Framework folder picker (ACTION_OPEN_DOCUMENT_TREE, persisted permission), files read by fd or copied to private storage; the
  alternative is All-files access (MANAGE_EXTERNAL_STORAGE). U: does the SAF picker work over our immersive app on Horizon OS; how
  the player reaches it (pause-menu item or first start with no game files). First step: one investigator on those.
- F36 (investigator, test3_20261221_173119, Quest 3, dev v0.34): RAW IMPORT V for both games. Owner: "it loaded fast and both
  games worked". setup fm rc=0 in 1217 ms, setup pm2 rc=0 in 2785 ms, "Setup complete" x2, no UnsatisfiedLinkError; all outputs
  MATCH the PC (FM 7/7, PM2 8/8 excl. m48t58); exes in files/game[_pm2]; raw files kept in import/; PM2 switch + boot fine, no
  crash. UI thread blocked 4.29 s (start -> "starting Fighting Mania"), no ANR. aside_20261221_173119 holds the four old folders
  (coordinator adb check; not deleted). Issues: STATUS.txt is rewritten by every start, so the raw result is lost after a restart
  (fix: keep the last raw-setup result); the script transcript misses native output. Untested: release APK fresh install.
PROGRESS CHECK 2026-12-21 (F30-F36): KNOWN: Quest import folder works; raw MAME import works on the headset, bit-identical to the
  PC, ~4 s once. RULED OUT: need for a separate setup process. CONTINUE: folder picker (owner), then the release fresh-install test.

## S7: MAME folder picker on the Quest (owner 2026-12-21, ACTIVE)
- F37 (investigator, design, web + code, nothing run): SAF picker over an immersive VR activity reported unreliable on Quest 2/3
  (onActivityResult not firing until the Meta button / sleep-wake: communityforums.atmeta.com .../1058448, discussions.unity.com
  .../1555922); a non-VR build picks normally. Android 11+ tree picker refuses storage root and Download -> needs e.g. /sdcard/MAME.
  iso_reader.cpp:205-210 needs exists() + .chd -> /proc/self/fd paths fail without a fork change -> COPY to cache. Native->Java
  call pattern fm_vr.c:4736-4748 (switchGame). DESIGN (INFERRED): MameFolderActivity, plain 2D, own process ':files', opened after
  the game process ends; tree URI persisted (files/user/mame_folder.txt); worker thread: DocumentsContract children (<=3 deep), copy
  to cache, nativeSetup, move exe, delete copies, restart game. Triggers: pause-menu item + onCreate when FM files missing and no
  import zip. STATUS fix: keep files/user/setup_<game>.txt. Fallback: MANAGE_EXTERNAL_STORAGE via appops (no picker).
  U: picker result returns without a Meta-button press when no VR session runs. NEXT (cheapest): spike build that only picks + logs.
- F38 BUILT spike v0.35 (dev key, debuggable, versionCode 35): port\android\MameFolderActivity.java (new; 2D, process ':files',
  exported=true for adb; tag FMFolder; picker + persist + tree listing + timed 918xxb02.chd copy to cache, deleted after) +
  make_manifest.py entry; native libs = v0.34. work\quest\FightingManiaVR-v0.35-spike.apk md5 f013bff9a43c4f26e0393bc17a1770e0.
  Script work\quest\test_folder_spike.ps1 (case A: game stopped; -CaseB: over the running game); MAME files pushed to /sdcard/MAME.
  Build notes: javac needs -encoding UTF-8; make_manifest.py must run without python -I (imports axml). Untested on device.
- F39 (investigator, test4_20261221_174333, case A): owner: "the picker opened but it was very squished and hard to use. there
  was no MAME folder so I picked another folder and it said files not found as expected". LOG: no /sdcard/MAME: script bug,
  test_folder_spike.ps1:19 Adb function is an advanced function so `-p` binds to -PipelineVariable ("mkdir: Needs 1 argument",
  reproduced locally); pushes then failed/zips "Is a directory" (coordinator: no stray *.chd or MAME* under /sdcard, depth 2).
  FMFolder: picker opened 17:43:40.592 -> "picker cancelled after 106756 ms (resultCode 0)" 17:45:27.348, no "picked" line, no
  listing; vrshell "press1" sound 137 ms before (INFERRED: a shell back/close tap); DocumentsUI failed to open initial primary:MAME.
  Result delivered without Meta, but as a CANCEL: a real folder pick is UNTESTED. Panel: 500x800 @200dpi = Meta default 400x640dp
  portrait; MameFolderActivity has no <layout> (make_manifest.py:51). Fix: <layout android:defaultWidth=1024dp defaultHeight=640dp/>
  (developers.meta.com/horizon/documentation/android-apps/panel-sizing). CONTRADICTION owner vs log -> skeptic checkpoint.
- SKEPTIC (contradiction checkpoint): log reading wrong scope: the script stopped capturing ~1 s after the cancel while the panel
  stayed usable (dumpsys RESUMED). TOP: read the headset's logcat + persisted URI grants now. FOLLOWED (coordinator, saved as
  test4_20261221_174333\logcat_fmfolder_after.txt): second picker 17:45:31.234 -> "picked .../tree/primary%3ARoms after 22181 ms"
  17:45:53.415, "persistable permission taken", onResume at .423 (no Meta press), "listed 35 entries in 210 ms", all five "not
  found"; dumpsys: UID 10222 holds a persisted grant on primary:Roms. OWNER WAS RIGHT. V: a real SAF folder pick returns to the 2D
  ':files' activity at once, without the Meta button. Tool lesson: the script ended the capture on the first cancel (same pattern
  as the late-frames counter). Still U: CHD copy speed through the provider; whether a <layout> size also widens DocumentsUI.
- F40 BUILT v0.36 (folder picker, full): MameFolderActivity production (1024x640dp <layout>, modes pick/setup/buttons, releases
  other grants, files/user/mame_folder.txt, copy set to cache/mame -> FightingManiaActivity.runSetup (one implementation, also used
  by rawSetup) -> delete copies in finally, setup_<game>.txt); first start: after importAll, if FM files missing -> super.onCreate,
  start MameFolderActivity, finish, kill process after 1.5 s (switch FM573_NO_FOLDER_PROMPT=1 in files/env.txt); pause menu GAME >
  CHOOSE MAME FOLDER (fm_vr.c, all inside #if __ANDROID__, Windows preprocess token-identical, outputs work\quest036\pp) ->
  chooseMameFolder() -> RestartActivity target=folder; STATUS.txt appends the last setup_<game>.txt; axml.py defaultWidth/Height.
  Dev FightingManiaVR-v0.36.apk d20ea7bba33f597b4efee86e6ee182da, release a8b730c8518db20dc1b9cc8ab4032afd; libmain.so ee5569fa...,
  libmain_pm2.so 653f158d..., libfmsetup.so unchanged. Script work\quest\test_folder_picker.ps1 (Adb bug fixed, live logcat to
  file until Enter). Untested on device.
- F41 (investigator + coordinator, test5_20261221_181509, dev v0.36, Quest 3): owner: "it was easy to use and it worked"; "I ended
  the test because everything looked good". V: first start with FM files missing opened the folder window ~1.0 s after launch
  (mode pick), game process killed cleanly; picked primary:MAME, released the primary:Roms grant, one grant left; 5 files found in
  56 ms; 918xxb02.chd copied 658 MB/s, a09jaa02.chd 772 MB/s; FM set up 1.4 s, PM2 3.0 s; cache copies deleted (cache/mame gone);
  setup_fm/pm2.txt kept; all FM 7/7 and PM2 8/8 outputs MATCH the PC (coordinator compare; pc_*.md5 use '*name'); panel 1280x800
  @200dpi = 1024x640dp. ISSUE: "Start game" started Punch Mania 2 (saved game_choice.txt = pm2) while the window said "Fighting
  Mania is ready". UNTESTED: the pause-menu CHOOSE MAME FOLDER item (owner quit from the Meta menu after PM2 started), setup mode
  with a saved folder, FM after Start game.
- OWNER DECISION: "Two start buttons". F42 BUILT v0.37 (Java + manifest only): MameFolderActivity "Start Fighting Mania" / "Start
  Punch Mania 2" (each enabled when filesInPlace for that game), writes files/user/game_choice.txt fm|pm2 (same file as fm_vr.c
  game_switch / choosePm2) then starts the game; status "Ready: press a start button". Dev FightingManiaVR-v0.37.apk
  8835f14932e7e2390fb0c00fcf57de9b (debuggable=true), release 29f1690b44aa6e249b7a6eb50c8d4e52 (debuggable=false, coordinator aapt2
  check); libs identical to v0.36. Script work\quest\test_folder_buttons.ps1 (also tests the pause-menu item). Untested on device.
 port\fm_pick_folder.h is untracked.
- (done) NEXT (S4): the VR build: a Linux/GLX branch in the fork's psx_openxr.c and the CMake option, as the skeptic set out above
- F4 run: port\frame\push_frame_flat_data.bat <address> once, then run_frame_flat.bat <address> [seconds]; log work\frame\logs\frame_flat.txt.
  Saves on the headset: ~/fightingmania/user. Scripts clear PSModulePath (from PowerShell 7, Get-FileHash was not found; fixed, both tested)
- WSL tools (2026-12-20): aarch64 g++ 15.2 installed; arm64 sysroot and SDL in /root/frame_work (Ubuntu distro). The builder ran
  `wsl --shutdown` to clear a start error; after the restart Ubuntu's own unattended-upgrade did 125 package upgrades. No compiler, linker,
  libc or cmake package among them (dpkg.log), /root/kbm_build still exists; Keyboardmania's Frame build not retried since
- F4 (after F3) must log "GL GPU pipeline ready": a GL failure falls back to software silently (gpu_gl_renderer.c:6761)
- Shared edits later: own Linux branch and CMake option (default OFF); Windows/Android preprocessed psx_openxr.c must stay identical;
  PC flat, PC VR and Quest rebuilt and one owner smoke run each
| F2 | what in our code must change for a Linux arm64 OpenXR build? | read only, repo + fork | 40 tool calls | no Linux OpenXR path today; edits sit in ~5 shared files (openxr_dependency.cmake, psx_openxr.c, gpu_gl_renderer.c, main.cpp, fm_vr.c) | feasible by code reading; nothing built |

F2 details (code reading, report 2026-12-20):
- V: Linux OpenXR is blocked at openxr_dependency.cmake:15 and psx_openxr.c:161 (windows.h); only WGL and Android EGL/GLES bindings exist
- V: the Vulkan renderer halts with 2 MB VRAM (gpu_vk_renderer.c:1402); software works for a flat picture, the VR scene needs GL
- V: generated C for both games and the prepared data are on this PC; the generated C has no SIMD or inline asm
- GUESS, size by binding: GLES or GL through EGL (XR_MNDX_egl_enable) 150-300 lines; GLX 100-200; Vulkan only 800-1,500, highest risk
- V: the code suggests Touch + simple controller profiles only, and a refused Touch profile is fatal (psx_openxr.c:290-320)
- U: a flat Linux arm64 build (PSX_OPENXR=OFF) needs no source change; proposed as the first build, before any shared edit
- U: the Frame's GLES has dual-source blending (EXT_blend_func_extended), which the Quest shader rewrite enables

## S6: LAUNCHER / BUILDER (ACTIVE 2026-12-21, owner's choice; open list item 1)
Why first: owner chose it; it could also offer the new build routes (Frame, Quest NDK) instead of hand-run scripts.
L1 (investigator, survey, read only, 2026-12-21):
- V: repo\recomp-ui = unmodified upstream submodule (RetroPortingToolKit/recomp-ui f009bd7), generic ImGui PSX/SNES launcher; all game
  wiring is in the fork's main.cpp under RECOMP_LAUNCHER (board media stands in for the disc, Browse locked: main.cpp:1957-1967, 17718,
  20852, 21097; check = fm_board.c:760-785 board_media_check; marquee mod picker fm_board.c:787-798)
- V: built into both PC exes (PSX_RECOMP_UI=ON, PSX_SETUP_WIZARD=OFF in build\port and build\port_pm2); Android OFF
- V: only play_launcher_test.bat (FM) opens it; every other play_*.bat, Frame run scripts and the Quest activity pass --no-launcher.
  No PM2 launcher script. No FM/PM2 choice in the launcher (switch = VR pause menu + FM573_SWITCH_FILE)
- V: upstream HAS a builder ("Generate & rebuild", toolchain download: recomp_launcher.h:2095-2190, main.cpp:3585-3602, 21112) behind
  PSX_HAS_SETUP_WIZARD / PSX_HAS_CODEGEN_SETUP_HOST: OFF in our builds. No builder of our own anywhere
- V: multitap_analog in game/game.toml is written by the launcher's Play path (main.cpp:21341-21348); launcher settings go to
  <exe dir>\settings.toml (main.cpp:20670), not FM573_USER
- V: last launcher run (work\user_test\logs\console_last.txt, Nov 23 20:33): "boots from board storage, no disc", "launcher closed;
  exiting.", bios exit_no_game_entry; no "[fm573] board data in" line. U: whether that run used the board-media build (unflushed printf?)
- V: no Quest/adb/APK/Frame notion in recomp-ui or fm_setup.cpp. Surprise: FightingManiaVR-setup.exe dated Nov 24
- U: what the owner's "issues" were (never written down); whether "builder" = players recompile, or builds Quest/Frame for the owner
- U: ae_bios_verify accepts the 573 BIOS (main.cpp:11997, not traced)
NEXT: owner's answers to: what goes wrong; what "builder" means; players or owner first.
OWNER GOAL (2026-12-21): "the application that players use to build the PCVR version from their own files, set the settings and
launch the game. The quest and frame versions typically build the game in the headset, but PC needs a launcher interface."
So: PC only, player-facing: own MAME files -> built PCVR game -> settings -> launch. Quest/Frame out of scope here.
- U (owner's statement, not checked): Quest/Frame build the game on the headset.
L2 (investigator): what pipeline a player's PC needs (files -> setup data -> recompile -> compile -> exe) and how far the upstream
builder (PSX_HAS_SETUP_WIZARD / CODEGEN_SETUP_HOST) covers it for a board-boot 573 game.
L2 VERDICT (investigator, read only): upstream builder covers ~1/3; its toolchain download is reusable, its generate step is PS1-disc only.
- V: pipeline today = A setup (FightingManiaVR-setup.exe: hashes MAME files, reads the CHD with libchdr, writes board data AND the game
  EXE) -> B BIOS C (tools/regen_bios.sh, bios/700B01.toml) -> C game C (psxrecomp-game.exe --config game.toml) -> D cmake/ninja build
  (port/CMakeLists). Generated C (BIOS and game) is gitignored. No script chains A-D; files move by hand copies.
- V: tools = retcomm cmake-clang-v1 pack (llvm-mingw, CMake, Ninja, SDL3, busybox, python), libwebp downloaded at first configure.
  Upstream downloads the pack from RetroPortingToolKit/RetroPorting-Toolchains releases (toolchain_pack.py:27,920).
- V: upstream gaps for 573: needs [game].disc + [prepare_disc]; BIOS regen only SCPH1001/OpenBIOS (not 700B01); host wants
  psxrecomp_cli.py next to game.toml; setup host only with no BIOS backends linked (main.cpp:3595); port uses
  psxrecomp_add_runtime_target, no codegen_setup.c, so PSX_HAS_CODEGEN_SETUP_HOST is never defined.
- V: FM573_DATA_DIR is an absolute dev path baked in at configure (port/CMakeLists:42).
- V: settings live in 4 places: ~40 env vars set by .bat files (VR on/off, Hz, room, cabinet, resolution...), FM573_USER\vr_settings.txt,
  <exe>\settings.toml, game.toml multitap_analog. The launcher shows none of the VR/resolution ones.
- V: PM2 = same pipeline, different inputs/switches (--game pm2, FM_GAME=pm2, game_pm2/).
- V: RELEASE POLICY CONFLICT in the handoff: :1140 (owner, "same as PSXRecomp": ship the built exe, recompiled code inside, no compiler,
  no first-launch build) vs :1365 (later plan: ship our source only, first-launch local build, t704). Owner's goal today = local build.
- V: the Quest APK ships a prebuilt libmain.so built on the PC/cloud from game/generated (build_apk.sh:13); Frame was cross-built in WSL
  on the PC. Owner said Quest/Frame "build the game in the headset": contradicts the code. Ask the owner.
- U: psxrecomp-game and regen_bios run without Ghidra; licences for shipping fork source (PolyForm NC) and the toolchain pack.
NEXT: owner decides (1) prebuilt exe vs local build, (2) whether the headset statement refers to a plan. Then skeptic before choosing approach.
OWNER DECISION 2026-12-21: "Ship prebuilt exe" (the :1140 policy stands; first-launch local build / t704 dropped). So the PC app =
setup (own MAME files, hash check, board data) + settings + launch, FM and PM2; no compiler on the player's PC. Headset-build question
unanswered (not needed for this line).
OWNER CORRECTION 2026-12-21: no headset build. On Quest/Frame the player installs the program like any other and picks the MAME files'
location INSIDE the game; on PCVR that choice is made in the launcher BEFORE starting the game. (Contradiction with the code resolved.)
L3 (investigator, design options, read only): how to build that app: compare options, list what each must change.
L3 VERDICT: ranked (b) separate launcher exe > (a) extend in-exe recomp-ui launcher > (c) recomp-ui as a library.
- V: Nov 23 "launcher closed; exiting." = RECOMP_LAUNCHER_RESULT_QUIT (recomp_launcher.h:2597; main.cpp:21450-21466): the launcher window
  was closed; Play never started the game. A red row blocks Play (comments main.cpp:12000, 12427). U: red row or owner closed it.
- V: data folder = $FM573_DATA else baked FM573_DATA_DIR (fm_board.c:193-195, 865; fm_vr.c:124-135; fm_sfx.c:165); setup default
  <exe>\user\data (fm_setup.cpp:355-358). <exe stem>.game.toml beside the exe wins (main.cpp:2912-2937).
- V: multitap upsert writes game.toml (main.cpp:21345), settings.toml to the exe folder (20670): both fail under Program Files.
- V: VR on = FM573_VR (fm_vr.c:6062-6066) + PSX_OPENXR_ENABLE (main.cpp:2284). U: whether the latter is read after the in-exe launcher.
- V: game switch = FM573_SWITCH_FILE + .go file, parent loop restarts (fm_vr.c:4455-4470, 4719; play_vr_games.bat). The fork's
  regional_launch.h multi-exe hand-off is keyed by PS1 disc identity: doesn't fit without shared-runtime changes.
- (a): fork main.cpp + recomp-ui (never modified) + game repo, ~600-1000 lines GUESS, settings stay split, each exe must start the other.
- (b): game repo only: grow port\fm_setup.cpp into a launcher (setup, settings page, FM/PM2 x flat/VR); starts exes with --no-launcher
  (the tested path of every play_*.bat), sets env, replaces play_vr_games.bat's loop; one settings file in %LOCALAPPDATA%\FightingManiaVR
  with FM573_USER there; baked data fallback -> <exe>\user\data. ~800-1200 lines GUESS. U: ImGui available in recomp-ui/src/third_party.
- V (surprise): play_vr_games.bat runs PM2 with FM573_USER=repo\data573 but clears it for FM: the games' VR settings may live apart.
- V (surprise): game.toml's exe= names copyrighted data; game.toml ships beside the exe (made by setup in a release?).
- Player settings (grouping GUESS): launch (game, flat/VR, resolution, supersample, Hz, mirror vsync, dynres); game (free play, skip
  warnings, fast boot, DIP, marquee image); body (height, headset floor, gloves); vr_settings.txt items already saved in the VR menu;
  dev/test switches (bench, AB, sweep, autoplay, perf, ...) hidden.
NEXT: skeptic checkpoint (committing to an approach).
SKEPTIC CHECKPOINT 2026-12-21 (followed): (b) right direction; L3 wrong in 2 places. CORRECTIONS: per-game folder must be FM573_DATA
(both games write main_flash.bin/card1.bin; setup's default <exe>\user\data for both -> PM2 setup overwrites FM's); FM573_USER can be
shared (RTC names differ, fm_board.c:97/116; Quest shares user/, Activity:257). Quest "in-game picker" = Java importAll at start
(Activity:246), no shared C++ setup; the Quest layout (data/, data_pm2/, user/, assets/, logs/, switch file, env.txt) is the reference:
copy it one for one. "user_test" log loaded F:\FightingMania\repo\game\game.toml: a dev-path run, not a player layout.
- U (biggest): whether the prebuilt exe reads game.toml's exe= (GQ918_EAA_main.exe) and the BIOS at run time, and against which paths;
  whether <stem>.game.toml beside the exe is the release route.
- Risks: baked FM573_DATA_DIR hides missing files on the owner's PC; PM2 never run with FM's layout; shared vr_settings.txt may carry
  FM-only values into PM2; env must go through the Win32 environment block (check in child log); launcher must capture child stdout
  (set FM573_LOG_DIR); launcher stays alive as the switch parent loop.
- DO: L4 release-folder experiment before any launcher code: copy both exes + DLLs + assets to a fresh folder, setup into data/ and
  data_pm2/, hand-written .bat with --no-launcher and paths only inside that folder; console lines prove the paths. Owner question:
  do both games boot, and does the pause-menu switch work both ways? That .bat = the launcher's spec. Then: launcher step 1 (setup +
  start + .go loop, no settings page).
L4 (builder): stage C:\FMtest and its .bat.
L4 BUILT + flat check 2026-12-21: F:\FightingMania\stage_release_test.bat, play_release_test.bat [fm|pm2] [vr|flat] (old Nov 22 one
kept as work\play_release_test_old_nov22.bat). C:\FMtest: both exes (import only Windows DLLs), setup.exe (+libc++.dll, libunwind.dll),
<stem>.game.toml per exe, data\ 50M, data_pm2\ 114M (from setup, all checks ok), assets\ 18M (6 .fmm + vr_hands.txt; vr_art_*.fmt left
out), user\, logs\.
- V (flat, both games, 20-25 s, logs\console_fm_002529.txt): config, BIOS, board data all from C:\FMtest; zero F:\FightingMania paths;
  "text image guard armed (local EXE)"; shared user\ holds m48t58.bin + m48t58_pm2.bin.
- V: <stem>.game.toml needs a [recompiler] block (dummies OK) or the exe stops; game.exe IS read at run time (text guard, main.cpp
  378-395; missing -> guard not armed, code interpreted); exe= resolves relative to the toml folder (set to data/..., data_pm2/...).
  So in a release, setup (or the launcher) must write the <stem>.game.toml or it ships without game data in it.
- V: exe writes beside itself/cwd: keybinds.ini, input.ini, card*.mcd, mods\, scph1001\, psx_last_run_report.json, heartbeat.
  Launcher must set cwd to a writable folder (or these move). FM573_DATA must always be set (baked dev fallback).
- U: VR and the .go switch loop from C:\FMtest; VR look without vr_art_*.fmt; build\port\assets (UI fonts) not copied (unused with
  --no-launcher). OWNER RUN NEXT.
OWNER 2026-12-21: "I don't see where to load the mame files" (expected: staging ran setup; picker = launcher step 1) and "memory card
stuff left over from the PS1 implementation. Are we able to remove that?" (U: where seen: files in C:\FMtest or a screen; asked).
L5 (investigator, memcards, read only): V: memcard.c:254-296 writes cardN.mcd unless the slot is disabled; existing switch =
settings.toml [memcard] enable1/enable2 (config_loader.cpp:3497-3502, main.cpp:20182-20183, default true main.cpp:19179); no game.toml
key/env/board-boot gate; MEMCARD_SLOTS build knob rejects 0 (runtime.cmake:1547-1552). In-exe launcher shows a memcard panel
(psx_profile.h:111, launcher_imgui.cpp:3180-3360): hiding it needs fork+recomp-ui (moot under design (b): never shown). scph1001\ =
save-state folder (non-OpenBIOS token, main.cpp:23293-23323); memcard_dir movable (--memcard-dir main.cpp:19041 / game.toml [runtime]
memcard_dir). mods\ always created (main.cpp:20383-20391): fork change to stop. heartbeat sio_card_active 0, mc_max_state 0 (one short
run). U: games/BIOS never probe the card port over a full session.
PLAN (no fork change): launcher writes settings.toml with enable1/2=false and sets memcard_dir to user\saves (keeps save states, out of
sight). mods\ left for now (shared-runtime change -> skeptic if wanted).
OWNER SCREENSHOT 2026-12-21: the memcard stuff = the IN-EXE recomp-ui launcher ("Fighting Mania - Launcher", "PLAYSTATION", Card 1/2
panel, "No disc selected", Serial/Region/ISO header/SBI ?, PLAY greyed out). So the owner opened the exe directly (not the .bat).
INFERRED: PLAY greyed = the Nov 23 "issues" (a red/unmet disc row blocks Play, main.cpp:12000/12427). Design (b) never shows this
screen; to stop players meeting it when they double-click a game exe, build the release exes with PSX_RECOMP_UI=OFF (game repo
configure option, no fork change; U: exe then just boots, check) and ship a "Fighting Mania VR" launcher exe as the one to open.
L4 OWNER RUN 2026-12-21: "I did the VR test and both games work" (from C:\FMtest via play_release_test.bat). V (owner): release-folder
layout works in VR for FM and PM2. U: the pause-menu switch both ways (asked). Layout + play_release_test.bat = the launcher's spec.
L6 (builder): launcher step 1 = setup + game.toml writing + memcards off + Play FM/PM2 (VR/flat) + switch loop; no settings page.
L6 BUILT (label L6.1, uncommitted, game repo only): port\fm_launcher.cpp 422 (+ .rc, .manifest), fm_setup_core.cpp/.h (fm_setup.cpp
core, shared with the setup exe, which shrank to 89 lines; --verify still passes), CMake target fm-launcher ->
FightingManiaVR-Launcher.exe md5 9d9a966bcd4507a075f54e0a1cff3559 (Win32 controls + tinyfd; needs libc++.dll, libunwind.dll). Game
exes not rebuilt. V: settings.toml is read under --no-launcher (main.cpp:19994); launcher rewrites only [memcard] enable1/2=false
and passes --memcard-dir <root>\user\saves; remembers folder/mode in launcher.ini; env via CreateProcessW block; cwd=<root>.
V (headless --selftest into C:\FMtest2, 22 s, FM flat): config/BIOS/data/saves all C:\FMtest2, 0 F:\FightingMania paths, no *.mcd;
user\saves holds an (empty?) scph1001 entry. U: the window (clicks, minimise/restore, .go switch loop) never exercised.
C:\FMtest2 is used up (filled by the self-test); C:\FMtest3 = fresh (exes, launcher, DLLs, assets, empty user\ logs\; md5 checked by
coordinator). OWNER TEST NEXT: C:\FMtest3\FightingManiaVR-Launcher.exe.
L6 OWNER TEST 2026-12-21 (C:\FMtest3, VR): "All worked" (setup from the picker, Play VR, pause-menu switch both ways, launcher back
on quit). V (owner). Launcher step 1 done.
PROGRESS CHECK (S6, 7 reports): KNOWN: the PC app = separate launcher exe, game repo only; release layout (Quest-style folders) works
in VR for both games; memcards off via the existing settings.toml switch. RULED OUT: player-side build (owner: prebuilt exe);
extending the in-exe recomp-ui launcher. CONTINUE: step 2 = settings page; step 3 = release exes built with PSX_RECOMP_UI=OFF.
OWNER 2026-12-21: settings list approved (display: res, supersample, Hz, dynres; game: free play, skip warnings, fast boot, marquee;
player: height, headset floor, gloves; reset VR options; dev switches hidden). Also: "make it look nicer and be resizable", theme with
"a similar vibe as the game". Constraint: original look only (no Konami art, logos or characters). Mockup shown (black/crimson/bone,
game cards left, settings right); awaiting approval. Likely needs a toolkit change from Win32 controls (U: builder's choice).
OWNER asked for an anime style like Fist of the North Star. Coordinator: generic 80s action-anime style only (ink lines, halftone,
speed lines, burst, brush lettering, sunset wasteland palette); never FotNS characters, logo, scar motif, catchphrases or traced art.
Option offered: show art from the PLAYER'S OWN game files at run time (not shipped); effort U (needs an investigator). Anime mockup shown.
OWNER: "Also look into game art" (= build the anime style AND investigate). In parallel: L7 builder (step 2: settings + resizable
anime theme, new folder C:\FMtest4, screenshots to work\launcher_shots\) and L8 investigator (game art from the player's files,
scratch work\art_probe\, read only). Different files.
L8 VERDICT (investigator): feasible by screen capture, not by decoding. V: repo\logs\census\shot_025.png (gitignored) = FM title
screen 320x240 at frame 2822 (coordinator viewed it: logo, Hokuto no Ken title, character art, "INSERT COINS"). Capture path exists
always-built: gpu_get_display_info (gpu.c:4929) + gpu_display_pixel_rgb (gpu.c:4804) + png_write_rgb, after gl_renderer_sync_cpu
(debug_server.c:10745 does this; debug server itself is dev-only). Hook site: fm_board.c frame hook (521-529 state words, 617/623).
V: flash has ~2,668 .tim names but data is packed/compressed (raw TIM scan = noise); decoding = weeks, rejected.
PLAN (not approved yet): game-repo hook behind a switch: first boot, attract GAME==0 after ~frame 2830, not-mostly-black check ->
user\title.png once; launcher shows it if present, else theme art. U: sync_cpu safe from the emu thread under GL/VR; same frame every
boot; free-play title text; PM2 title frame unknown (needs a probe run). Wait for L7 (it edits fm_launcher.cpp).
OWNER 2026-12-21: "Yes, add it". L9 (builder, after L7 finishes: same build dir and fm_launcher.cpp): title capture hook + launcher
display; check sync_cpu safety under VR first; PM2 title frame via one probe run.
L7 BUILT (uncommitted): fm_launcher.cpp 422->1254 lines, SDL3 + Dear ImGui 1.91.9b (recomp-ui third_party, read-only) on GL 3.2;
Lato (OFL, from recomp-ui assets) in launcher_assets\ with licence; no display face on disk (want Bebas Neue/Anton, OFL: needs a
download = owner's OK). md5 c2513bf373dcb732c3aa178003e5e4b8. Settings stored as set.<id> in launcher.ini, "Game default" = env unset
(VR still defaults to res 480 + SS 2 as the bat). Skip warnings is FM-only (FM_HAS_GAME_HOOKS=0 in PM2). V: selftest
(C:\FMtest4_selftest) supersample 1.5 reached the child ("supersample 1.5x on the internal-resolution target"). Coordinator viewed
screenshots (work\launcher_shots\): theme as approved; at 760 wide the sun overlaps the VR/Flat toggle (cosmetic). U: real-window
clicks, pickers, confirm dialog, switch loop. Fresh test folder C:\FMtest4. OWNER TEST NEXT.
OWNER 2026-12-21 on C:\FMtest4: "it looks good so far then keep going" (partial: which steps were tried not stated; pickers/reset/
switch loop stay U until the next full test). L9 builder started (title capture + display + narrow-header fix), new folder C:\FMtest5.
L9 BUILT (uncommitted, game repo only): fm_board.c +138 (title_shot_poll from input_poll; FM573_TITLE_SHOT=0 off; dev
FM573_TITLE_PROBE; compiled out on __ANDROID__, NOT on Linux: Frame build will include it, untested there); fm_launcher.cpp 1326
(title image in card, crop top 198/240 keeps copyright line, nearest filter; narrow-header fix at 540/760/800).
Safety (code reading, not measured): VR -> render thread off (gl_rth_eligible false, gpu_gl_renderer.c:11382), sync_cpu = one
glReadPixels on the emu thread's own context; one look per 24 frames, only in the title window. U: VR hitch (owner to watch).
FM condition: state words top1/GAME0/SUB0/ATTRACT2, timer 60-190, two equal looks: title_fm.png 14 s after launch (flat selftest).
PM2: no state words found; picture-statistics heuristic, frame >= 7000, ~8100 first title: title_pm2.png 35 s (heuristic: risk on
other settings; a miss just leaves the drawn card). Coordinator viewed launcher_1280x800_title.png: both cards show the title art.
md5: FM exe b061a9e1ee9437f41c4ea0445f433c92, PM2 exe 53eea0ec24c54460df60c911079bfeae, launcher 71edd29fba047888d2097df33fb3bb38.
Fresh C:\FMtest5. OWNER TEST NEXT (full: pickers, settings, reset, switch loop, title capture in VR).
OWNER 2026-12-21 (before testing FMtest5): "Let's remove the title screen screenshot in the launcher. I'm not a big fan".
L10 BUILT (uncommitted): title capture removed from BOTH the games and the launcher (L9 superseded; the narrow-header fix kept).
fm_board.c back to 873 lines (pre-L9; no fork png_write/gpu.h include, so the Frame/Linux risk is gone); fm_launcher.cpp 1265
(drawn L7 cards; stb_image decoder gone, stb_image_write kept for --screenshot). Builder flat runs 40 s each (C:\FMtest6_check):
no title_*.png, no title log line; grep clean. Coordinator viewed launcher_1280x800_notitle.png: drawn cards, header fine.
md5: FM exe 74779e87924dd928e7719f5e72c587c0, PM2 exe 11e886c91f9b03ce335621aca43846c4, launcher 9deade21e3d6c79686eb12c701ce30dd.
Fresh C:\FMtest6. OWNER TEST NEXT (full: pickers, settings, reset VR options, switch loop). Scratch C:\FMtest6_check for owner to delete.

## Open list (updated at SESSION END 2026-12-20; item 1 chosen by the owner for the next session)
1. LAUNCHER / BUILDER (repo\recomp-ui, t1102): owner's choice for the next session ("We will start the next session working on the
   launcher/builder"). Nothing about it was read this session: first ask the owner what is wrong or wanted, then one investigator on
   the current state (handoff t1102 entries, recomp-ui). Open question to settle with the owner: should it also build/launch the Frame
   and Quest v0.33 routes (port\frame scripts, Windows-NDK APK route)?
2. OWNER RUNS NOT YET DONE (builds ready, F27): (a) PC PM2 switch via play_vr_games.bat (pause > GAME > PLAY PUNCH MANIA 2, twice);
   (b) Quest v0.33 via work\quest\quest_vr.ps1: first test of the Windows-NDK build route (U): picture+sound, pads, leather gloves
   gone, PM2 switch. Logs to a FRESH investigator. Needed before lock-in of this session's work.
3. LOCK-IN of the S4/S5 work (nothing committed this session): fork 3 files (Linux-only), fm_vr.c hand skip, make_manifest.py 0.33;
   decide whether port\frame\ (untracked) and docs\HYPOTHESES.md (untracked) go into the repo.
4. Frame follow-ups: PM2 on the Frame; fence with the dashboard and game switching; boot-speed question (74-90 fps for ~30 s after
   boot: does it look fast?); remaining slowdown under heavy punching (accepted for now); see-through pads' cost.
5. S1: the game switch leaves the room ("going out of the room really breaks the illusion") (owner's item, 2026-11-24)
6. S2: Punch Mania 2's own hooks: the warning skip, and the pop-out sprite rules (FM's hooks stay off in PM2)
7. S3: 90 Hz with the cabinet on: ~84 fps (59 % of samples at 88+); cabinet off holds 90. 72 Hz holds.
8. The player APK on a fresh install (built, never tried: a fresh install wipes the app's data)
9. README status table: phases 2-4 (disassembly, MAME tracing, pad bench) still marked in progress / not started; update or close them

---

## S1: switching games without leaving the room (open)
- V: the switch works on PC and Quest (owner, 2026-11-24 20:10 and 20:55)
- U: the room break comes from restarting the program (a full process restart per game), not from a deliberate scene change
- U: both games can live in one process (two recompiled programs, one runtime), or the restart can be hidden (fade, the room kept on screen by a stub while the next game starts)
| # | Hypothesis | Test | Budget | Result | Verdict |
|---|------------|------|--------|--------|---------|
| H1 | the switch is a process restart | read the switch code (PC and Quest) and its log lines | read only, 30 tool calls | — | open |

## S3: 90 Hz with the cabinet on (open, lower priority)
- V: v0.30 at 90 Hz: cabinet on 84.5 fps avg, cabinet off 89.9 (handoff)
- U: the next levers named in the handoff (game picture 1x above 72 Hz; more of the scene on the lean program) are where the time goes: measure before choosing

Progress checks:
- 2026-12-20 SESSION END (F25-F27 + coordinator checks): KNOWN: the Frame runs FM in VR with the fence fix (no flicker, 0 timeouts,
  clean exits); PC PM2 and Quest v0.33 rebuilt from today's shared code. RULED OUT: lamp merge, mirror vsync, per-XR-frame stepping
  as slowdown causes. CHANGE DIRECTION: S4/S5 parked; next session the launcher/builder (owner), with the two owner runs pending.
- 2026-12-20 (6 more: SDL cause, probe fix, F4 build, F5 build, timing, F6): KNOWN: the game runs flat and in VR on the Frame with no
  change to Windows/Android code; VR holds 72 Hz most of the time. RULED OUT: our CPU submit as the cause of run A's bursts.
  CONTINUE: yes, on the flicker; first settle one-eye vs both (owner) and line up our CSV with the bursts.
- 2026-12-20 (5 reports: F1, F2, skeptic, F3 build + coordinator check): KNOWN: OpenGL through OpenXR works on the Frame for Godot; our
  code needs a Linux OpenXR branch. RULED OUT: GitHub build route (game code online), the current Quest APK as a quick baseline.
  CONTINUE: yes, F3's run decides the binding.

---

## Past dead ends (patterns to watch for)
- **A tool reporting the wrong thing:** the "late frames" counter took the display period as the shortest recent interval (1,124 of 1,523
  "late" frames were normal); fixed to the median of the last 128. Check counters before acting on them.
- **A backup step breaking the run:** v0.21's black screen came from `quest_vr.ps1`'s RTC backup breaking `files\user`.
- **Line endings from the device shell:** a plain `git add` stored `iso_reader.cpp` with CRLF (every line changed); fixed by amending with an LF blob.
- **APK hand-over:** `device_commit_files` sometimes lands an APK late; always re-check the md5.

## Closed (short)
- Recompiled game plays full fights on PC with music (R6, 2026-11-20); PCVR; native Quest with Meta hands, bare-hand controls, steady 72 fps
  in fights; Punch Mania 2 as a second game on PC and Quest; the game switch on both (v0.32, locked in).

- F43 (2026-12-21): v0.37 test, owner: both start buttons start the right game; the pause-menu CHOOSE MAME FOLDER opens the folder window, but SMALL (first-start path is wide). Guess (U): the window lands in RestartActivity's task and Horizon sizes the panel from it. v0.38 gives MameFolderActivity its own taskAffinity (PKG.files) and logs task id/isTaskRoot. Dev md5 9f71ea1102d2ff95acd223a333fc74d0, release 703e9c67ecbb4a4fbeac7d91b34278cc. Test: work\quest\test_folder_wide.ps1 -> test7_<stamp>.
- F44 (2026-12-21): v0.38 CONFIRMED by owner: the pause-menu folder window opens wide. Log test7_20261221_222057: version 0.38, task id 7052, isTaskRoot=true. The task-affinity guess in F43 moves to V.

## Progress check / session end 2026-12-21
- New: Quest install from raw MAME files works both ways (import folder, folder window); folder window wide from every path (taskAffinity).
- Ruled out: nothing open on the folder window; the small panel was the shared task, not the layout.
- Direction: lock in; next session the release-APK fresh-install test first, then launcher/builder. Open list: 1 release fresh install, 2 launcher/builder, 3 PC PM2 switch run, 4 Quest aside folders cleanup (owner OK), 5 README Legal wording vs. recompiled code in the APK (owner's call).


## S8: release v0.38 fresh install (2026-12-21, open list item 1, ACTIVE)
Why first: the route a new player takes, and the only Quest install path not yet run.
- Backup of the dev v0.38 data: work\quest\backup_dev038_20261221_224345 (files/ tar 536 MB, 118 files md5-matched to the headset; import folder tar).
  Owner OK'd uninstall; dev uninstalled; release v0.38 (md5 703e9c67ecbb4a4fbeac7d91b34278cc) installed: versionCode 38, flags without DEBUGGABLE.
  Note: the aside_* folders went with the uninstall (they are in the backup tar).
- F45 test8_release_fresh_20261221 (Quest 3, release v0.38, hands/controllers not noted): V (log + owner): first start opened the folder window;
  picked primary:MAME; 5 files found; FM set up 1.3 s, PM2 2.8 s, rc=0; cache copies deleted; "Start Fighting Mania" wrote game_choice fm 22:49:41.
  OWNER: "the screen was black. After about 15 seconds I heard the sound but saw nothing"; a second start the same. FAULT: FM black picture with sound
  on the fresh release install. PM2 not tried.
| # | Hypothesis | Test | Budget | Result | Verdict |
|---|------------|------|--------|--------|---------|
| H1 | the fresh install lacks a file/setting the long-lived dev install had; rival: a release-only difference (debuggable=false, manifest) | investigator: test8 logs vs the dev backup listing and both APKs | 40 tool calls | 15 calls: no files/env.txt on a fresh install -> FM573_VR unset -> fm_vr.c:6116 never enables OpenXR; game runs as a flat 2D activity (log 22:49:41.651 "2D activity", no OpenXR lines; bios reaches game_entry 45.535) | H1 CONFIRMED; rival refuted (manifests differ in 4 bytes, presumably debuggable; U, not decoded) |
- V (investigator + coordinator check): the dev install's files/env.txt (written by quest_vr.ps1, FightingManiaActivity.java:25 "optional") held
  PSX_OPENXR_ENABLE=1, FM573_VR=1 and test switches (FM573_RENDERER=opengl, PSX_INTERNAL_RESOLUTION=480, PSX_SUPERSAMPLE=1, PSX_HOST_SAMPLER=0,
  FM573_VR_PERF=1, PSX_XR_FOVEATION=3, PSX_XR_EYE_SCALE=1, PSX_XR_SIMULTANEOUS=1, ...). Neither APK ships an env.txt. So every Quest test since v0.5
  ran with script-set switches; a player's install has none. Every APK so far is broken for a new player (not only release).
- U: whether the dev-tested values (resolution 480, foveation 3, renderer opengl, ...) are needed for 72 fps; they must become the APK defaults.
- DECISION NEEDED (owner): how to make VR the default: (a) Java sets the tested defaults unless env.txt overrides each line, or (b) ship a default env.txt in assets/fm.
- OWNER DECISION: built-in defaults. F46 BUILT v0.39 (Java + manifest only; libs = v0.38): FightingManiaActivity.onCreate sets 10 defaults via
  Os.setenv (FM573_RENDERER=opengl, PSX_INTERNAL_RESOLUTION=480, PSX_SUPERSAMPLE=1, PSX_HOST_SAMPLER=0, PSX_OPENXR_ENABLE=1, FM573_VR=1,
  PSX_XR_FOVEATION=3, PSX_XR_EYE_SCALE=1, FM573_VR_REAL_HANDS=0, PSX_XR_SIMULTANEOUS=1), logs "default K=V", then env.txt overrides
  ("env <line>"). Left out: FM573_VR_PERF (only the perf overlay at start, fm_vr.c:1677), bench/test switches. Dev FightingManiaVR-v0.39.apk
  477e7b892076f005e3a0d7c322c1539c (debuggable), release cbc4898d060637ccc8b0ac9d2d970533 (not debuggable, aapt2); md5s re-checked by coordinator,
  diff read. Staging work\quest039. Untested on device.
- F47 test9_release039_fresh_20261221 (Quest 3, release v0.39 fresh install, uninstall OK'd by owner): OWNER: "everything seems to have worked as
  expected". LOG: folder window -> FM set up 1.2 s, PM2 2.6 s; "Start Fighting Mania" 22:59:38.505 -> pid 32251 "default FM573_VR=1", "Immersive
  activity detected"; in-game switch 23:00:23 -> pid 32537 Punch Mania 2, defaults applied. (Owner reached PM2 by the in-game switch, not the window's
  PM2 button; the window's PM2 button was V on dev v0.37/v0.38.) S8 CLOSED: the new-player route works on the release APK. F46 moves to V.
- Tool lesson: the AudioStreamBuilder "this is a 2D activity" line appears in the VR game processes too (32251, 32537): not evidence of a flat start.
  F45's verdict still stands on the missing FM573_VR / no OpenXR lines.
- Open list now: 1 launcher/builder (ask owner), 2 PC PM2 switch from the launcher, 3 Steam Frame README steps end to end, 4 README Legal wording
  (owner's call); v0.39 uncommitted (Java + manifest). Quest aside_* folders: gone with the uninstall (copies in backup_dev038_20261221_224345).
- OWNER 2026-12-21: release v0.39: "Start Punch Mania 2" from the MAME folder window works. PC: PM2 started from the launcher works
  (owner run, no log read). Both CLOSED. Open list: 1 launcher/builder (ask), 2 Steam Frame README steps end to end, 3 README Legal (owner's call).
- OWNER DECISION 2026-12-21: README Legal wording kept as is (builds ship the recompiled programs, said plainly; no game data). CLOSED.
  Open list: 1 launcher/builder (ask owner), 2 Steam Frame README steps end to end.
- L11 (owner choice 2026-12-21): full launcher test first. C:\FMtest6 was already set up (run 16:28), so the coordinator made a clean
  C:\FMtest7 (exes, dlls, assets, launcher_assets only; md5s = L10). OWNER TEST NEXT: pickers from empty, settings, Reset VR options, switch loop, quit.
- L11 OWNER (C:\FMtest7): "It had the old style windows browser and didn't open to the folder it was launched from". CAUSE (coordinator,
  V by md5/time): wrong build staged. C:\FMtest6/7 hold the L10 launcher 9deade21 (16:13), older than F28/F29's picker fix
  (fm_pick_folder.h 16:38). build\port launcher 2f63993fe87fef6771474b7d7a43ad37 (17:07, newer than its source; differs from F29's
  17e456bf: a later rebuild). Lesson: stage test folders from build\port, not from an older test folder. Fresh C:\FMtest8 = build\port
  launcher + FM 74779e87 / PM2 11e886c9 exes (still newest). C:\FMtest7 is obsolete (owner may delete). OWNER TEST NEXT on FMtest8.
- L12 (owner 23:33, C:\FMtest8, Steam Frame on SteamVR): "they're not coming up in VR. just loading flat screen". Investigator (H1 runtime vs
  rival VR-not-on, 2026-12-21): VR WAS requested (fm_launcher.cpp:345 sets PSX_OPENXR_ENABLE=1 + FM573_VR=1; console shows main.cpp:2293 line);
  no play_*.txt (only written from scene_draw, fm_vr.c:1693/5642) -> no XR frame. Windows OpenXR failures are SILENT: check() and "start-up
  stopped at" print only on Android/Linux (psx_openxr.c:275-280, 1270-1275); failure -> shutdown -> flat (:1284). HKLM ActiveRuntime =
  Virtual Desktop (VDXR); SteamVR steamxr_win64.json only in AvailableRuntimes; vrserver.txt shows no connection from our exes 23:33-23:36.
  Another project on this PC forces SteamVR via XR_RUNTIME_JSON. H1 LIKELY (failing call not proven: guess xrGetSystem in VDXR with no VD headset).
  NEXT: owner run with XR_RUNTIME_JSON=SteamVR's steamxr_win64.json. Fix to decide after: Windows log line for XR failures + runtime choice.
- L12 OWNER RUN (XR_RUNTIME_JSON=SteamVR steamxr_win64.json, C:\FMtest8): "Ok it worked that time". H1 -> V (owner): the flat start was the
  active OpenXR runtime (Virtual Desktop) with the Frame on SteamVR. Rest of the FMtest8 full test (pickers/settings/reset/switch loop): not reported yet.
  FIX to decide (owner): Windows log line for OpenXR start failures (psx_openxr.c check()/begin, Windows branch) + launcher runtime choice.
- OWNER DECISION "build both": L13 builder: (1) fork psx_openxr.c Windows prints for XR start failures + runtime name (Android/Linux unchanged);
  (2) launcher setting "VR runtime" (System default = XR_RUNTIME_JSON untouched; else one per AvailableRuntimes entry) -> XR_RUNTIME_JSON per game start.
  Skeptic checkpoint not called: shared-runtime change is for both games and logging-only (no behaviour change); no U assumption under it.
  Stage C:\FMtest9 from build outputs (lesson from L11).
- L13 BUILT (uncommitted): fork psx_openxr.c +14 lines, all inside #if defined(_WIN32) (coordinator read the diff): "OpenXR <stage> failed
  (XrResult N)", "start-up stopped at: <stage>", "runtime in use: <name> (version); XR_RUNTIME_JSON=...". fm_launcher.cpp: DISPLAY > "VR runtime"
  (set.xr; System default leaves XR_RUNTIME_JSON inherited; options from AvailableRuntimes: Oculus, SteamVR, Virtual Desktop here); logs
  "VR runtime: ..." in launcher.txt; stale path -> System default. Not tied to Reset VR options (that only renames user\vr_settings.txt).
  Builder check (bench-PC, flat, bad XR_RUNTIME_JSON): "OpenXR extensions failed (XrResult -51)" + "start-up stopped at: extensions". Screenshot
  work\launcher_vrruntime_shot.png (coordinator viewed: row renders). md5 FM 8ddf0af9aed52ce6fe39bcab504e4667, PM2 70e6f379a1acdc8abc59b15450764b74,
  launcher a959d13cae58175a15bf319e9e7d1141; C:\FMtest9 staged from build outputs (md5s re-checked). Android/Linux not rebuilt. OWNER TEST NEXT.
- L13 OWNER RUN 2026-12-22 00:01 (C:\FMtest9, Steam Frame on SteamVR): "it worked when I set the runtime to steam vr". LOG V: 00:01:51 System
  default -> "runtime in use: VirtualDesktopXR (1.1.0)", "OpenXR system failed (XrResult -35)" (XR_ERROR_FORM_FACTOR_UNAVAILABLE), stopped at:
  system -> flat (the L12 guess now V: xrGetSystem in VDXR with no VD headset). 00:02:11 FM + 00:02:22 PM2 with SteamVR chosen: "runtime in use:
  SteamVR/OpenXR (2.19.7)", play_*.txt written for both (XR frames drawn). launcher.ini set.xr saved. L13 CLOSED (V).
  Still U from the full launcher test: settings kept across restart (only set.xr seen saved), Reset VR options, the pause-menu switch loop on PC
  (owner started PM2 from the launcher this run). Uncommitted now: v0.39 Java + manifest; fork psx_openxr.c; fm_launcher.cpp.
- Progress check (5+ reports since the last: F45, F46, F47, L12, L13): KNOWN: new-player routes work on Quest (release v0.39) and PC (with a
  runtime choice); both silent-failure paths now log. RULED OUT: release-key/debuggable differences; launcher not requesting VR. DIRECTION:
  continue launcher/builder; finish the rest of the FMtest9 full test, then the owner's next launcher wishes.

## Progress check / session end 2026-12-22 (lock-in)
- New: release v0.39 fresh install works end to end on the Quest (folder window, both games in VR); PC launcher VR runtime choice fixes
  VR with a non-default runtime (Frame on SteamVR while Windows points at Virtual Desktop); Windows now logs OpenXR start failures.
- Ruled out: release-key/debuggable differences (Quest black screen was the missing env.txt defaults); launcher not requesting VR.
- Closed this session: S8 release fresh install; PC PM2 switch from the launcher (owner); README Legal (kept); Quest aside_* folders (gone with the
  uninstall; copies in work\quest\backup_dev038_20261221_224345).
- OPEN LIST (next session): 1 finish the C:\FMtest9 launcher checks (settings kept across restart, Reset VR options, PC pause-menu switch loop,
  in VR with the runtime set to SteamVR); 2 then the owner's next launcher/builder wishes (ask); 3 Steam Frame README steps end to end;
  (The psx_openxr.c change is _WIN32-only: Quest and Frame builds need no rebuild for it.)
- Obsolete test folders the owner may delete: C:\FMtest6_check, C:\FMtest7, C:\FMtest8.

## S9: SteamVR black headset after recenter / grip world move (2026-12-22, ACTIVE)
- OWNER (C:\FMtest9, Steam Frame on SteamVR, FM, 4 starts 11:40-11:43): "a few seconds after the game loads the screen goes black. It seems to
  happen after I recenter my headset and use the grips to move the world up and down". Snapshot: work\pc_tests\fmtest9_black_20261222_1143.
- V (grep): console logs show "OpenXR end_frame failed (XrResult -2)" x5 in 4 runs (the L13 Windows log line).
| # | Hypothesis | Test | Budget | Result | Verdict |
|---|------------|------|--------|--------|---------|
| H1 | a submitted layer goes invalid to SteamVR after recenter/grip move -> xrEndFrame RUNTIME_FAILURE; rivals: not tied to recenter/grip; our reaction to the failure makes it black | investigator: snapshot logs + psx_openxr.c / fm_vr.c | 40 tool calls | one projection layer only, runtime poses (psx_openxr.c:1557-1569), grip floor never reaches it; 7 grip moves in run 4 without failure; no game RECENTRE line | H1 REFUTED (as stated) |
- OWNER: when black, sound continues and our desktop window keeps showing the game; SteamVR's own mirror not checked. (The game and our
  window keep running: the stop is in the XR submit path, not the emulation.)
- V (investigator, logs): in all 4 runs vrserver.txt "vrlink: CreateSwapTextureSet: 16x16" then Destroy ~0.6 s later (11:41:06.2, 11:42:00.6,
  11:42:52.4, 11:43:33.3); within ~1 s PERF goes from valid gpu ms to "gpu -1.00" for the rest of the run; each end_frame failure window
  contains that time. Same 16x16 event in another app on this PC at 11:40:04 (~1.6 s before it quit). After -2, check() only prints; loop
  keeps going ("xr 120 fps"), no reset (not SESSION_LOST). No TDR in the Windows log. Session-state logging is Linux-only (psx_openxr.c:871).
- U (guess): after the SteamVR-side event our GL work stops reaching the runtime (timer queries never complete; other context current or interop).
- U: the 16x16 event = the owner's recenter (SteamVR's own; dashboard?). NEXT: owner run, SteamVR recenter only, no grips; say how they recenter.
- Investigator addendum: Windows headset image is drawn on thread "openxr_scene" with a second shared GL context (gpu_gl_renderer.c:9313-9324),
  made current once at thread start (:9250), never again; psx_openxr.c does not touch the context around xrEndFrame. gpu -1 = that thread's
  timer queries never complete (fm_vr.c:3524-3553, 3624). GUESS (U): after SteamVR's event + failed xrEndFrame, the scene thread's context is no
  longer current (or an image stays locked) -> frames drawn nowhere. NEXT: diagnostic switch (off by default, Windows): wglGetCurrentContext
  vs the scene context around xrEndFrame, glGetError on failure, session state + REFERENCE_SPACE_CHANGE_PENDING; then a recenter-only run.
- OWNER (recenter-only run, C:\FMtest9): "It didn't go black this time until I stepped out of my playspace and tried to recenter ... If I step out
  of my playspace the camera is enabled and then I recenter and it either is black or goes black a second later". Moving around in the first
  tests too. So: recenter alone (inside the playspace) is fine; trigger = outside the boundary (SteamVR passthrough camera on) + recenter.
  Grips cleared (V, owner + logs). U: 16x16 swap texture = SteamVR passthrough/boundary overlay. NEXT: same sequence on the XRDIAG build (C:\FMtest10).
- F48 BUILT (diagnostic, UNCOMMITTED, not for lock-in as is): FM573_XR_DIAG=1 (Windows only; off = no output change). psx_openxr.c +105/-6
  (diag block; check() -> xd_fail; events() logs session state / ReferenceSpaceChangePending / other events; XD_CTX after wait/begin/acquire/
  wait image/release/end; 1 s line "XRDIAG 1s: frames submitted end_frame_failures timer_results_last_s ctx_ok"); NOTE: small refactor outside
  _WIN32 in check() call sites (same behaviour); psx_openxr.h +3, gpu_gl_renderer.c +3 (scene thread start hook), fm_vr.c +6 (timer result note).
  Fork CLAUDE.md "no printf debugging": overridden for this temporary switch; decide at lock-in whether to keep, trim or drop it.
  Builder checks (flat, bad runtime): switch off 0 XRDIAG lines; on: scene-thread + failure lines. C:\FMtest10 (launcher.ini from FMtest9):
  FM 139ee15b423438425510a83fa313cc24, PM2 d1ce123ea5791898461a8850db523a50, launcher a959d13c (unchanged). md5s re-checked by coordinator.
  OWNER RUN NEXT: FMtest10 with FM573_XR_DIAG=1: step out of the playspace (passthrough on), recenter, until black.
- OWNER (XRDIAG run, C:\FMtest10, FM 11:55:26): playspace + recenter tried several times, NO black. Then "the combo pop out option was on but
  it wasn't working. I tried changing it and nothing happened. then I pressed the button to change the depth and it went black".
  Snapshot work\pc_tests\fmtest10_diag_20261222_1158. XRDIAG: session reached FOCUSED; ReferenceSpaceChangePending (types 2,3, poseValid=0)
  at 27.0, 45.1, 65.2, 74.2 s (= the recenters, no black then). The boundary+recenter trigger is now U.
| H2 | the combo pop-out option / its depth change breaks our scene-thread GL/XR path; rival: SteamVR event coincided again | investigator: XRDIAG run vs play log menu events + fm_vr.c | 40 tool calls | failure at XRDIAG 151031 ms (frame 18034) logged before the depth press handling; same SteamVR 16x16 event at that moment; earlier blacks had no menu events | H2 REFUTED (as cause) |
- V (XRDIAG, console_fm_115526.txt:254-297): xrEndFrame failed (-2) with glGetError 0 and current context 0x50000 (want 0x10002); no mismatch
  before that xrEndFrame -> the context changed INSIDE xrEndFrame. Afterwards every XR call runs with the wrong context; 1 s lines: frames rise,
  submitted stuck at 18033, timer results 0, ctx_ok=NO; frames go out with 0 layers (psx_openxr.c:1646, 1663) = the black. vrserver.txt:3206
  "CreateSwapTextureSet: 16x16" at 11:57:58.333 = the failure time (clock offset 231-237 ms XRDIAG vs play log, from dashboard events).
- U: 0x50000 is SteamVR's context; copy() fails silently in the wrong context; what SteamVR's 16x16 texture set is (16 such lines in fmtest9).
- Combo pop-out: started at 2 (move); owner's press -> 0 (off) at play 140.252; drawn only when game sprites match fm_vr.c:3998-3999; no log shows
  a match. Owner to confirm whether a combo count was on screen. (Separate from the black.)
- PROPOSED FIX (investigator; rests on U): after xrEndFrame, if wglGetCurrentContext() != scene context, wglMakeCurrent(scene dc, rc) + log once.
  Shared OpenXR shell change resting on a U -> SKEPTIC checkpoint before building.
- SKEPTIC (checkpoint before the shared-shell fix): context change INSIDE xrEndFrame holds (V); no SESSION_LOST; scene context made current once;
  Windows has no fence (psx_openxr.c:1549-1607 Linux-only). DOWNGRADED to U: "0 layers = the black" (copy() failure not logged; owner's view
  not described); "16x16 = trigger" (same create/destroy in other apps at start/quit = likely a CONSEQUENCE of empty frames; clock offset hand-
  fitted); H2 "refuted" -> "not shown; timing suspicious" (depth press 1 frame after the failure); glGetError 0 meaningless (foreign context);
  recenter mapping of ReferenceSpaceChangePending; grips "not needed" rather than ruled out. Untested: Windows has no fence before release
  (vrcompositor AcquireSync WAIT_TIMEOUT 11:56:11/20/35). Stop chasing the trigger; switch to recovery.
  FOLLOWED: F49 builder: FM573_XR_CTX_RESTORE=1 (restore scene context after each XR call, log once) + logs (binding hGLRC, main-thread context,
  copy() failures and 0-layer frames per second, XrResult of the next 120 xrEndFrame after a failure) + induced fault FM573_XR_CTX_FAULT=<s>
  (make NULL current once on the scene thread) to prove the restore takes effect. Owner question on the run: pure black, SteamVR grid/void, or frozen?
  Outcomes: restore + submitted climbs = fixed; restore but -2 continues = rebuild swapchains (s_reset_pending); switched every frame = trigger (fence first).
- F49 BUILT (UNCOMMITTED, on top of F48 XRDIAG): FM573_XR_CTX_RESTORE=1 (xd_ctx after every XR call on the scene thread -> wglMakeCurrent(scene),
  log "ctx restored after <call> (was %p)"; works without DIAG); FM573_XR_CTX_FAULT=<s> (wglMakeCurrent(NULL,NULL) once before xrEndFrame);
  DIAG adds: session binding hGLRC/hDC + creating thread (session created on the RENDER thread, i.e. bound to the flat window's context -> lets
  us identify 0x50000), "1s+" line (copy failures + why, zero-layer frames split), 120 xrEndFrame results after a failure. gpu_gl_renderer.c
  two shared lines rewritten (same behaviour when DIAG off). Builder: flat run switches off = 0 XRDIAG lines; restore/fault untested (no headset).
  C:\FMtest11: FM f5cf0037c18683224f70cdfd68858f26, PM2 a78ccaf3f99ad2ea788bb8e4778f5533, launcher a959d13c (unchanged); launcher.ini from FMtest10.
  OWNER RUN A NEXT (induced fault at 30 s, proves the restore takes effect), then RUN B (natural, until black).
- F50 RUN A RESULT (owner + investigator, FM, PC SteamVR/Frame 120 Hz, F49 in C:\FMtest11, restore=on, fault=30s; evidence
  work\pc_tests\fmtest11_runA_20261222_1335). Owner: played normally, no visible glitch. V: the restore path takes effect: at t=30391ms the
  induced fault cleared the context; "ctx restored after xrEndFrame (was 0)" followed; submitted kept rising +119/120 per s to the end
  (t=62313ms), ctx_ok=yes, zero-layer 0, copy failures 0, end_frame_failures 0; compositor pid stats 7401 presents 0 dropped; normal exit code 0.
  V: the session binding = the scene thread's own context (hGLRC 0x10002, session created on thread 26688 = the scene thread), so the
  foreign 0x50000 seen in S9 is NOT our session context (correction to F49's "created on the render thread" note; what 0x50000 is stays U).
  NOT shown: recovery from the ORIGINAL fault. With NULL current, SteamVR's xrEndFrame returned success. The -2 + foreign context
  did not happen in this run, and SteamVR switched no context on its own (restores=1, only the induced one).
  Side note (U): vrcompositor "WaitForAcquire timed out" ~118/s from 13:35:43, 3 s BEFORE our app connected -> probably not ours.
  NEXT: owner run B (restore on, no fault, play normally and move around as before, until black or ~10 min).
- F51 RUN B RESULT (owner + investigator, PC SteamVR/Frame, F49 C:\FMtest11, restore=on, no fault; FM 13:38:54-13:43:23 then PM2 via the
  pause-menu game switch to 13:44:39; evidence work\pc_tests\fmtest11_runB_20261222). Owner: no blackouts. V: the ORIGINAL fault happened
  3 times (FM t=107.9s; PM2 t=5.7s and 21.8s): "end_frame failed (-2) ... cur ctx=0x50000 (want 0x10002)", each followed by
  "ctx restored after xrEndFrame (was 0x50000)"; the next 120 xrEndFrame returned 0; submitted kept rising at full rate, ctx_ok=yes, no
  zero-layer frames, no copy failures (FM: 269 1s lines, compositor 32100 presents 0 dropped). => the restore RECOVERS the S9 black (V for
  these 3 cases). Ruled out as triggers in this run: no 16x16 texture set and no reference-space change at the 3 failure times.
  Still U: what 0x50000 is and why SteamVR switches it (rate ~3 per 6 min). PM2 end: SYNCHRONIZED at 67.3s, zero-layer frames, "XR LOST",
  vrserver standby 13:44:38 -> looks like the owner took the headset off/standby (ask). Also V (side): the PC pause-menu game switch FM->PM2
  from the launcher worked (open-list item).
  DECISION PENDING: make the restore the default on Windows (shared OpenXR shell) -> SKEPTIC checkpoint first.
- NEW ISSUE P1 (owner, FM run B): after changing "the screen settings" the combo/good markers went back onto the game screen and the pop-out
  setting had no effect until death + new match. Owner: not release-blocking; doesn't remember it from before. Investigator running.
- P1 VERDICT (investigator, FM run B play log + code): H "screen change breaks the sprite matching" REFUTED. V: SCREEN only sets
  s_screen_mode/s_cab_on (fm_vr.c:3759-3763, 4655-4657) and placement (4144-4145); hiding is decided on the emulation thread by page/texel
  rect/palette rules (gpu.c:8062-8113), with no renderer state; rules are re-sent on every toggle (fm_vr.c:4379, 4676-4678), no "POP rules refused".
  V: not a regression (rules unchanged since 7e6939c, gpu.c sprite code since fork b64e6a07); S9 run (depth 0, no screen change) already
  showed "on but not working". GUESS (U): in some matches/stages the game puts the HUD textures elsewhere in VRAM (census 2026-11-21 had
  no boss stages: GOOD!/COMBO page (384,0), digit palette (448,239)) so all rules miss for that match; the screen change was a coincidence.
  Side (U): with depth on, a full budget (1024 draws / 1M texels) would also put markers back.
  Next cheapest test: switch-gated per-match log of the draw at OT rank 1013 (page/rect/palette), or a census run through the failing stage.
  Fix idea once proven: match GOOD! by palette (480,235). Owner: not release-blocking. Ask which stage/enemy it was.
- P1 owner (2026-12-22): it happened on a stage they've played many times (not a rare/boss stage) -> the "census missed this stage" part of
  the guess is WEAKER; "textures land elsewhere in some matches" is still possible (per-match placement, not per-stage). Still U; needs the
  switch-gated rank-1013 log. Not release-blocking.
- SKEPTIC (checkpoint before restore-by-default): SUPPORTED for all Windows runtimes with an off switch FM573_XR_CTX_RESTORE=0.
  V: A1 failure inside xrEndFrame; A2 recovery 3/3 (one lost frame each). A3 "no restore -> lasting black" V only ACROSS builds (5/5 black
  fmtest9/10, 0/3 with restore); same-build switch-off not shown. A4 (0 layers = what owner sees) still U. WRONG LOG TEXT: the binding line
  says the flat window's/render thread's context, but it was captured on the scene thread; the promised main-thread context line is missing.
  New U (do NOT chase): 2 of 5 timed failures fall on a pause-menu press (fmtest10 depth; run B FM 108 s "MENU SCREEN: PROJECTOR"); PM2's
  2 had none, so not sufficient. Drop 16x16 as a trigger (consequence). Stop investigating 0x50000 and the trigger. Shared lines also compile
  on Android/Linux (check() sites, 2 gpu_gl_renderer.c lines): bench-compile both before lock-in. Keep XRDIAG behind its switch; drop the
  120-results dump; keep FM573_XR_CTX_FAULT as the regression test; rename the restore log (no XRDIAG prefix), always on, rate-limited.
  P1 cross-check: did the pop-out stop at 108 s (context event) or at the earlier screen change? (P1 investigator's toggles were 189-254 s, so
  probably independent; U.)
  FOLLOWED: F52 builder (default-on restore + above), then owner PM2 x2 on Frame/SteamVR with DIAG: run 1 RESTORE=0 (expect -2, ctx_ok=NO,
  black; ask what black looks like), run 2 default (expect restore line, no black). If run 1 doesn't go black after -2: stop and re-examine.
- F52 BUILT (UNCOMMITTED, no vN bump, no APK): restore default ON on Windows (all runtimes), FM573_XR_CTX_RESTORE=0 = off; start-up line
  "OpenXR context restore ON/OFF"; restore log "psxrecomp: OpenXR context restored after <call> (was %p)" always on, rate-limited; binding
  text fixed (measured values only); 120-results dump removed; XRDIAG still behind its switch; CTX_FAULT kept. Fork diff 3 files +206/-10.
  Compile: Windows FM/PM2 OK; Android -fsyntax-only (NDK 27.3) 0 errors on psx_openxr.c + gpu_gl_renderer.c (not a full build);
  Linux NOT fully checked (no X11 headers on the PC). Flat checks: ON line by default, OFF line with =0.
  C:\FMtest12 (staged from build outputs): FM ad4839d5f2537a8bd6ed4b49c0ea3a2f, PM2 cce24ad9bdecdcd68b725d7f24ba238a, launcher a959d13c
  (unchanged); launcher.ini from FMtest11; user\ fresh. NEXT: owner PM2 run 1 (RESTORE=0) then run 2 (default).
- P1 owner (2026-12-22, Quest standalone, release v0.39): the combo and miss pop-outs don't take effect when changed MID-MATCH (reproducible,
  not a one-off); owner is almost certain they used to work mid-match. CONTRADICTS the P1 investigator's "not a regression / screen change
  coincidence / textures moved" reading -> new candidate H-P1b (U): a toggle mid-match doesn't apply until the next match (state latched at
  match start, or rules not re-applied), possibly a regression somewhere other than the files the investigator checked.
  SKEPTIC checkpoint (owner vs reading contradiction) before the next investigator.
- P1 Quest evidence pulled: work\quest\p1_popout_release039_20261222\logcat_game.txt + logcat_all.txt (release v0.39, run pid 18539,
  13:50:32-13:54:27). Pop-out toggle lines: GOOD 1/2/0 at 13:51:36-38 (before the safety pages = before a match), GOOD 1,2 + COMBO 1,2 at
  13:52:22-24, COMBO 2 13:53:59, GOOD 1,2 13:54:00, COMBO 0/1/2 13:54:18-22. The owner's MARK goes to the play log only
  (fm_vr.c:4845 log_line), which is private storage on the non-debuggable release build -> NOT retrievable; logcat has no MARK.
  No game-state (match start/end) lines in logcat to place the toggles in a match.
- SKEPTIC (P1 checkpoint): both "not a regression / textures moved / coincidence" and H-P1b "latched at match start" are UNOBSERVED; the
  toggle path has no per-match state (V code: rules re-sent fm_vr.c:4379/4676-4678, applied at next vblank gpu.c:7951-7957/4594; menu holds
  emulation so rules apply on resume). "Not a regression" DOWNGRADED to U (only the rule table + sl_* block checked; no old build run).
  Correction: in run B DEPTH was ON 62.4-187.9 s, covering the screen changes and the P1 onset.
  Untested candidates: (a) depth/GENERAL rule fills the capture budget (1024 draws / 1M texels, gpu.c:8089-8090) so late HUD draws stay on
  the picture; (b) pause-menu vs POP-plate path; (c) frozen picture while the menu is open = "doesn't work" judged too early; (d) misdescription
  (markers on screen vs no card in room - combo placed at -0.5*screen depth fm_vr.c:4143-4145 - vs not coming back on OFF); (e) HUD drawn
  differently at some points. Pattern repeat: code-reading verdicts without an observable. Budget for P1: one owner question set + one
  2-min Quest test (depth off vs on), then at most one switch-gated FM573_POP_DIAG build and one run; else park as known issue.
  FOLLOWED: owner question set + Quest test.
- PROGRESS CHECK (6 reports: run A, run B, P1, skeptic restore, F52 builder, skeptic P1): NEW V: the restore recovers SteamVR's -2/foreign
  context fault (3/3), restore path proven; default-on build F52 staged. RULED OUT: 16x16 and recenter as triggers; screen setting reaching the
  sprite matcher. DIRECTION: S9 -> finish with F52 PM2 runs 1/2 then lock; P1 -> owner questions, capped budget, not release-blocking.
- P1 owner answers (2026-12-22, Quest v0.39 release): toggle made with the POP plate (not the pause menu) -> (b)/(c) frozen-menu ruled out.
  Failing case: 13:52:22 mid-round GOOD 1->2 and COMBO 1->2 (GOOD had been set 0 at 13:51:38 before the match) = OFF->MOVE mid-round.
  Symptom (d-i): markers stayed ON THE GAME SCREEN as if the option were off (hiding fails). Recovers at the NEXT ROUND (not only new game).
  13:54 toggles were between matches and worked. Depth layers state on Quest: not logged, ask. Candidate: something per ROUND (U).
- P1 owner: depth layers were OFF on the Quest during the failing 13:52 round -> candidate (a) capture budget from the depth/GENERAL rule
  RULED OUT for this case.
- P1 VERDICT 2 (investigator, code + git): INCONCLUSIVE. No per-round latch: pop_rules_apply (fm_vr.c:3985-4014) builds from s_pop_* only,
  fixed pages/palettes, no game state; s_applied latch first frame only; no 0x80180A2C gating any more; rules taken every vblank
  (gpu.c:7888-7965, interrupts.c:513 unconditional); every GP0 path -> gp0_execute_command -> sl_draw (gpu.c:8116-8168); hide+capture together
  (8113), so "on screen" = "no 3D card" too. Not a regression in this code (b64e6a07 / 7e6939c 2026-11-22, unchanged). Census: HUD page
  (384,0), combo palette (448,239), no bank switching seen (2 fights). Surprise: logcat COMBO 2 at 13:52:24 then COMBO 2 at 13:53:59 with no
  0 between from the plate -> COMBO changed by a path that doesn't print (pause menu 4676-4677 doesn't print) (U what).
  Unchecked: Quest v0.39 built from this source; HUD location same in every round.
  NEXT (within skeptic's cap): ONE switch-gated FM573_POP_DIAG=1 build (gpu.c sl_draw, off = no change): 1/s sl_nrules + per textured draw
  with GOOD palette (480,235) / combo palette (448,239): page, palette, u/v, matched y/n; plus a print on the pause-menu pop change. PC run,
  one failing mid-round toggle. Then park P1 if not localised.
- P1 owner: (1) in failing rounds the markers were ALWAYS on the game screen and NEVER as room cards (consistent with "rules not matching
  those draws" or "rules not in effect"; hide+capture are one step). (2) the unlogged COMBO change was the owner using the pause menu once
  mid-round to check; changing it there didn't help either -> both paths fail mid-round. Explains the 13:53:59 "COMBO 2" surprise (V).
- F53 BUILT (UNCOMMITTED, on top of F52): FM573_POP_DIAG=1 (gpu.c +81, off = one cached int test, no output): "POPDIAG 1s:" nrules/epoch/
  draws_tex/hidden/captured/budget_drops/sl_used/rule_hits + GOODpal(480,235)/COMBOpal(448,239) count/matched, "GOOD/COMBO seen:" page/clut/uv,
  "POPDIAG rules taken" with the rule list. fm_vr.c: the pause-menu pop/depth changes now print "(menu)". Flat check: 0 lines off; on = 1/s
  with nrules=0 (rules exist only in VR; sl_draw runs only when rules exist - note for P1). C:\FMtest13: FM cd4fe369511a2d1b3af8d57d88ea6e48,
  PM2 7777951273d31036306385e95af46c73, launcher a959d13c. NEXT: owner PC VR FM run: pop-outs OFF before the match, ON mid-round via plate.
- P1 OWNER FINDING (2026-12-22, FMtest13 runs 14:07-14:14 with POPDIAG): the toggles DO work mid-match in normal play; the failing case was
  the TUTORIAL, which the owner believes may never have worked. => P1 = "pop-out rules don't match the tutorial's marker draws" (U until
  the POPDIAG log is read). Earlier "used to work mid-match" was about real matches. Owner wants the tutorial fixed, then ship.
  Evidence: work\pc_tests\fmtest13_popdiag_20261222_1407 (3 FM runs).
- P1 VERDICT 3 (investigator, FMtest13 POPDIAG): run 140723 is PROBABLY the tutorial (~80%: lamp-paced single pads, then pairs, then a
  six-pad string; draws_tex ~950-1700/s vs 2800-4200 in real fights). V: there, with rules on (epoch 7, GOOD 2/COMBO 2), ~30 hits and 3 misses
  gave rule_hits=[0,0,0] GOODpal=0/0 COMBOpal=0/0 -> the tutorial's markers are drawn outside page (384,0) uv(96-255,176-255) and use
  neither palette. Real fights matched normally (hidden=captured; MISS uv(176,216) caught). Side: real-fight combo digits also on pages
  (320,0) and (448,0) (caught by rule 1, any page). NEXT: census through the tutorial with the 2026-11-21 port_dbg build
  (play_vr_census_tutorial.bat, F:\FightingMania, 240 shots 1/s -> repo\logs\census_tutorial, SteamVR runtime set) -> GOOD! sprite's
  page/palette/uv/OT in the tutorial.
- P1 census attempt (owner, 2026-12-22 ~14:30 and 14:37, play_vr_census_tutorial.bat, port_dbg 2026-11-21, SteamVR, 1 shot/s): owner:
  "the census is making it unplayable, the VR crashes". Run 1 left 57 shots (14:29:59-14:31:05) in repo\logs\census_tutorial; run 2 log
  shows XR hitches ~217+301 ms. The 1 shot/s debug-server census stalls the frame loop too much for VR (U: exact crash). Old build also lacks
  the F52 restore. Don't repeat at 1/s.
- P1 VERDICT 4 (investigator): the 57 census shots never reached the tutorial (attract mode only, frame <= 4135). Real-fight census decoded:
  GOOD! op 0x2C page (384,0) clut (480,235) uv(96,216) 80x40 rank 1013; combo digits clut (448,239) 24x40 rank 1013 on pages (448,0)/(320,0)/
  (384,0); COMBO label page (384,0) clut (448,212) uv(32,240) 48x16 rank 1011; all rank>=1000 draws from ra 0x8011D684. NEXT: FLAT census
  through the tutorial (play_flat_census_tutorial.bat, 300 shots 1/s -> repo\logs\census_tutorial_flat; stalls harmless flat). Fallback if
  flat impossible: POPDIAG "new key" lines (hash of page/clut/uv/WxH/rank, first sighting, cap 2000) in VR.
- P1 VERDICT 5 (investigator, flat tutorial census logs\census_tutorial_flat, 115 shots; play section = shots 098-115 only): BAD! (uv 176,176)
  and MISS (uv 176,216) in the tutorial are drawn EXACTLY like real fights (page 384,0, clut 480,235, 80x40, rank 1013, ra 0x8011D684), and
  rule 0 (fm_vr.c:3994) matches all 10 of them; no false matches against all three censuses (look-alikes: TIME digits clut 448,244 rank 1020;
  life numerals u<96). GOOD! and combo: none captured in the tutorial. CONTRADICTION: the VR log 140723 (rules loaded) shows GOODpal 0/0 and
  rule_hits 0 for 130 s = NO judgement markers drawn at all in that log, although the earlier investigator counted ~30 "HIT taken by the game"
  there and called it the tutorial (~80%). So either 140723 never reached the tutorial's play section, or VR draws differently (U).
  Owner's "tutorial markers stay on screen" vs "tutorial draws match the rule" = owner/log contradiction -> SKEPTIC checkpoint.
  P1 has also exceeded the skeptic's budget cap (owner chose to fix the tutorial before shipping).
- SKEPTIC (P1 contradiction): VERDICT 5 WAS WRONG - shots 098-115 of census_tutorial_flat are a real timed fight vs ZEED (title card 096,
  GO! 100, TIME 96->83), NOT the tutorial. The tutorial ("Initiation" with the old monk) is before shot 094 ("Initiation complete!"); its
  judgement feedback is a different set of big centre sprites: LATE (070, 090), EARLY with a big X (088), X/LOTE (086); e.g. shot_090 op 0x2C
  rank 1020 page (64,256) clut (496,249) (one draw hand-decoded; which sprite is which U). No GOOD!/BAD!/combo HUD in the tutorial seen.
  => no contradiction: owner right, the rules (page 384,0 / clut 480,235 / 448,239) never covered the tutorial's coaching signs = MISSING
  FEATURE, not a regression. V: POPDIAG tool + mid-fight toggle work in real fights (141045: hidden=captured, GOODpal 31/31, COMBOpal 64/64
  right after the switch to move at 42.5 s). 140723 = tutorial PROBABLE (no screenshot). PC run B (133855, 207-210 s) was a REAL fight with
  depth ON 62-188 s: unexplained, capture-budget (a) still U there; don't chase unless it recurs.
  PROCESS LESSON (3rd wrong-scope on P1): a verdict about a census window must quote the screenshot it looked at.
  Skeptic recommends: ask the owner whether the big LATE/EARLY/X signs are what they want popped out; lean: park as known limitation and ship
  (new rule at rank 1020 risks false matches with TIME digits on ship day; the "success" sign not in the flat census).
- P1 DECISION (owner, 2026-12-22): SHIP AS IS. The tutorial's (Initiation) coaching signs stay on the game screen = known limitation (README /
  release notes). Real-fight pop-outs work mid-match (V). P1 CLOSED as a fault hunt. F53 POPDIAG kept behind its switch (off = no change);
  the "(menu)" pop-out prints kept.
  REMAINING BEFORE SHIP: S9 same-build check (skeptic): PM2 on Frame/SteamVR with DIAG, run 1 FM573_XR_CTX_RESTORE=0 (expect -2 then black,
  owner describes the black), run 2 default (expect restore, no black). Use C:\FMtest13 (F52+F53 = the ship code). Then lock-in, Quest
  APK v0.40 (shared code changed), Linux compile still unchecked.
- F54 S9 SAME-BUILD CHECK (owner, FMtest13, FM not PM2; evidence work\pc_tests\fmtest13_s9check_20261222; investigator): run 1 restore OFF
  (V: start-up line OFF): the fault did NOT occur (0 failures, submitted to 22049, normal exit) -> no same-build black shown (not a refutation).
  Run 2 default ON: 2 failures (my "4" was a grep miscount: 2 lines per failure). Failure 1 mid-play t=20.9 s: -2, cur 0x50000, restored,
  one frame lost, then ~120/s, ctx_ok=yes, no empty frames. Failure 2 at t=142.3 s during the exit (after SYNCHRONIZED), restored.
  restore_failures=0, nothing suppressed, no failure with our own context current. Totals with restore: 4 mid-play faults recovered
  (run B 3 + this 1); without restore: 5/5 black (fmtest9/10, across builds). S9: FIX ACCEPTED for ship (same-build off-black not seen;
  owner's black description never obtained). Close S9 at lock-in.
- F55 QUEST/FRAME v0.40 BUILT (UNCOMMITTED version bump: make_manifest.py 40/"0.40", MameFolderActivity log): libs rebuilt on the PC (NDK
  27.3, work\quest033\qb_fm/qb_pm2, staging work\quest040; RETCOMM_TOOLCHAIN_DIR + retcomm PATH must be unset for the Android build shell).
  Dev work\quest\FightingManiaVR-v0.40.apk ec5d8174ec4765e9500a30d779c68b03; release FightingManiaVR-release-v0.40.apk
  0c5231de7a34a5d2511d9aec77e60431 (same signer certs as v0.39). Android: 0 errors, no warnings in psx_openxr.c/gpu_gl_renderer.c/gpu.c/
  fm_vr.c. Linux/Frame (WSL build_vr.sh): OK, no warnings in those files; work\frame\out\FightingManiaVR_vr 92291cb2... (old kept as .pre040),
  not run on the Frame. NEXT: install release v0.40 over v0.39 on the Quest (update, data kept) for a smoke test, then lock in.
- F55 INSTALLED: release v0.40 installed over v0.39 on the Quest (adb install -r, Success; versionCode 40 / 0.40). logcat cleared for the smoke test.
- F55 SMOKE (owner, Quest release v0.40): both games start and play normally in VR. Logs work\quest\smoke_release040_20261222. READY TO LOCK IN (awaiting owner's word).

## SESSION END 2026-12-22 (afternoon) - lock-in of v0.40
- CLOSED S9 (SteamVR black headset): cause V = SteamVR xrEndFrame -2 leaving a foreign GL context (0x50000) current on the scene thread;
  fix = context restore after XR calls, ON by default on Windows (FM573_XR_CTX_RESTORE=0 = off). 4/4 mid-play faults recovered with it,
  5/5 black without it (across builds). Never seen: same-build black with the switch off; the owner's description of the black. Trigger
  and the identity of 0x50000 stay U (deliberately not chased). XRDIAG (FM573_XR_DIAG) and FM573_XR_CTX_FAULT kept behind switches; the
  fork's "no printf debugging" rule is overridden for these switch-gated diagnostics (decision recorded here).
- CLOSED P1 as a fault: real-fight pop-outs work mid-match (V, 141045 POPDIAG). The tutorial (Initiation) coaching signs (LATE/EARLY/X) were
  never covered = known limitation, shipped as is (owner). PC run B (133855, real fight, depth ON) unexplained; reopen only if it recurs.
  FM573_POP_DIAG kept behind its switch; pause-menu pop-out changes now logged.
- V (side): PC pause-menu game switch FM->PM2 from the launcher works.
- Shipped: v0.40 (Quest dev ec5d8174..., release 0c5231de..., installed on the headset and smoke-tested; Frame binary built, not run).
- PROGRESS CHECK: newly known: S9 mechanism and recovery; P1 = tutorial sprites, not a regression. Ruled out: recenter/grips/16x16 as
  triggers, screen-setting -> matcher, capture budget for the Quest case. Direction: S9 and P1 done; next = open list below.
- OPEN LIST: (1) C:\FMtest9-style launcher checks (settings kept across restart, Reset VR options); (2) owner's next launcher/builder wishes;
  (3) Steam Frame README steps end to end + run the v0.40 Frame binary; (4) Quest files/aside_* folders (delete only with owner OK);
  (5) optional: tutorial coaching-sign pop-out (decode census shots ~050-093, false-match check vs TIME digits at rank 1020);
  (6) README known-limitations line for the tutorial signs (if not done at release).
- CLEAN-UP 2026-12-22 (owner-approved, sent to the Recycle Bin, ~10 GB): tools\mame\snap\iocheck.avi, Ghidra zip, work\tmp, work\quest033r/034/034r/035/036/037/038, old APKs (kept v0.39 + v0.40 dev/release), work\quest test1-7/bench/backup_user_*/user_backup, work\quest\backup_dev038 (dev data backup; older handoff entries still name it), old Frame builds f5-f21 + frame_probe*, repo psx_freeze_* dumps. Kept: quest033 (build dirs), quest039/040, keys, release_v0.40, evidence folders. C:\FMtest6-12 not touched. (Uncommitted.)
- 2026-12-22 late: owner made the game repo PUBLIC (fork psxrecomp573 also public). Checked: no keys/secrets/game files in either repo's tree or history; fork history holds upstream psxrecomp's generated/SCPH1001_full.c (recompiled PS1 BIOS, added by the upstream author 2026-04-12, removed upstream 2026-10-07; not in HEAD). Only a history rewrite would remove it: owner's call, not done.

## S10: LIGHTER ON LOW-END QUEST (owner 2026-12-31, ACTIVE; owner away 8 h from ~02:20)
Report from a player: the game runs poorly on a Quest 2. Which game, room and refresh rate: not known (asked the owner).
Owner wants: (1) a plain room with one light, (2) a black void room, (3) graphics settings lower than today's defaults, (4) more
optimisation; focus on Quest standalone, carry over to PC/Frame where it fits. Why first: owner's choice.
- V: no Quest attached to the PC at the start (adb devices empty), so nothing can be measured on a headset until one is.
- U: where a Quest 2's frame time goes (GPU pixels, triangles, or the game's CPU thread). No Quest 2 log exists in this project so far.
- RULES: every change gets a setting or switch; no commit, no release; today's defaults on Quest 3 / PC / Frame stay as they are.
| # | Question | Budget | Verdict |
|---|----------|--------|---------|
| L1 | what does each scene part and setting cost in our own logs/code, and what lower setting is missing? | read only, 45 calls | running |
| L2 | what is slow on a Quest 2 compared with a Quest 3, and which OpenXR/GLES/CPU levers do we not use yet? | read + web, 45 calls | running |
- L2 REPORT (investigator, read only + web). Player's bottleneck: INCONCLUSIVE (no Quest 2 log). R = psxrecomp gpu_gl_renderer.c,
  X = psx_openxr.c, V = port/fm_vr.c, A = port/android/FightingManiaActivity.java.
  V (code + logcat): the hidden flat window is full size on Quest 3 (4128x2208, no setFixedSize). Per game frame: picture drawn into it
  (R:10505-10520), letterbox copy for VR (R:9079), whole window copied to a hold texture (R:1351 at R:10522). U: its cost (never
  measured; ~22 Mpixel is arithmetic). U: window size on a Quest 2.
  V (code): dynamic resolution learns the display period from recent intervals (V:2231, 2245). CALCULATED, not seen: at a steady 36 fps
  on 72 Hz the period drifts, misses stop counting after ~7 s and the image GROWS. LATE uses the median (V:3569), reads 0 at a steady
  half rate too. Use "xr fps", not LATE.
  V: no MSAA; two passes, no multiview; foveation level 3 on; no frustum cull (V:1866-1880); ~177k triangles per eye; draw calls not counted.
  V: release players cannot use env switches or fetch the play log: every lever for them needs a MENU entry.
  U: game CPU on Quest 2 ~1.05-1.3x real time (Quest 3 benchmark / 33%): borderline.
  Not chosen now: dual-core mode, LTO/PGO, multiview, AppSW (build-time or high risk, need a headset to judge).
| L3 | PLAN UNDER REVIEW (skeptic): (a) small fixed window on Quest, (b) skip the hold copy when nothing reads it, (c) dynres period from the
known refresh rate + lower optional floor, (d) frustum cull of chunks + draw-call count; each with an off switch, unmeasured until a headset is attached | review | running |
- L1 REPORT (investigator, read only). V (file headers): the 6 pads are ~156k of ~177k triangles per eye (shell 24,278 x6, LED 860 x12);
  see-through pads draw them twice. So plain/void rooms remove few triangles; the den was ~1 ms on a Quest 3 in the v0.27 profile.
  V (code): speed settings a player cannot reach today: eye scale, dynres floor, foveation, game resolution, pad detail, preset.
  Independent second reading agrees on the dynres period fault (still CALCULATED, not seen). V: PERF gpu under-reports (4.48 vs VrApi App
  6-9 ms, same run): judge a Quest by VrApi App. tools/vr_preview.c does not link today (6 stubs missing).
  Room sites assuming two styles listed in the report: fm_vr.c 1268 1354 1393 1622 1955 1982 2314 2444 2450 4602 4679 4976.
  ADDED TO THE PLAN: (e) low-detail pad shell as a setting, (f) pads/gloves on the lean shader, (g) menu settings + LOW preset.
- Base copies of the files before S10: work\lowend\base (nothing committed; each stage saved as a patch in work\lowend).
| L4 | builder: repair tools/vr_preview.c, per-part triangle/draw counts, offline dynres simulation | 40 calls | running |
| L5 | builder: low-detail pad shell mesh, files and pictures only | 40 calls | running |
- L3 SKEPTIC (followed): (a) small window GO with conditions: only when FM573_VR=1, override createSDLSurface, exactly 1280x960 first, log
  the drawable size; the window size sets the VR picture's resolution (visual risk). (b) hold copy: the pause menu DOES read it, but only
  into the hidden window; gate in hold_capture_drawable, Android + XR scene thread only, never fall back to present_blank. (c) period fix GO,
  0.5 s grace after a rate change; lower floor only as a menu choice. (d) counter GO; cull GO last, chunk loop only, per eye.
  NEW (e2): screen-light readback stall. V: correlation in work\quest\play_quest.txt 291-313 (scr 0.5 -> 5.8-8.1 ms, fps 90 -> 86, gpu
  flat). U: cause (wait on GPU work). Fix: ring of 3-4 buffers with a zero-timeout fence, keep old light values if not ready.
  STILL U: that a Quest 2 is short of GPU at all; nothing in L3 helps if the game's CPU thread is the limit. No more speculative items.
  DECISION (coordinator): all changes default OFF / today's look; players reach them through a menu preset; the window size is read by the
  activity from the saved settings at the next start.
| L6 | builder: plain + void rooms in fm_vr.c, then readback ring, dynres period, draw counter, cull (switches) | 80 calls | running |
| L7 | builder: small window (activity) + hold-copy gate (gpu_gl_renderer.c), default off | 40 calls | running |
- L4 DONE: tools/vr_preview.c builds and runs in WSL off-screen (command in docs/commands.md; pictures + sims in work\lowend\preview).
  V (desktop GL, per eye, no gloves): DEN 637 draws / 175,243 tris; ARCADE 619 / 165,456; same in every view (no cull).
  V (simulation of the copied logic, not a headset): 27.8 ms from the start at 72 Hz -> today's dynres never leaves 1.00; after 2 s of good
  frames it falls to 0.70 and grows back (0.875 at 30 s). With period = 1/rate: 0.70 and stays. Rate 0 = unchanged.
  NEW: ~1,270 draws per frame over two eyes against Meta's 80-300 guidance (L2). U: what that costs on a Quest 2 (Quest 3 cpu ~2 ms).
- L7 DONE (uncommitted, default off): FightingManiaActivity.java:464 createSDLSurface / :496 savedWindowPx; gpu_gl_renderer.c:1359 hold gate,
  :6737 drawable line, both Android only. Compiles (Java, Windows, Android syntax); Windows/Linux preprocessed output unchanged.
  Patches work\lowend\stage3_*. OWED: headset proof that the drawable shrinks. The menu stage must make settings_save write window_px.
  U: rewind_pause_present could fall back to present_blank if hold_invalidate runs in XR (check whether our menu ever reaches it).
- L5 DONE: tools/make_vr_pads_low.py (Blender) -> work\lowend\pads\vr_pad_shell_low.fmm 4,000 tris (from 24,278), vr_pad_led_low.fmm 430
  (from 860): pads 156k -> ~29k per eye. Bounds within 0.05 mm. Flaws (bench pictures): polygonal outline at 25 cm, slightly lumpy rim
  highlight at arm's length. Not in the game yet. To ship: work\assets_test, stage_release_test.bat:18, push_frame_vr_assets.ps1:10.
- L6 DONE (uncommitted; patches stage1_rooms, stage2_opt in work\lowend). PLAIN and VOID rooms; switches FM573_VR_SCRRING, _DYNPERIOD,
  _CULL (all default 0); draw counter on PERF and the monitor. V (preview, not a headset): DEN and ARCADE identical to the base in 20
  views; cull and ring on/off identical in four rooms. Draws per eye, view 0: DEN 650 -> 368 with cull, PLAIN 580 -> 342, VOID 568 -> 330.
  V: most main-program draws come from splitting small unit boxes (one draw per triangle, 273) and cylinders (158) into light chunks.
  OWED: live room switching and freed memory, menu in VOID, everything on a headset.
| L8 | builder: menu page GRAPHICS + preset, low pads, lamp cap, no-highlight, dynres floor, window_px, small meshes in one draw | 90 calls | running |
| L9 | is the game's CPU thread the likely limit on a Quest 2, and what cuts it cheaply? (investigator, reading + at most 2 short PC runs) | 35 calls | running |
- PROGRESS CHECK (S10, 7 reports): NEW: pads are ~88% of triangles; draws ~650 per eye; dynres fault confirmed in simulation; hidden window
  full size; readback stall correlation. RULED OUT: "a lighter room alone fixes it" (few triangles; ~1 ms on Quest 3). DIRECTION: finish the
  menu + presets, build, then stop adding optimisations until a headset or the player's monitor photo gives numbers.
- L9 REPORT: INCONCLUSIVE for a Quest 2, CPU limit plausible (INFERRED 12-15 of 16.7 ms per game frame). V (PC profile, busy PC, 2 runs):
  the vsync wait loop is fully emulated; idle_skip with store-counter site 0x80135014 (FM) skipped 73% of guest cycles, our code
  1.98 -> 1.74 ms/frame. U: identical timing. PM2 has the same loop at 0x800C1C30, not run. Evidence work\lowend\cpu.
  Parked (owner/headset needed): compile out store tracing (shared fork, guess 3-8%), -mcpu/no stack protector (guess 2-5%), IPO/PGO.
| L10 | is the game's output identical with idle skip on (frames, sound, pads), FM and PM2? Spare PCs; if yes, add it as a default-off switch | 50 calls | running |
- L8 DONE (uncommitted, patch stage4_menu): pause-menu page GRAPHICS (PRESET STANDARD/LOW/LOWEST/CUSTOM, RENDER SCALE, LOWEST SCALE, PAD
  DETAIL, LIGHTING, SPEED FIXES incl. FM573_VR_ONEDRAW, GAME WINDOW, GAME RESOLUTION). V (preview): defaults = base pixel for pixel, DEN
  and ARCADE. Per eye DEN: STANDARD 605 draws / 189k tris, LOW 222 / 47k, LOWEST 221 / 47k; VOID LOW 184 / 45k.
  Flaw: SIMPLE lighting + six lit pads in VOID = fine dark lines on the orange posts (cause U). Nothing measured on a headset.
| L11 | builder: dark lines under SIMPLE lighting; a speed report file that Quest players can copy off; staging lists for the low pad files | 50 calls | running |
| L12 | independent code review of all S10 code from a frozen copy (work\lowend\review\all.diff) | 45 calls | running |
- L12 REVIEW: no crash, GL error or default-look change found (reading only). Fixes sent to L11: PERF line broke analyse_play_log.py; LOW
  preset heavier than STANDARD at 110+ Hz; simple shader failure path; stale cull planes; fence error path; hand-set window_px.
  OPEN, OLDER, owner decides: env overrides (room, CRT, glow) get saved over the player's own choice when any menu line changes.
- L10 VERDICT (spare PCs, lock-step compare at every vblank: RAM, VRAM, SPU, IRQs, pad lamps, cycles; OFF vs OFF = 0 differences):
  V: plain idle skip CHANGES FM (from vblank 2430, one IRQ early/late): do not use PSX_IDLE_SKIP=1. V: audited-only mode with BOTH loop
  sites is identical: FM 0x80135014 + 0x8013505C, 15,000 vblanks (fight with Zeed), 70% of guest cycles skipped; PM2 0x800C1C30 +
  0x800C1C78, 20,500 vblanks (fight with Paloma), 75.5%. Live toggling identical too. Evidence work\lowend\idle.
  U: gain on a Quest, ARM build, VR pacing, how it feels. NOT the shared fork: fits in fm_board.c. NEXT: build it, default off (L13).
- L11 DONE (patch stage5_report_lines): post lines fixed (cause V: a facet's two triangles in different light chunks); SPEED_REPORT.txt in
  the import folder on Quest; low pads staged; six review fixes in; version bumped 41/0.41 (not built yet). OPEN: PLAIN + SIMPLE = black
  floor and ceiling.
| L13 | builder: fix PLAIN + SIMPLE, idle skip in fm_board.c behind SPEED FIXES, then build v0.41 Quest dev+release, PC, Frame; start check on a spare PC | 90 calls | running |
- L13 DONE: PLAIN + SIMPLE fixed; fm_board_idle_skip (fm_board.c:565) behind SPEED FIXES. V (real function, spare PCs): FM 15,000 and PM2
  20,500 vblanks, 0 differences, 70.3% / 75.5% of cycles skipped. BUILDS v0.41 (md5 checked by the coordinator): dev APK ce1703b1..., release APK
  7283460d..., C:\FMtest14 FM dd8774e9..., PM2 b6e6aba5..., Frame 1d791708... (old kept as .v040). V: FM and PM2 start flat on IDPC with default
  settings. NOT run: Quest, Frame, PC VR.
- V: the published v0.40 "Windows.zip" on GitHub is a TAR archive (magic, digest equal to the local file, 133 downloads on 2026-12-31).
  A real zip with identical contents is prepared in work\release_v0.40_fixed, NOT uploaded: owner's OK needed (public file).
| L14 | second code review: speed report thread, idle skip, second chunking, review fixes | 30 calls | running |
- L14 REVIEW: no crash, growth or save damage found (reading only). BUG: SPEED_REPORT.txt would show ~95% game speed at a true 100%. Being
  fixed + v0.41 rebuilt (L15); the md5s under L13 are then void.
- L15 DONE, FINAL v0.41 TEST BUILDS (uncommitted, not installed, not released; md5 checked by the coordinator): Quest release 4a647eaa6fc0008a1b60de9357369de9,
  Quest dev 56da1777a51d331d1666d3fa7c9a3e92, C:\FMtest14 FM 8adf9c78115753a7104bc0489488eac3, PM2 070f82642cfa140dcf414451961fcefc,
  Frame f6012ece182710d61ef3a168e5aff978. V: report speed 100% at 60 fps, 50% at 30; defaults = base pixel for pixel (preview); idle skip
  0 differences again (12,000 vblanks per game). One DEN + SIMPLE view differs from the eager copy by 62 pixels, at most 7/255 (accepted).
- PROGRESS CHECK (S10, 15 reports): KNOWN: what the scene draws, the dynres fault, a safe idle skip. RULED OUT: plain idle skip; rooms alone
  as the cure. U: every speed gain on every headset. DIRECTION: STOP building; next step is numbers from a headset.
- OWNER CHECKS WAITING: (1) Quest 3 with release v0.41: STANDARD vs LOW vs LOWEST, PLAIN, VOID, small window; (2) PC VR quick look
  (play_fmtest14.bat fm vr); (3) OK to replace the broken v0.40 Windows zip on GitHub; (4) questions for the player with the Quest 2.
- OWNER DECIDES: default preset on a Quest 2 (nothing is automatic now), brightness of PLAIN, env overrides being saved, commit.
- PARKED (need headset numbers first): store tracing compile-out, -mcpu, IPO/PGO, dual-core mode, multiview, AppSW, lean shader for pads.
- Disk: about 1 GB kept (lowend 63 MB, quest041 432 MB, FMtest14 269 MB, fixed zip 73 MB, farm data 164 MB).
- OWNER TEST 2026-12-31 12:08-12:10 (Quest 3, release v0.41, ~2:19 of use incl. one restart): "felt good but hard to tell", "kept 72fps and as far as I
  could tell never lost a frame", PLAIN and VOID "fine". NOT confirmed by logs: logcat had wrapped (256 KB), SPEED_REPORT.txt missing.
  V (code): report path = $FM573_USER/../import = PRIVATE storage in the app, not getExternalFilesDir("import"). Our bug (L11; "report visible
  over USB" was listed as not checked). The numbers and play logs should still be in private storage.
- OWNER DECISION: a Quest 2 starts on LOWEST.
| L16 | builder: v0.42: report in the right folder, copy the lost v0.41 report and play logs out, Quest 2 first start = LOWEST | 60 calls | running |
- L16 DONE (v0.42): report folder fixed, SEND_LOGS.txt export works on the release build (V, Quest 3), Quest 3 left alone ("not a Quest 2"),
  Quest 2 = LOWEST once (logic tested off-headset only). Moved report files are mode 0600 = unreadable: fix + rebuild running (L17).
- OWNER TEST NUMBERS (Quest 3, 72 Hz, arcade room, Meta hands; work\quest\s10_quest3_20261231_1212, an.py on the PERF lines):
  | stretch | fps avg / lowest window | late | cpu | scr | res | tris, draws per eye |
  | v0.40 STANDARD, 22 Dec, game running, 35-57 s | 70.2 / 64.0 | 39 in 22 s | 2.45 | 1.01 | 0.70 (floor) | 168k |
  | v0.41 LOWEST, arcade room, incl. a fight, 58-85.5 s | 72.0 / 72.0 | 0, worst 13.9 ms | 1.00 | 0.00 | 0.80 | 38k, 208 |
  | v0.41 LOWEST, VOID, fight, 93-108 s | 72.0 / 72.0 | 0 | 0.81 | 0.00 | 0.80 | 24k, 146 |
  Boot (fast-forward), game fps: v0.40 84-114, v0.41 STANDARD ~78, LOWEST 182-192: about 2x. INFERRED: idle skip.
  CAVEATS: one run each, different days and moments; res 0.80 is LOWEST's ceiling; v0.42's small window and 240 lines were NOT active in this
  test (need a restart); LOW never tried; PLAIN only shown in the menu; no Quest 2 numbers.
- L17 DONE: v0.42 rebuilt and INSTALLED on the Quest 3 by the coordinator (install -r, data kept): release f060b4e20247da805a6d444bed2c36a1, dev
  a90e65ab08e0df22667a42614f42425e. V: old reports now 0660, pulled over adb; they agree with the play log (72.0 fps from 0.5 min on).
  NOTE: the report's "game %" drops while the pause menu is open (26-80% lines above are menus, not slowness): say so in the file, or skip that time.
  U: a NEW SPEED_REPORT.txt being readable; small window really in effect ("window drawable 1280x960" not seen: headset asleep).
- OWNER CHECK WAITING: one fight on LOWEST with v0.42 (small window + 240 lines active for the first time): sharp enough or too blocky?
- PC (C:\FMtest14) and Frame are v0.41 code: rebuild before a release. The v0.40 Windows zip on GitHub is still the broken one.
- OWNER CHECK (v0.42, Quest 3, full LOWEST after a restart, PLAIN, ~2.5 min; work\quest\s10_quest3_v042_1237): "I think it's sharp enough" -> 240 lines stay in
  LOWEST. V: window drawable 1280x960, NOHOLD active, idle skip on, SPEED_REPORT.txt readable; 72.0 fps from 0.7 min on.
- OWNER QUESTION: what would turning off extra lights (marquee etc.) save on LOWEST? By lamps in the scene (same run, res 0.80, game running): 4 lamps gpu
  4.79 ms (n=148), 5: 5.42 (23), 6: 5.34 (9), 10: 6.28 (8). CONFOUNDED (lit pads = different moments). SIMPLE shades at most 4 lamps per surface.
  Always on in PLAIN/VOID: room lamp, screen glow, marquee. Small ones: hand-panel window, START/SELECT, autoplay button, 2 topper lamps.
  Marquee lamp alone: U, GUESS 0.2-1 ms of ~5 (Quest 3). Measure by switching it inside one run (S5 lesson: separate runs cannot show it).
- OWNER DECISION: extra lights off in LOWEST, each as a menu option so players can turn them back on. Pad lights, room lamp and screen glow stay.
| L18 | builder: EXTRA LIGHTS page (marquee, topper, buttons, hand panel, TV), LOWEST turns them off, one-run A/B by marker file, report pause fix, v0.43 for Quest, PC, Frame | 80 calls | running |
- L18 DONE, v0.43 INSTALLED on the Quest 3 (release 2f6e733d434188c42febc4fd322f588d, data kept; dev 3a038971...). PC C:\FMtest14 FM 9668612074846fe9bf20934fbfe4e9a3,
  PM2 3d1f43be3e7439fd42ec5ba322e7df5e; Frame 42a4c2ee45699e9fdbd794a8c45e5f1d. EXTRA LIGHTS page (5 switches + ALL), LOWEST = all off, defaults identical
  (preview). LIGHT_TEST.txt placed: the next start runs the A/B once. Coordinator saw the pictures: gloves clearly darker without the marquee
  light, most in VOID; pads still lit. A v0.42 LOWEST file reads as CUSTOM with lights on: select LOWEST again.
  U: PopnPC screenshots black (cause unknown; IDPC fine). "Garbled" How to Play text on IDPC looks like the box's opening animation (guess).
- OWNER CHECK WAITING: light test run (~100 s of play after boot, menu shut), then LOWEST again: are the gloves too dark?
- OWNER CHECK (v0.43, Quest 3): "Gloves look fine" -> all five extra lights stay off in LOWEST.
- LIGHT TEST RESULT (one run, PLAIN, LOWEST, 72 Hz, eye scale fixed 80%, 8 rounds; work\quest\s10_quest3_v043_1409): gpu mean A all on 5.19, B marquee off 4.61,
  C all off 4.20 ms. Per round C-A -0.99 ms (sd 1.13, standard error ~0.40): probably real, size uncertain. B-A -0.58 (sd 1.07, se ~0.38): NOT proven alone.
  CPU no change. 72.0 fps in all states, so no visible gain on a Quest 3. Quest 2: U. Marker file deleted itself, "menu open"/"starting" marks work (V).
- PROGRESS CHECK: known: LOWEST holds 72 fps on the Quest 3 with ~4 ms of scene GPU; extra lights ~1 ms (~19%). Ruled out: CPU cost of the lights.
  Direction: stop tuning on the Quest 3; the next useful fact is a SPEED_REPORT.txt from a real Quest 2.

### SESSION END 2026-12-31 (locked in at v0.43)
- V: LOWEST 72 fps on the Quest 3; defaults unchanged (preview, pixel compare); audited idle skip identical in both games; 240 lines sharp
  enough and gloves fine with the extra lights off (owner); small window, SPEED_REPORT.txt, SEND_LOGS.txt and the light test work on the headset.
- OPEN, in order: (1) real Quest 2 numbers and its model string (U); (2) black screenshots on PopnPC (U: capture or a real fault); (3) Frame build
  never run; (4) PC VR with v0.43; (5) LOW on a headset; (6) pause menu and sleep/resume with the small window; (7) release as real zips.
- PARKED until Quest 2 numbers ask for them: store tracing compile-out, -mcpu, IPO/PGO, dual-core, multiview, AppSW.

- RELEASED v0.43 on GitHub 2026-12-31 at the owner's request (tag at 634fc67), with a note: untested on Quest 2, feedback appreciated. Windows zip is
  a real zip (36 files, Expand-Archive works). Clean install from the zip on IDPC and PopnPC: launcher setup from MAME files ok, FM and PM2
  run; IDPC pictures correct and like v0.40.
- V: PopnPC's black pictures are the capture, not the game: CopyFromScreen fails there with "The handle is invalid" and v0.40 is black too
  (cause: U, probably a locked or switched-off screen). Farm open point (2) of the SESSION END list is closed.
