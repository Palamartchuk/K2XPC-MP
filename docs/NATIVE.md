# Less processor time: native routines, loads, waiting

25 December 2026. The Steam Deck's processor and graphics chip share 15 W, and in a big fight the processor sets the frame time: some 140 to 190 ms of
work per frame over eight threads. Everything here is in the runtime; nobody builds the game code again. Results are the console's to the bit, except
where this page says otherwise.

## Native routines (`spu_native.cpp`, `replace.h`)

When the game module has been loaded, the first bytes of a recompiled function become a jump to one written for this processor. It leaves in the local
store and in the registers a caller may read what the recompiled one would have left. If its input is unusual (numbers beyond the host's range, addresses
outside the local store) it hands the call to the recompiled one.

| Name (`KZ_NATIVE`) | Program, address | What | us per call on the PC, recompiled -> native |
|---|---|---|---|
| `rays` | wws04 `c9c8`, elf04 `15860`, elf02 `1fdf0` | rays through the collision mesh | about half |
| `trees` | wws04 `6c58`, elf04 `d5d8` | rays through the tree of moving objects | 8 -> 5, 22 -> 17 |
| `skinning` | wws23 | vertices by up to four bones, with and without tangents | 7.3 -> 3.4 |
| `probes` | wws05 | light probes, first half | 5.4 -> 1.4 |
| `texels` | wws05 `4c98` | light probes, second half: 64 texels of nine colours each | 1.9 -> 1.5 |
| `resampler` | elf19 `4800` | the synthesiser's four-point resampler | 1.35 -> 0.27 |

- `KZ_NATIVE=0`: all recompiled. `KZ_NATIVE=rays,trees`: only those. `KZ_NATIVE=check`: both run on the same input and everything they leave is compared
  (`KZ_NATIVE_CHECK=<names>` limits that); the log says how many differ and where. Comparing is slow.
- `KZ_NATIVE=trees,check,junk`: the recompiled routine against itself with other leftovers in the stack and in registers nobody filled. **`trees` never
  compares clean**: it differs in scratch space and in the time stamps of the engine's cache, and once in 131,072 calls in the last digits of a normal.
  The recompiled one against itself differs in the same places, two to six times in as many calls: those values come from leftovers.
- **`rays`** differs in the last bit of a hit's normal, 1 to 8 times in 65,536 calls, always at the same distance. The recompiled one gives either value
  itself, depending on garbage in lanes nobody uses: a lane beyond 2^62 sends the whole block down its exact path (`beyond<62>`), and that ends one bit
  apart from the fast one. That is older than the native routine and was left as it is.
- All others: 0 differences in some 10,000 to 1,000,000 calls each, missions 0, 2, 4 and 6.
- Not worth it, looked at: wws01 `50f8`, elf13 `8fd0` (branches everywhere), the two other loops of elf19 (`4200`, `5300`).

## Unpacking (`ppu_native.cpp`, `inflate_fast.h`)

The game hands each 64 KB piece of a file to an SPU task (3C8E40 puts it into elf05's queue) and waits, holding a lock, so one piece is unpacked at a time; more tasks gain nothing. Now the calling thread unpacks it at once
(600 to 1,300 MB/s), counts it off and, for the last one, sets the event flag as the task does. Whatever is unusual (stored pieces, odd addresses, damaged data, other kinds of flags) still goes to the task.
`KZ_NATIVE=check` compares every piece with the task's result; a list in `KZ_NATIVE` without `unpack`, or 0, leaves all of it to the task. Tests: `tests/unpack/run.sh [SEED]`; `tests/spurs/run.sh` runs its unpacking part both ways.

## Loads (`spu.cpp`, "loads"; `KZ_LOADS=0`: as before)

The job manager copies each job's whole program and inputs into the local store, hundreds of times a frame. Instructions are never read from there, and some
programs load work buffers they fill first. Those parts are left out (`spu_code_spans.inc`, made by `tools/analysis/spucode.py`), others are read in place.
Check: `KZ_JOBCHECK=N` runs every Nth job twice, the second time from a tape with junk in the places left out, and compares what it puts out. 229,376 jobs
in missions 4, 5 and 7: 0 differ. `KZ_DMASTATS=1` lists what is copied.

## Waking and waiting

`perf` shows only the program's own time. What the system takes for sleeping and waking is not in it: count calls with a preloaded library, or look at
`/proc/PID/task/*/stat`.

- **Wake-ups** (`few_wakes`, `hands_wanted` in `spurs.cpp`; `KZ_KICK=0`: as before). Each new job woke all job threads, 400 times a frame, and most found
  nothing. Now as many are woken as there is work for. The bell's count always goes on, so a thread about to sleep still notices. All systems.
- **The fence** (`may_be_done` in `gpu/vk.cpp`; `KZ_ASK_FENCE=1`: as before). "Is this batch done?" is asked 330 times a frame, and Mesa asks the system each
  time. The batch's last time stamp is looked at first, which is a look at memory; the fence has the last word. Linux only.
- **Naps** (`queue_pause` in `gcm.cpp`, `sleep_us` in `runtime.cpp`): 60 us and 40 us instead of 20 and 15. Linux only; 120 and 100 us gain nothing more.
- **Lost reservations** (`wait_event` in `spu.cpp`): awake for 7 us instead of 50 before sleeping. Linux only.
- **Job chains** (`ppu_native.cpp`): the main thread sleeps in short steps instead of looking without a pause. Linux only.

## The drawing thread

- **Small textures** (`small_get`, `KZ_SMALL_SHARED=0`: as before): light probes with the same content share one image. The F9 check of textures does not
  cover them.
- **Index lists** (`direct_indices` in `gpu/state.cpp`, `KZ_DIRECT_INDICES=0`: as before): 16-bit lists are turned round in one pass straight into the upload
  buffer. Keeping lists from frame to frame was slower: they lie on pages the engine writes to all the time.
- **Whole packets** (`backend_methods`, `shadow_methods`): constants, vertex programs and plain registers are taken a packet at a time.
- **Short ways** (`KZ_SHORT_WAYS=0`: as before): fewer steps for the graphics chip in depth of field, motion blur, colour grading and the small pictures.
  Blur differs by 1 of 255 in a few places (POST.md).

`KZ_SMALL_SHARED`, `KZ_LOADS`, `KZ_SHORT_WAYS`, `KZ_DIRECT_INDICES`, `KZ_KICK`, `KZ_ASK_FENCE` = 2: on and off by turns of two seconds. That is the only
way to see half a millisecond: two runs of the same fight differ by more (`tools/bench/turns.py`, `build/linux/turns.sh`).

## What it is worth

Salamun Bridge, first section, the player walks and shoots, Steam Deck, 1280x800, 15 W, new and 1.1.1 as installed on 25 December 2026 in turn:

| | before | after |
|---|---|---|
| no limit | 34.0 and 33.6 fps, 1 % slowest 53 to 62 ms | 45.8 and 47.0 fps, 40 ms |
| 60 fps limit | 31.7 fps, 1 % slowest 62 ms | 45.6 fps, 40 ms |
| 30 fps limit | 28.6 fps, worst quarter of a second 18.0 fps, 10.3 W | 29.9 fps, 26.2 fps, 8.3 W |

Blood Meridian, first section, 60 fps limit: 36.9, 37.7, 35.8 fps before, 46.5 after. A run there counts only if the log says `kbm: play` before the
measuring starts: the intro runs at 60 fps by itself, and one Enter may come before it can be skipped.

By turns on the Deck, ms a frame: small textures 1.3, fence 0.6, naps 0.7 and 0.3, index lists 0.7, reservations 0.5, short ways 0.3; wake-ups 45.5 instead
of 43.7 fps in three pairs of runs. Windows (16 logical processors, same fight, all switches): 44.1 -> 39.9 ms of processor time a frame at 60 fps,
28.2 -> 27.4 without a limit; the frame rate was at the cap in both.

Rule of thumb on the Deck: 10 ms less processor time over all threads makes a frame 1.6 ms shorter.
