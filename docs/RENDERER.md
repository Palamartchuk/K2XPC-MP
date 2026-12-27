# Vulkan renderer

Executes the engine's RSX command stream. `runtime/src/gcm.cpp` reads the queue and hands every method to `rsx_main.cpp`, which
passes it to the chosen back end. Everything else is in `runtime/src/gpu/`.

| File | Job |
|---|---|
| state | registers, draws, clears, reports, conditional rendering, flips. Runs on the queue thread ("front end") |
| transfer | NV0039, NV3062, NV309E, NV308A, NV3089: copies, blits, inline data |
| surface, texture | guest memory as images, in both directions |
| watch | page protection that shows who holds the newest copy of guest memory |
| shader_fp, shader_vp, spirv.h | RSX microcode to SPIR-V. No Vulkan, no guest memory |
| pipeline | programs, pipelines and their disk cache, samplers, texture sets |
| vk | device, memory, batches, recorder thread, swapchain, window |
| glsl/ | helper shaders for clears and surface conversion, compiled at build time |

Needs Vulkan 1.1, BC textures, independent blending and storage buffers of 320 MB. VK_EXT_extended_dynamic_state is used when
present; without it the same state goes into the pipeline key (tested with `KZ_NO_EDS=1`).

## Switches
| Variable | Effect |
|---|---|
| KZ_GPU=null | no renderer; pixel counts are then made up |
| KZ_HEIGHT=360, 480, 540, 720, 900, 1080, 1440, 2160 | internal resolution for this run; otherwise `userdata/port_settings.txt` |
| KZ_TIMELINE=flip | records what the queue waited for, GPU batches and SPU jobs for 6 frames (`KZ_TIMELINE_FRAMES`) |
| KZ_VALIDATE=1 | Vulkan validation with synchronisation checks |
| KZ_FULLSCREEN=1 | start on the whole monitor; F11 or Alt+Enter switches |
| KZ_BUGS=dir | F9 writes a picture and a two-frame capture there, every colour surface as the card has it (`_EA_WxH_xSAMPLES.bmp`), and reads all textures back from the card and compares them with the game's memory ("texture check" in the log, what differs in `_textures.bin`). `Play Killzone 2.cmd` sets it; started from the launcher it is `userdata/bug_reports` |
| KZ_DRAW_LOG=FIRST,LAST | each draw in that range (numbered as `rsxreplay --until` counts them): programs, targets, depth test and function, polygon offset, viewport depth range, depth bounds, stencil, blend, colour mask, and what each texture unit reads; every clear with its targets |
| KZ_DRAW_LOG_FP=DIR | with KZ_DRAW_LOG: the fragment program of each logged draw as DIR/HASH.fp, for `tools/shaders/rsx_fp.py` (`disasm`) |
| KZ_FP_FOLD=0 | constants of fragment programs are left to the driver to round to half precision (before 18 December 2026; see below) |
| KZ_SPV_DUMP=DIR | every shader module that is made, as DIR/HASH.vert.spv and DIR/HASH.frag.spv (the last pipeline of a program wins; `tools/shaders/const_packs.py DIR` checks them) |
| KZ_FP_EVERY_OUTPUT=0 | an enabled colour target gets no output when the fragment program never writes its register (before 17 December 2026; see below) |
| KZ_CHORE_CHECK=1, KZ_SLOW_PIPELINES=ms | was memory changed before a put-off copy read it; a driver that takes so long for each pipeline a draw waits for |
| KZ_NO_WINDOW=1, KZ_FOCUS=1 | no window; or let the window take the focus |
| KZ_SHOT=n, KZ_SHOT_DIR=dir | write every nth frame as a BMP |
| KZ_CAPTURE=file, KZ_CAPTURE_FROM=flip, KZ_CAPTURE_FLIPS=n | record commands and the memory they read |
| KZ_SMALL_SHARED=0, KZ_SHORT_WAYS=0, KZ_DIRECT_INDICES=0, KZ_ASK_FENCE=1 | as before 25 December 2026: small textures by address, more steps in the colour grading, small pictures and blur, index lists in two passes, the fence asked every time (NATIVE.md); 2: by turns of two seconds |
| KZ_OVERLAP=0 | the queue waits for the post effects at the end of every frame instead of beginning the next (see "Speed") |
| KZ_NO_EDS=1, KZ_D32=1, KZ_NO_CONDITIONAL=1 | behave like a card without dynamic state, D24, or conditional rendering |
| KZ_VIEW_LISTS=1 or 0 | images name their view formats, as on AMD cards, or do not (see below) |
| KZ_DEPTH_GENERAL=1 or 0 | 32-bit depth surfaces stay in VK_IMAGE_LAYOUT_GENERAL, as on AMD cards, or do not (see below; with KZ_D32=1 on other cards) |

`rsxreplay FILE [--validate] [--shot PREFIX] [--until DRAW] [--surface EA,PITCH,W,H] [--scale N] [--window]` replays a capture without
the engine; `tools/rsxdump.py` lists its methods, `tools/rsxdraws.py` its draws with their state, `tools/rsxstep.py` shows render targets after chosen draws. A capture holds game data: keep it out of source control.

## How a frame flows
1. The front end copies whatever a draw reads (vertices, indices, constants, textures) when it decodes the draw. The engine may then
   reuse that memory at once, so ordinary labels are answered without waiting for the GPU.
2. Commands collect in a batch. The recorder thread turns a batch into command buffers, submits and presents. At most two frames are ahead.
3. Labels and the reference counter that follow a pixel report, or a copy of a surface to the guest, are stored in order once that result
   exists. The queue goes on meanwhile.
4. Surfaces that PPU or SPU code has read twice are copied back by themselves before the next label. This is the path for SPU post effects (`KZ_POST_GPU=0`).
5. A light drawn only if its volume passed the depth test is decided by the GPU (VK_EXT_conditional_rendering).
6. Only these make the queue thread wait: a guest thread touches a surface whose copy is not under way; conditional rendering without
   that extension, or on a count spread over several passes; a texture that does not line up with the surface in its memory.

**Vertices** are read by the vertex shader from raw big-endian data. Static ones come from a mirror of video memory that is updated
page by page; changing ones from a ring. No vertex state is in the pipeline key except the attribute types.

**Surfaces** stay on the GPU. Their guest pages are made inaccessible, so a read or write by PPU or SPU code faults, the surface is
written back, and the thread goes on. Textures are write-protected; pages that change all the time are compared by hash instead.
The engine carves small surfaces out of the G-buffer's memory between passes. Where pitch and texel size agree, the shared part is copied
between the images, so both stay exact without the guest being involved; otherwise it goes through guest memory and waits.

**Shaders.** The plan in GRAPHICS.md section 3 was a cache of precompiled SPIR-V. Translation in C++ turned out to be cheap enough to run inside
the pipeline job, so the disk holds microcode, not SPIR-V: `gamedata/shaders/programs.bin` (which constants are patched, from
`tools/shaders/pack.py`) and `userdata/gpu/pipelines.bin` (every combination ever drawn, prepared in the background at start-up) next to the
driver's own cache. Keys are the microcode with patched constants zeroed. An unknown program puts all its constants in the buffer and is logged.
A draw whose pipeline is not ready makes the recorder wait; it is never skipped.

## Higher resolutions
Every surface is `res_num / res_den` times as large as the engine asked for (3/2, 2, 3), shadow maps included. Loads and flushes convert at the border to guest memory.
- Samples read as texels: the light programs address the two samples of a pixel as neighbouring texels at a fixed distance from WPOS. At another scale that distance means another pixel. Such
  units get `TK_SAMPLES`: the distance is taken from the fragment's own place, and the same choice is made among the texels that the target pixel covers (`Fp::samples`). All such reads found in the recordings are covered; others are logged.
- The slope part of the polygon offset is per pixel, so it grows with the scale.
- Changing the resolution gives all surfaces back to the guest and starts over (`surfaces_reset`).
- **Below 1280x720** (640x360, 854x480, 960x540; 23 December 2026) the same factor is smaller than 1. Made smaller are the picture and its half, quarter .. sizes. What is a power of two wide (shadow maps, pictures for
  textures) keeps the console's size (`res_apart`), and so do the pictures the post effects start from (`post_input`): half as large they gave darker rooms and coarse blur. Lines, points and polygon offsets of such a pass
  use its own factor (`Targets::factor`). Below 720 lines a surface of another scale at the same address is another surface (`strict` in `surface_get`). At 720 lines and above nothing changed.
- `tools/bench/lowres.py` replays every recording at the small sizes and measures the distance to 720 lines; `samepics.py HEIGHTS` compares two builds byte for byte.

**A card that misreads multisampled depth (GitHub issue 1, 22 December 2026).** The lines on the RX 6600 and RX 6800 XT come from the driver, not from a broken card or its memory: a D32S8 image with two samples, read with `texelFetch`, gives one constant value
in rows 4 to 7 of each 8x8 block whose depth is flat enough to stay packed. In the recordings that value stands in 64 to 78 % of those rows of 21D21A00 and in 2 to 18 % of the others (RX 580: no such pattern). Neither view format lists (1.0.1), nor
`VK_IMAGE_LAYOUT_GENERAL` (1.0.2), nor driver 26.12.1 changed it. The port of God of War III traced the same on an RX 6600 and got rid of it with one sample (https://github.com/FelipePrado0/gow3_pc/issues/65).
- **MSAA OFF** now really means one sample (`ms_n` = 1): the engine's two-sample surfaces get images with one, which stands for both. Not faster in Corinth Sands at 1440p on the RTX 3080 (200 fps, ORIGINAL 207).
- `gpu/depth_test.cpp` tries each AMD card (the maker's own driver) at every start, about 0.1 s: two planes drawn and read back as in a frame. What reads wrongly gets one sample and the menu shows OFF for it. Navi 21 and Navi 23 get it even when the
  test passes, since the fault does not show at every start. The log says `depth test: ...`. The console's filter stays on for ORIGINAL.
- `KZ_DEPTH_TEST=0` leaves the test and the list out, `1` tries any card, `2` takes the card for an affected one. `KZ_DEPTH_FAULT=1` imitates the fault on any card. With it the RTX 3080 gives the players' lines from their recordings, and none with the test on.
- **Not confirmed on an AMD card.**

**RX 580: the colour copy of the depth is unpacked with its channels mixed up (GitHub issue 30; second fix, 22 December 2026, not yet confirmed on that card).** Not the RX 6600's fault, and not the 16-bit depth,
which was blamed first: 1.0.5 and 1.0.6 kept that as D32F on this card, and the player saw no change.
- The depth is copied into a B8G8R8A8 image (alpha = high byte, red = middle, green = low, blue = stencil). The programs read it with remap AA93, high middle low, through an image view with that order.
- Where the depth is nearly flat (under about 8 steps of 2^-24 per pixel at 1440p; there the image stays packed, DCC) the card then reads **high + middle - low** (mod 256) for the high byte. Found from the player's
  21D21A00 (distance made from the half-size depth) in 182256 and 182102: of 256 combinations of the four bytes this fits best, 63 % of the wrong pixels against 1.8 % for the median combination. It is what comes out when
  the unpacker takes alpha to be where the view puts it. Everything that is read in its own order (remap AAE4) is right on that card. AA93 is the only other order in 42 recordings, and only for this copy.
- The half-size depth made from it (1B837799E310AFCA) jumps about, mostly nearer than the wall: fog, beams and glows are hidden behind it, with thin right lines between.
- `vk.view_lists` (1.0.1, for the RX 6600, where it did not help) is what allows the texture units to read packed images. Whether the fault was there before it is not known.
- **Trap:** the final picture of a replayed F9 recording holds effect pictures from the player's card. Judge a replay by 219D5E00, with `--surfaces`, not by the last picture.
The way round: `vk.depth_ordered`. `surface_ordered` keeps a second copy with the bytes in the order the programs read, and the view has its own order. Third-generation GCN chips get it (list in `depth_order_choose`,
depth_test.cpp); other AMD cards with the maker's driver are tried at the start. Log: "depth test: copy of the depth read in another order: ..." and "gpu: the copy of the depth is kept in the order the programs read it".
`KZ_DEPTH_ORDER=0` or `1` decides by hand, `KZ_DEPTH_TEST=1` tries any card, `KZ_DEPTH_FAULT=3` imitates the fault. Two more passes a frame, on those cards only.
Checked on an RTX 3080 only: with the fault imitated the player's pictures come out (mean difference 6.9 -> 2.5 in 182256, 5.3 -> 2.2 in 182102), and with the fix as well every picture is the same as without the fault (78 of 78).
42 recordings with MSAA OFF and ORIGINAL are the same with and without the fix, 0 validation errors. `KZ_SHOT_DEPTH=1` makes `--surfaces` write the copy of the depth too (raw).
The 16-bit depth is D16 again on these cards. Its start-up test stays for any AMD card where it goes wrong; none is known (`KZ_D16`, `KZ_DEPTH_FAULT=2`).

**MSAA (GRAPHICS > MSAA, 16 December 2026).** ORIGINAL: the console's two samples and its quincunx filter, unchanged. 2X: the same samples, their plain mean (sharper). 4X, 8X: the engine's two-sample surfaces get
four or eight samples (`ms_n`, `ms_of`). OFF: one of the two samples is shown; as fast as 2X, because the lights need both.
- Half of the samples stand for each of the engine's two (`half_of` in glsl/common.glsl; 4X {0 2} {1 3}, 8X {0 3 4 5} {1 2 6 7}). Where a surface has to become texels again, colours are averaged over a half,
  depth and normals (two fp16 in four bytes) take the sample nearest to the engine's (`rep`, `Surface::pick`).
- **Lights**: the engine's programs read both samples of a pixel and write one result to both. Into a target with more than two samples they run once for every two samples (sample shading at 1/2) and read exactly those two
  (`Fp::pair`, from gl_SampleMaskIn), so each sample gets the light of what it shows. Position and interpolated values are taken in the middle of the pixel, as the programs expect.
- Grading works on the two halves, then the picture is their mean (TK_BOX) instead of the filter. Pixel counts are divided by n / 2. Sample masks are widened (`raised_mask`).
- Pipelines: the key carries SAMPLES_RAISED / SAMPLES_MORE; `pipelines.bin` keeps the plain form only, and a change prepares the others in the background (`pipelines_for`, some 3,100).
- Checked: ORIGINAL 80 pictures of 20 recordings at 720p and 1440p identical to the reference; 4X and 8X without validation errors; against a supersampled picture (2160p with 8X, scaled to 720p) the mean error at
  edges is 20.4 ORIGINAL, 18.9 OFF, 14.9 2X, 14.8 4X, 14.6 8X of 255. `KZ_MSAA=0,1,2,4,8` overrides.

**Four-sample surfaces** are drawn as surfaces of twice the size with one sample. The engine draws half-resolution particles alternately as 320x180 with four samples and as 640x360, into the same texels; converting
between both cost 50 passes and up to 9 ms of GPU time per frame at 2160p. Shading runs per sample, with the mip level of a pixel. Recorded frames changed by at most 8 of 255.

**The user interrupt** waits like a label until pictures drawn before it have reached the guest: its handler starts the post effect jobs, which read them.

### Shadow maps of their own size (SHADOW QUALITY, `KZ_SHADOWS=1024..4096`)
The engine draws every shadow into one 16-bit depth surface of at most 1024x1024 (C2D30000). `shadow_scale` (memory.h) draws it as a multiple of that, whatever the size of the picture; 0 keeps today's way. The same memory is also the depth of small pictures (640x360 and 320x180
for smoke and sparks, 256x256 in a match), which must keep the size of their colour. So a map is: 16 bits, one sample, as wide as a power of two and no colour beside it (`shadow_map`), and while the option is on, depth surfaces of another scale at the same address are other surfaces.
Before that rule a small picture got the map's surface, drew outside it and the graphics card reset ("device lost"). 2048 at 1440 lines gives the same pictures as AUTO, bit for bit.

## Speed
- Images are recycled. The engine writes up to 500 light probes of 8x8 texels per frame at new addresses; creating images for them caused most frames above 20 ms.
- Batches are submitted every 100 draws (`KZ_PIECE`), also inside a pass, so that the GPU works while the rest of the frame is read. Up to 32 are in flight.
- Command packets are handed over whole (`backend_methods`); fragment programs copied to new addresses are found by their first instruction; texture units remember what they were set to as long as no page has changed hands.
- A surface whose first or last page is shared with a buffer the engine writes is not loaded again for that: the bytes of those pages are compared (`unchanged`).
- While it waits for jobs the queue thread stays awake for up to 6 ms if there are 12 or more logical processors.
- Everything that decides how draws come out is exchanged between the two parts (`swap_context`), conditional rendering decided by the GPU (`predicate`) included: without it the vignette went missing in single frames.
- **The end of a frame is set aside** (gcm.cpp and state.cpp, "the end of a frame, set aside"). The last wait of a frame is for the post-effect jobs; behind it stand one draw that blends their
  result over the picture, the HUD, the flip, and then the whole next frame (some 70,000 command words, already written). The queue copies the commands up to the flip, lets them change only the
  registers (a second register set keeps theirs), and goes on with the next frame; they run with their own registers as soon as the job has replaced its jump word. The wait is recognised by the return
  that follows the jump word; other jobs write what follows their word themselves, so there it holds leftovers of an earlier frame. What the game can see keeps its order: labels, reports, the user
  interrupt and the read position (GET) of the next frame stay behind a gate until the part set aside has run, so the engine cannot reuse memory it reads. The part set aside runs first when the next
  frame draws into main memory (the jobs read it; the copy for the next post effects comes there every frame), touches a surface or texture that part uses, writes guest memory by a transfer, or needs a
  pixel count. An immediate flip waits for it too, and F9 captures do not start inside it. Corinth Sands without a limit: 1440p 120.4 -> 126 to 128 fps, 2160p 95.6 -> 108.7, 720p 126.4 -> 130.7.
  Now the queue waits about 3.15 ms per frame (1440p) for the job at C4DC that writes the commands of the second drawing pass, and the GPU's own work is 4.2 ms at 1440p.
  **The light probes are not what it waits for** (measured 2026-12-15): wws05 Gfx.LightProbes is 166 jobs of 3.4 us per frame, 1.0 ms from first to last, spread over all six task
  workers with 0.7 us between jobs; in the last 0.5 ms before C4DC is done they take 0.4 worker-ms. The wait is a serial chain: wws02 Particles.UpdateJob, then wws23 Anim.Skinning,
  wws04 Physics.Raycast and wws01 Particles.VertexJob, with 1 to 2.5 of the six workers busy (`KZ_TASK_WORKERS` 6, 8 and 10 measured the same). At 2160p the GPU is busy 95 % of
  the frame (8.8 of 9.3 ms), so there the limit is the GPU's own work. The next gains are in the generated code of those jobs (wws23 f_054c0, wws04 f_0c9c8 and f_06c58, wws01
  f_050f8 lead the task workers' profile) and in the GPU's passes, not in the light probes.
- **Depth surfaces stay in one layout on AMD cards** (20 December 2026; `vk.depth_general`, `image_layout` in vk.h, `Image::general`, `DEPTH_GENERAL` in a `TargetKey`; `KZ_DEPTH_GENERAL=0` or `1` decides otherwise). The engine draws to the depth surface and reads it as a texture in turn. With D32S8 the read goes through a converted copy (`U_MS_DEPTH_TO_TEXEL`), made twice a frame, and each time the image went from the attachment layout to the read-only one and back; AMD's driver packs the depth in blocks of 8x8 pixels while it is drawn to and unpacks it for reading. On an RX 6600 with driver 26.11.2 the second unpacking of a frame gave rows 4 to 7 of each packed block one constant value (STATUS.md). In `VK_IMAGE_LAYOUT_GENERAL` there is no such step. The renderer still tracks the three depth layouts for its own order of things; `image_layout` turns them into GENERAL for barriers, render passes and descriptors. Pictures are the same with and without it on NVIDIA; on AMD it has not been seen. The cost there is the packing itself, which saves the card memory traffic; not measured.
- **Images name the formats they are viewed in, on AMD cards** (20 December 2026; `vk.view_lists`, `image_create` in vk.cpp; `KZ_VIEW_LISTS=0` or `1` decides otherwise). A view in a second format is wanted for one thing: the same texels as sRGB. An image made with `VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT` alone may be viewed in every format of its size, and AMD's driver then has to unpack a compressed render target each time it becomes a texture. On an RX 6600 with driver 26.11.2 blocks of 8x4 pixels kept what the image held before the last draw (STATUS.md). With `VkImageFormatListCreateInfo` naming the plain and the sRGB format the image is an ordinary render target to the driver. Multisampled images are left as they were: the lights read one of them as two half floats in place. Where a single-sampled image is read that way (720p), the unit gets a copy made with `vkCmdCopyImage`, kept with the surface's crops until the surface changes (`surface_alias`). Pictures are the same with and without it on NVIDIA; on AMD it has not been seen.
- **Each operand has a limit of three bits** (23 December 2026; `Inst::src_prec`). Word 2 of a fragment instruction holds, from bit 19, three fields of three bits, one per operand: 0 none, 1 half, 2 -2 to 2, 3 -1 to 1, 4 0 to 1, 5 on both sides of `MAX x, 0` only and taken as no limit. The limit comes after |x| and before the sign. Until 1.0.8 they were read as three fields of two bits: 4 was lost, and 3 on the second operand became 2. In the game's 2,724 programs 402 instructions have a limit; read as two bits 85 of them make no sense (a limit on an operand that does not exist), read as three none. 209 programs gave other values. Seen: smoke and dust up to twice as opaque (issue 80), because their fade against the surface behind them, `alpha * |distance|` with limit 3, went to 2.
- **Constants are rounded to half precision by the translator** (18 December 2026). A write to a half register is rounded as `unpackHalf2x16(packHalf2x16(v))`. Where both values of a pair were constants the driver worked that out when it compiled, and the compiler of AMD's driver 26.12.1 (RX 6700 XT) lost the first value of the pair: a backdrop's constant colour (0.366, 0.345, 0.304) was drawn as (0, 0.345, 0), flat green. Most constant pairs begin with 0 (1,743 of 2,176 fragment modules have one), which hid it; 74 modules had one that does not, white (1, 1) among them. Now `to_half` and `from_half` in shader_fp.cpp round constants (to the nearest, ties to even: all pictures stay the same on NVIDIA), also through an operand's sign and absolute value and an instruction's scale and saturation, and a value that is worked out from constants in another way is packed behind the uniform that is always 0 (`guard`), so that no driver can evaluate the pack beforehand. `const_packs.py` finds none left with a first value other than 0. 1,802 fragment modules changed, so the driver's cache is of no use: `kShaderTranslator` (game_build.h) is written to `gpu/translator.txt` and the launcher has the shaders prepared again when it differs (17 s on an RTX 3080).
- **Every enabled colour target is written** (17 December 2026). RSX writes a target's output register (R0/H0, R2/H4, R3/H6, R4/H8) whenever the target is enabled and its colour mask is on, also when the program never writes that register; such a register reads 0. The sky of the G-buffer pass writes targets 1 to 3 only, so target 0, the albedo, gets 0 there each frame, and alpha 0 is what the stencil pass after it (`KIL` where albedo alpha <= 0.004) uses to leave the sky out of the lights. Without it the albedo of the sky kept whatever stood there earlier, which the lights then lit: pale striped buildings in the sky (Cableway Rooftops). In 52 recordings only that sky program is concerned. Pipeline lists from before get the missing target when they are read. `rsxreplay --seed EA,FILE` puts raw bytes into guest memory first, to replay with a surface as the live game had it.
- **Samples are read from the multisampled image** (`TK_MS`, `TK_MSD`; `KZ_MS_READ=0`: from a converted copy, as before). The light programs read the two samples of a pixel as neighbouring texels; where the place decides alone which
  sample that is (`TK_SAMPLES`), the shader fetches it from the surface itself. Depth comes as the three bytes the programs expect, rounded as a texture unit would. While shaders read it the depth image stays in the layout
  DEPTH_READ_ONLY_STENCIL_ATTACHMENT (the lights write only the stencil), until a draw changes it. Programs that use the stencil byte, filter, or run at 1280x720 still get the converted image. At 2160p the conversions took 1.2 ms.
  Since 23 December 2026 also where the depth is a 32-bit float and the driver is Mesa's (`vk.depth_direct`, `KZ_MS_DEPTH=0`: copies as before): the value is rounded to 24 bits as `depth24()` does, and the arithmetic is marked
  `NoContraction`, without which Mesa merged it with the program's own (20 to 40 pixels of a million one or two steps off). On a Steam Deck 2.2 of 20 ms of the GPU, 1.0 ms +- 0.2 a frame. AMD's own driver keeps the copies (depth_test.cpp).
- **Textures of up to 1 KB are compared, not watched** (23 December 2026; `KZ_SMALL_WATCH=0`: watched). The engine writes 100 to 360 light probes of 256 bytes into new memory in every frame. Protecting their pages, the fault of the next write
  and opening them again cost a Deck 1.1 ms a frame of the queue thread. Now they are taken like pages that change all the time (`hot`): compared once whenever the engine may have written.
- **Changes are tracked by channel** (`Surface::channels`): decals read the alpha of the surface whose colours they blend over; it was converted again for each of them (0.5 ms).
- **Surfaces that share memory** hand over their texels in one step and only the shared rectangle (`surface_prepare`, `KZ_STRAIGHT=0`: through the texel image).
- The post effects are in POST.md. With them on the GPU the end of a frame is not set aside any more: nothing waits for jobs there.
- **Depth and stencil apart**: a depth surface read as colours is converted to texels first. The lights change only its stencil, dozens of times a frame; the conversion is repeated for that only if the program uses the
  stencil byte (`FpInfo::tex_used`, found backwards from the outputs). `KZ_STENCIL_LAZY=0`: always. Otherwise only the changed rectangle is converted.
- **Uploads do not wait**: a texture that a batch in flight may read gets another image, so a batch begins without a barrier against earlier pixels.
- **Kept programs** (`fprog_get`): a draw whose program copy the engine has already given to something else uses what that address held at its last use (STATUS.md, 21 December 2026). `KZ_TEST_KEPT=1` takes every repeated program from there.
- **The frame label comes early** (`early_label`): it only says that memory may be used again, and all of it has been copied by then. Pixel counts wait for themselves (`report_wait`, hook 4FAA0). At most one frame ahead of the GPU.
- Indices are read in one AVX2 pass (byte order, restart index, range) and written to the ring in another: 0.65 -> 0.29 ms per frame. `draw()` per frame at 1440p is printed every 600 flips.

## Tests: `tests/rsx/run.sh`
Validation layers on. Results on an RTX 3080, driver 621.24:
- 15 scenes sent as command streams, 281 comparisons of guest memory with values worked out by hand, 0 failures. Repeated without
  dynamic state, without conditional rendering and with D32F depth: 0 failures.
- All 905 vertex and 2,724 fragment programs run on the GPU with random inputs and constants, compared with an independent evaluator
  (`tests/rsx/eval.cpp`): 843,307 components, 0 wrong. 5,393 components were undefined (NaN or infinity) and skipped.
- The comparison can fail: after flipping the sign of one operand it noticed 251 of 304 fragment and 162 of 181 vertex programs. The
  rest do not depend on that operand for the inputs tried.
- Six kinds of unsupported input stop the program.

What the tests found: NVIDIA's compiler removes `unpackHalf2x16(packHalf2x16(x))` and a conversion to fp16 and back, so half registers
were not rounded and 2,569 programs were wrong. The packed bits now pass through an XOR with a uniform that is always zero.

## In the game (validation on: 0 errors over 2,460 frames)
Menus, intro film, loading screen and the first level up to player control render. Compared with KILLZONE2_PS3.mp4 in the opening cutscene:
brightness correlation 0.94 to 0.995, mean colour within 5% in every channel, and within 3 levels of 255 in most 213x180 cells.
Open: the sheen on the soldier's back near 279.9 s is weaker than on the PS3 (42 49 53 against 56 65 71).

Cost: about 2 us of queue-thread time per draw in the game, 0.5 us in the synthetic benchmark. The queue thread idles about 80% of the time.
A quiet run of the cutscene gives 25 to 30 fps against the engine's 30, with 5% of frames above 50 to 70 ms. The null renderer shows the same dips
(24.7 fps in its worst 300 frames), so they come from the engine's PPU and SPU side, not from drawing.

`KZ_GPU_TRACE=1` logs transfers between surfaces and the guest; `KZ_GPU_PROFILE=seconds` samples the queue thread for ten seconds.

## Findings from the real command stream
- SHADER_WINDOW bit 12 set means the window position counts y from the bottom: the light programs compute 720 - y. Reversed, every light reads a
  mirrored G-buffer.
- Texture gamma applies after the remap. Light probes are stored as R, G, B, A bytes and remapped; decoding the stored channels leaves red linear
  and tints every dynamic object red.
- A depth range with clip limits 0 to 0.1 is used for the weapon.
- The G-buffer word is `y << 16 | x` in fp16: the programs swap red and blue on export, which fits A8R8G8B8 targets.
- Method 1FEC (shader packer) turns the colour output into sRGB before blending. The menu uses it, also with 32-bit outputs, and matches the PS3 recording.
- INFERRED: with a 32-bit output and blending off nothing is encoded. Only the movies, the pause backdrop and the held picture during loading are drawn that way.
  The recording proves it for the movies; it contains no pause screen.
- A jump to itself in the queue is a fence that a job overwrites later. The queue must go on serving page faults meanwhile.

## Assumptions not proven against hardware
| What | Used here |
|---|---|
| Sample order in memory, two-sample mode | texel 2x is the top left sample |
| Quincunx filter | 1/2 the centre sample, 1/8 each of the four corner samples around it |
| Polygon offset units | steps of 2^-24 |
| Normalised 16-bit and 11:11:10 vertices | divided by 32767 and 1023/511 |
| Rounding to fp16 | to nearest even (NVIDIA; AMD truncates in this instruction) |
| `0 * x = 0` | vertex programs only; tested where an operand can be infinite, not for infinite inputs |
| Colour varyings | not clamped |
| Polygon stipple | row y mod 32 from the top, highest bit leftmost; the engine fades between levels of detail with it. Read as whole numbers at fixed places (issue 44, docs/STATUS.md) |
| Clears | ignore the stencil write mask |
| Gamma on alpha, or on a remapped format other than A8R8G8B8 | stops with a message |
| X8 colour formats | alpha is not written |

## Not implemented (stops with a message)
B8 and G8B8 render targets, float depth, 16-bit YUV-style textures, signed and biased textures, texture borders, alpha kill, gamma on
formats without an sRGB twin, gaussian filter, mirror-once wrap modes, vertex textures, flat shading, two-sided colours, user clip planes,
line stipple and smoothing, point size attenuation, window offset and clip, fog input, branches in vertex programs, CAL/RET and bump-map opcodes.
State that is recorded without effect is listed when the program ends.

## Known risks
- **Scale above 1 with two-sample surfaces is wrong**: the deferred shaders address the two samples as neighbouring texels with fixed
  offsets, which no longer line up. Needs per-program handling.
- The command reader may touch data in the same page as a surface (logged as "next to a surface in the same page"); the page is then open until the next tick.
- While a surface is written back, its pages are briefly open; another thread reading the same surface in that moment could see old data.
- Memory mapped at two addresses is compared by hash, not protected. A surface there would be protected at one address only.
- A surface that reuses memory with another pitch or texel size forces a copy through guest memory and a wait. It is logged and counted.
- Surfaces are never freed. The engine uses a few dozen shapes; a game that kept inventing new ones would run out of video memory.
- A border colour other than black, transparent black or white becomes the nearest of them, with a log line.
- Only tested on one NVIDIA card.

`pipelines.bin`: version word, then records {marker, sizes, checksum, key, programs}. Opened so that only one running game writes it; damaged records are skipped and the file is rewritten. `KZ_GPU_CACHE=dir` uses another folder (tests do). `gpu/icons.cpp` replaces one HUD texture while keyboard and mouse are in use (INPUT.md).

## Draws with data at unmapped addresses
Reported 14 Dec 2026, about six seconds after RESTART SECTION from the floodgate checkpoint (Corinth River, Stahl Arms Warehouse), 2160p: "vertex array at unmapped IO offset 7FF19980". The register held `FFF19980`, which is what the engine's own
address calculation gives for main memory that is not mapped (page FFFF of the table, shifted), for example for data of a buffer that does not exist any more. It did not come again in repeated restarts, so which object it was is **not known**.
`draw()` now leaves out a draw whose vertices, indices, texture or program are not mapped and logs it ("draw left out") with all its arrays; the first dozen are described, then every thousandth. Look for that line when something is missing in the
picture. Clears, surfaces and transfers with such addresses still stop the game. A vertex array may start outside the mapped memory as long as the vertices that are used exist. Both are covered by the scene "bad addresses" in `tests/rsx`.
