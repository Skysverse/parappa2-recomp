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

## Timing model (from static analysis; confirm at runtime)
- Main loop 0x103640 waits for one vsync per iteration and draws a 640x224 field: the original runs at 59.94 Hz.
  No 30-to-60 conversion is needed.
- Tasks are cooperative threads; 0x1017F0(n) sleeps a task for n frames.
- Song time comes from the audio driver (RPC 0x8010 on 0x13F580), 96 ticks per beat, 3600 frames per minute (0x11C608).
- Plan: audio output is the master clock; emulated vsync derives from it; host refresh only affects presentation.

## Architecture (planned)
1. Static recompiler (`recomp/`, Python): EE .text, VU1 microcode and the audio IOP modules become C++ at build time.
   Generated code stays out of git because it derives from the game.
2. Runtime (`runtime/`, C++): EE kernel calls on fibers, DMAC/VIF/GIF, GS renderer, IPU, SIF, IOP kernel services, SPU2,
   and Windows video, audio, input and saves.
3. Why not hand-written source from the decompile: 2,181 functions would each need checking. Translating instructions keeps
   timing and scoring exact; the decompile is used to understand the code.

## Tools
- REA 7.1.0 refuses this ELF: on Windows its Ghidra lane takes PE/MZ/6502 only, and its MIPS rule rejects the R5900 machine
  flag on every host. The user approved using Ghidra directly (2026-12-22).
- Ghidra 12.2 + ghidra-emotionengine-reloaded 2.1.39, isolated in `~/tools/parappa2-re` (run.ps1, fn.py viewer).
  2,180 of 2,181 functions decompiled.
- clang-cl 23.1.7 (C:\Program Files\LLVM), MSVC 14.44 libraries, Windows SDK 26100, CMake, Ninja, Python 3.12.
- No PCSX2 and no PS2 BIOS on this PC, so there is no reference emulator yet.
- PC: i3-1115G4 (2 cores/4 threads), Intel UHD, 7.7 GB RAM, 120 Hz display, about 17 GB free disk.

## Milestones
- [x] boots (2026-12-22)  - [x] renders (2026-12-22, opening cutscene correct)  - [x] menus (2026-12-22: title, turntable loading, world map)  - [x] first stage playable (2026-12-22: practice, scenes, song and ending with the test bot; real-time check pending)  - [x] stages 1-8, bonus rounds, ending and credits play through with the test player (2026-12-22)  - [ ] full game verified (see Next)

## Done (each item observed in a run)
- `recomp/ee_recomp.py`: all EE code, 2,028 functions with multi-entry dispatch. `recomp/iop_recomp.py`: the seven sound modules.
  `recomp/vu_recomp.py`: the VU1 program, with flag, Q, P and XGKICK timing.
- Native EE kernel on fibers, DMA (chains, MFIFO, stall), VIF1, GIF, SIF command/RPC link, disc, pads, memory card folder, file service.
- SPU2 (voices, envelopes, reverb, AutoDMA) and the IOP kernel: the original drivers initialise and upload samples. Output not yet heard.
- GS software rasteriser at native 640x224 per field. Logos and the opening cutscene are visually correct.
- IPU MPEG-2 decoder: written, not yet exercised by the game.

## Next
- Rasteriser speed (about 24 ms per cutscene field now; the budget is 16.7 ms), then window, audio output and input, then menus.

## Lessons that cost time
- VU: `waitq` stalls the upper half too; XGKICK transfers start after the next instruction; vf0 must be (0,0,0,1) in every context.
- Texture columns with odd index swap pixels with `x ^ 4`.
- RPC calls without a callback are completed by clearing the caller's packet, not by a command.
- Created threads start with nearly the whole stack; the game checks a marker at the stack bottom.

## Test tools
- `tools/run1.sh FIELDS SHOT_EVERY FIRST_SHOT`: build, run headless, contact sheet in captures/a. Skips drawing before the first shot.
- `tools/seg.sh NAME SCRIPT FROM TO STEP`: scripted segment (tests/*.txt). PR2_BOT=1 plays the songs, SAVE=name starts from captures/fix/name.
- `tools/cmp.sh FIRST LAST STEP`: proves the fast rasteriser matches the scalar reference byte for byte.
- `tools/rt.sh SECONDS SKIP FF_FIELD`: real-time window run with frame timing.
- `tools/par.sh FIELD DBG...`: one frame under different debug switches, in parallel.
- Environment: PR2_WATCH, PR2_GSDUMP, PR2_PIX, PR2_OWN, PR2_VUDUMP, PR2_VIFSTAT, PR2_PCM. `tools/sym.py LOG` resolves crash addresses.

## Temporary stubs
- `runtime/stubs_tmp.cpp`: headless main loop, pad input always neutral, no audio output. To be replaced by the Windows front end.

Every stub must be listed here and removed before the work is called done.
