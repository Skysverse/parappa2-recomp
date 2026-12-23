# PaRappa the Rapper 2: native Windows recompilation

Status file for any later session. Keep it current. Facts are marked as measured
(read from the disc or observed in a run) or planned.

## Target (measured)
- Disc: SCUS-97167, NTSC-U, VER 1.00, VMODE NTSC, ISO 4,522,868,736 bytes. The ISO is only ever opened read-only.
- Main executable `SCUS_971.67`, SHA-256 `f5ed5f7a76d998b28ab0e9aee4567d3afc144b2253d42bdb19461fad66a37a6e`, entry 0x100008.
- All EE code is one section: .text 0x100000, size 0x85394 (136,421 instructions, 218 distinct, all decoded).
- `MDL/*.OLM` overlays (load base 0x1CA0000, inferred from self-pointers) contain NO code: no `jr ra`, no prologues. Data only.
- VU1 microcode: one program in .vutext, six MPG uploads at 0x1853A0, about 1,283 instructions, fixed at build time.
- VU0: macro mode; one `vcallmsr`, in library code at 0x15A83C.
- IOP modules in `IRX/`: custom WAVE2PS2 (streamed music) and TAPCTRL (samples), Sony MODHSYN/MODMIDI/MODMSIN/SDRDRV/LIBSD,
  and PADMAN/MCMAN/MCSERV/SIO2MAN. WAVE2PS2 and TAPCTRL still carry stabs debug info.

## Asset formats (partly identified)
| Ext | Meaning | State |
|---|---|---|
| .INT | archive, magic 11 22 33 44, typed entries, name table, compressed members (TIM2 seen inside) | header seen, not decoded |
| .WP2 | raw interleaved 16-bit PCM by appearance, streamed by WAVE2PS2 | layout unconfirmed |
| .XTR | cutscene stream | not decoded |
| .OLM | scene and song data with absolute pointers | loaded by game code |
| .PSS | MPEG-2 program stream (one file, P3V2_US) | needs IPU |
The game's own recompiled code parses these, so the port does not need separate decoders.

## Timing model (confirmed at runtime)
- One vsync per main-loop iteration, 640x224 fields: the original runs at 59.94 Hz and so does this build. No logic is tied to a lower rate.
- Song position = blocks of 256 samples read by the sound chip (driver call 0x8010), 96 ticks per beat. Measured over stage 1's
  173 s song: every block exactly 256 samples apart, total error 1 sample.
- Frame pacing follows the sound card's clock (at most 0.4 % correction), so monitor refresh never affects song speed.
- The song position reported to the game is what the player hears: queue plus device delay is subtracted, fixed per stream.
- Judging window measured on the first practice (about 110 ticks/s): accepted from -3 to +6 ticks, partly at +10, rejected at -6 and +14.
- EE_BOOST=3 gives the virtual CPU three times the cycles. It only shortens loading.

## Architecture
1. Static recompiler (`recomp/`, Python): EE .text, VU1 microcode and the audio IOP modules become C++ at build time.
   Generated code stays out of git because it derives from the game.
2. Runtime (`runtime/`, C++): EE kernel calls on fibers, DMAC/VIF/GIF, GS renderer, IPU, SIF, IOP kernel services, SPU2,
   and Windows video, audio, input and saves.
3. Why not hand-written source from the decompile: 2,181 functions would each need checking. Translating instructions keeps
   timing and scoring exact; the decompile is used to understand the code.

## Picture options (added 2026-12-23)
Settings (F1): Graphics Original/High/Ultra/Max, 60 or 120 fps, Stretch/4:3/Widescreen. All apply live and are kept in `config.ini` (`graphics`, `fps`, `aspect`).
- Original at 60 fps still uses the software renderer (`gs.cpp`) and is byte-identical to the version before. With anything else switched on, `gs.cpp`
  only records what the game draws in each field (`GRec`) and `gfx.cpp` replays the recording with Direct3D 11 at the chosen resolution.
- The game always runs at 59.94 Hz. `present.cpp` asks at every monitor refresh which moment of the game is due and draws the scene between the two
  fields around it, so 60, 75, 120, 144 or 165 Hz need no repeated or dropped pictures. Below 70 Hz there are no in-between pictures; above 130 Hz every
  second (third...) refresh is used. Only 120 Hz was available for testing.
- Matching two fields (`pair_up`, own thread): VU1 inputs give each strip a fingerprint (first corners and texture) and a second one (texture coordinates only,
  survives bending). Strips that kept the first one give each object's exact motion as one 4x4 map; bending parts follow their nearest neighbours.
  Scenery cut off at the picture's border is drawn from both fields, each moved along, so nothing is missing in between. Camera cuts are detected and
  never blended. Movies are plain uploads and keep their rate.
- Card and processor share one power budget on small PCs: `present_load` drops to 60 pictures a second for a moment when the game thread gets short of
  time, and a second picture is prepared ahead only while refreshes are being missed.
- Widescreen: hook on the game's projection helper (0x1660b0, `ee_hook_projection`). Flat elements are squeezed to keep their shape. Scenes whose scenery
  ends before the sides (title cards, practice stage, stage 6 retro game: `side_gap`) and the picture in stage 2's television keep their 4:3 framing.

## Tools
- REA 7.1.0 refuses this ELF: on Windows its Ghidra lane takes PE/MZ/6502 only, and its MIPS rule rejects the R5900 machine
  flag on every host. The user approved using Ghidra directly (2026-12-22).
- Ghidra 12.2 + ghidra-emotionengine-reloaded 2.1.39, isolated in `~/tools/parappa2-re` (run.ps1, fn.py viewer).
  2,180 of 2,181 functions decompiled.
- clang-cl 23.1.7 (C:\Program Files\LLVM), MSVC 14.44 libraries, Windows SDK 26100, CMake, Ninja, Python 3.12.
- No PCSX2 and no PS2 BIOS on this PC, so there is no reference emulator yet.
- PC: i3-1115G4 (2 cores/4 threads), Intel UHD, 7.7 GB RAM, 120 Hz display, about 17 GB free disk.

## Milestones
- [x] boots (2026-12-22)  - [x] renders (2026-12-22, opening cutscene correct)  - [x] menus (2026-12-22: title, turntable loading, world map)  - [x] first stage playable (2026-12-22: practice, scenes, song and ending with the test bot; real-time check pending)  - [x] stages 1-8, bonus rounds, ending and credits play through with the test player (2026-12-22)  - [x] full game with the test player on the release build; see "Not verified" for what needs a person

## Done (each item observed in a run)
- Recompilers: `recomp/ee_recomp.py` (EE, 2,028 functions, multi-entry), `recomp/iop_recomp.py` (7 sound modules), `recomp/vu_recomp.py` (VU1).
- Runtime: `ee_core.cpp` kernel and event clock, `hw.cpp` DMA/VIF/GIF, `vu1.cpp`, `gs.cpp` rasteriser (AVX2, scanline-band threads),
  `sif.cpp` RPC, disc, pads, cards, files, `iop.cpp` IOP kernel, `spu2.cpp`, `ipu.cpp` MPEG-2, `main_win.cpp` + `audio.cpp` + `settings.cpp`.
- Stages 1-8, bonus rounds, ending and credits play through with the test player at the corrected song speed; system save, load, replay
  save, load and playback; VS Computer; VS Player 2; options; pause, retry, quit to map; Cool rank to the end of stage 1 (rank set by PR2_RANK).
- MPEG trailer (title left alone for 8 loops, about half an hour): plays, can be skipped, sound identical to the disc's track.
- Window, fullscreen, minimise, controls dialog and a rebound key checked in the real window.

## Speed (release build, i3-1115G4, 2 cores, real time, cutscenes included, 170 s per stage)
| Stage | Average fps | Late frames of 10,141 | 95 % of frames under | Sound dropouts |
|---|---|---|---|---|
| 1 | 59.94 | 5 | 10.7 ms | 0 |
| 2 | 59.94 | 6 | 11.8 ms | 1 |
| 3 | 59.94 | 2 | 10.8 ms | 0 |
| 4 | 59.94 | 1 | 10.6 ms | 0 |
| 5 | 59.94 | 1 | 8.4 ms | 0 |
| 6 | 59.94 | 1 | 8.7 ms | 0 |
| 7 | 59.94 | 1 | 8.5 ms | 0 |
| 8 | 59.94 | 4 | 9.9 ms | 1 |

The same at High, 120 fps, widescreen (release of 2026-12-23, idle PC, 40 s rest after the fast-forward):
| Stage | Pictures/s | Late fields | 95 % of fields under | Dropouts | Seconds held at 60 | Delay after the field, median |
|---|---|---|---|---|---|---|
| 1 | 119.98 | 7 | 8.7 ms | 5 | 0 | 25.9 ms |
| 2 | 119.99 | 4 | 7.1 ms | 3 | 0 | 25.2 ms |
| 3 | 120.02 | 3 | 6.5 ms | 1 | 0 | 25.8 ms |
| 4 | 119.60 | 3 | 6.5 ms | 1 | 1 | 24.4 ms |
| 5 | 119.77 | 3 | 6.9 ms | 1 | 0 | 23.0 ms |
| 6 | 119.53 | 9 | 6.0 ms | 6 | 1 | 22.9 ms |
| 7 | 119.99 | 4 | 5.9 ms | 1 | 0 | 23.1 ms |
| 8 | 114.45 | 13 | 9.1 ms | 4 | 15 | 25.0 ms |

The sound queue stays between 11 and 20 ms over a whole run in both modes: no drift. From reading the buttons to the finished picture (stage 4): 26 ms at
60 fps, 40 ms at 120 fps (its halfway picture 8 ms earlier). A replay gives 229 points in the test run, and in real time at 60 and at 120 fps.

Table 1: stages 5 and 8 were timed with the final build, the others just before its last speed-up. The MPEG trailer hitches for 13 frames while it
loads, before its first picture. Sound delay is estimated at about 45-50 ms (queue 25-30 ms, Windows 20 ms) and is compensated in the song clock.

## Not verified
- By ear: nobody has listened to it. Music blocks are compared with the disc; effects and rap voices are only known to be present.
- Against a PS2 or emulator: none was available on the development PC.
- Real gamepads (including vibration and player 2), other PCs, other refresh rates (only a 120 Hz display was available).
- Known imperfections of 120 fps: in very fast camera moves or when a character bends right at the picture's edge, a single in-between picture (8 ms) can show a
  small gap or misplaced piece there. Loading screens and menus are stretched in widescreen, not widened.
- The Cool rank was reached by setting the rank, not by scoring: the test player's best improvisation got 63 % of the target.

## Checking a change
- `tools/same.sh` and `tools/cmp.sh` compare pictures byte for byte (earlier build / plain reference path, `PR2_REF=1`).
- `tools/suite.sh` plays every stage; `tools/rtall.sh SECONDS STAGE...` times them in real time, cutscenes included. Keep the PC idle for that.
- `tools/suitegpu.sh [STAGE...]`: plays the stages with every new option on and makes a sheet of in-between pictures (captures/gq_N.png). Scores must equal suite.sh.
- `tools/loo.sh` + `looview.sh`: leaves out every second field, rebuilds it and measures the error; the pairs of worst cases show faults in matching.
- `tools/rtall.sh` rests 40 s after the fast-forward (REST=), otherwise the processor's used-up turbo budget looks like a slow scene. `ptall.py`, `slowgame.py`
  and `slowspots.py` read the logs. `PR2_BOT=2` only logs scores (replays). `tools/uitest.ps1` drives the real settings window.
- `tools/profile.sh` records `tools/parappa2.profdata` again after large runtime changes (about 10 minutes).
- `PR2_POKE=380018:1` brings the MPEG trailer up on the first title loop.

## Lessons that cost time
- A small object's motion fit is only good near its known corners: test the leverage before using it elsewhere (a flat badge, a brown slab over a man's chest).
- Without a window nothing waits for the graphics card: tests must call `gfx_wait`, or commands pile up until the PC stalls.
- Buffers of several MB per field must be reused; fresh ones cost the game thread up to 10 ms in page faults.
- Objects compiled with different profiles do not link: everything depends on the .profdata file (CMakeLists.txt).
- A sprite's own texture span must be combined with the game's region limit, not replace it (coloured strip at the title's edge).
- VU: `waitq` stalls the upper half too; XGKICK transfers start after the next instruction; vf0 must be (0,0,0,1) in every context.
- Texture columns with odd index swap pixels with `x ^ 4`.
- RPC calls without a callback are completed by clearing the caller's packet, not by a command.
- Time cutscenes too, unskipped: their depth blur reads the frame buffer back 6-9 times per field and once ran at 47 fps.
- IPU: the game rewinds its input by the FIFO level, so never hold more than 10 quadwords; a restarted DMA chain continues from the tag in CHCR.
- SPU2 AutoDMA: when the driver restarts a transfer, a buffer half that is already filled must not be fetched again (songs ran 4.5 % fast).
- VU1 runs in parallel: programs and every XGKICK must take their real time or packets from the other GIF paths arrive in the wrong order.
- A depth buffer cleared as a colour buffer has a different block order: raster threads need a barrier there.
- Created threads start with nearly the whole stack; the game checks a marker at the stack bottom.

## Test tools
- `tools/run1.sh FIELDS SHOT_EVERY FIRST_SHOT`: build, run headless, contact sheet in captures/a. Skips drawing before the first shot.
- `tools/seg.sh NAME SCRIPT FROM TO STEP`: scripted segment (tests/*.txt). PR2_BOT=1 plays the songs, SAVE=name starts from captures/fix/name.
- `tools/cmp.sh FIRST LAST STEP`: proves the fast rasteriser matches the scalar reference byte for byte.
- `tools/rt.sh SECONDS SKIP FF_FIELD`: real-time window run with frame timing.
- `tools/par.sh FIELD DBG...`: one frame under different debug switches, in parallel.
- Environment: PR2_WATCH, PR2_GSDUMP, PR2_PIX, PR2_OWN, PR2_VUDUMP, PR2_VIFSTAT, PR2_PCM. `tools/sym.py LOG` resolves crash addresses.

## Temporary stubs
None. Services the game has never called stop with a clear error instead of pretending to work: IOP file access (`iop_native_ioman`),
IPU PACK, file service calls other than open, close, read and seek.
