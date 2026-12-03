# Native Wii U save quotas and Cemu

## Native API path

The locally dumped Wii U system libraries contain several revisions of
`nn_save.rpl`. In system title `000500101000400A`, the exports
`SAVECheckSaveDirRequiredUpdate` and `SAVEUpdateSaveDir` are at image
addresses `0x02006824` and `0x020068b4`. These are addresses in the RPL
image before dynamic relocation.

The check wrapper passes two caller-provided outputs, the running title ID
from `OSGetTitleID`, and a device value resolved by nn_save to
`ACPCheckSaveDirRequiredUpdate`. The update wrapper resolves the device and
calls `ACPUpdateSaveDir` for the running title. Relocations identify both ACP
imports. These exports do not take a path, a per-account selector, or the
desired quota directly. The mounted quota must be observed independently
after calling them. The older system title `0005001010004009` in the same
dump does not export either update function.

The converter's growth sequence checks the mounted account or common quota,
estimates the space needed for the pending file, updates the matching
`account_save_size` or `common_save_size` field in the title metadata, and
uses the nn_save check and update calls. A journal in the title's common
save records the intended transition. Growth should be confirmed by
re-reading the mounted quota. The same title's account and common data must
stay separate. A newer base can declare a higher quota than a pending
journal requests, and the journal must never lower that declaration.

A quota update and a flush serve different purposes. Updating can expand
the mounted allocation. Flushing commits changes that already fit.
Applications should account for the final file length when reserving room
for a direct write or resize. Retrying a quota-limited write after a flush
alone may still return ENOSPC.

## Observed on USB hardware

For 3DS HOME, the hardware log mounted `/vol/save` from
`/vol/acp_usb/usr/save/00050000/3d008f02/user/`.

- The first captured run began with an 8 MiB account quota and attempted
  growth to 12 MiB. Native check and update returned success, and writes
  continued.
- The next run reported `needed=1` and 16,842,752 bytes of temporary space
  for a 12 MiB target. Native update returned success about 2.8 seconds
  later. Subsequent activity requested growth from 12 MiB to 24 MiB.
- In a separate run, native check returned `needed=0` for the 24 MiB target.
  HOME still logged direct write failures with errno 28 and later crashed
  in the audio thread with shader compilation disabled. A successful
  check or update did not establish that a particular guest write
  succeeded. The allocator crash remains a separate investigation.

- A later full reinstall reset the declared account quota while keeping the
  existing save allocation. Replaying the pending request then reached
  `ACPCheckSaveDirRequiredUpdate` with a requested quota below the mounted
  quota. ACP logged that mismatch and raised Wii U error 160-2706. Recovery
  must floor the requested metadata at the live allocation before entering
  ACP and skip the resize call when the mounted allocation already meets
  the request.

- After the 18:18 build reproduced 160-2706, a read-only FTP inspection
  found one USB account save directory (`80000001`) plus `common`. The
  installed title's metadata declared a 24 MiB account quota, but the
  separate save metadata still declared 8 MiB. Both declared 16 MiB for
  common storage and zero BOSS quotas. This explains why checking the
  title XML alone is insufficient. Which metadata ACP consults at each
  step remains to be verified on hardware.

- A backed-up repair raised only the save metadata account declaration
  from 8 MiB to 24 MiB, matching the installed title and journal. On the
  next hardware launch of the same 18:18 RPX, ACP reported a pending
  update and successfully applied 24 MiB. HOME reached frame 1,800 with
  successful flushes. The next growth request reached 28 MiB in title
  metadata while the save copy remained at 24 MiB. ACP repeatedly returned
  `needed=0` and the journal stayed pending. The next build stages the
  same monotonic request in both copies and leaves the journal intact
  until the mounted allocation confirms it.

- The 18:55 hardware build recovered the pending 28 MiB allocation after
  reinstall reset both declarations to 8 MiB. It staged the save copy,
  logged `needed=1` and `native update=0`, wrote all 5,045,760 bytes of
  HOME's `CacheD.dat`, flushed successfully, and continued rendering.
  Read-only FTP confirmed both account declarations at 28 MiB and the
  cleared journal. Both shader compiler diagnostics were still disabled
  for this run.

- A clean exit and restart of the 18:55 build with pixel compilation
  enabled logged 130 successful pixel compiles and continued drawing
  through frame 1,108. This capture recorded no vertex compile starts.

- A debugger-triggered relaunch of the same 18:55 RPX with both shader
  compilers enabled built five missing vertex shaders on hardware.
  The first was `1b3e7ffc6072235e`, the key seen before an earlier
  allocator crash. It compiled in 288 ms. HOME then presented 120
  frames in 2,000 ms, with a maximum gap of 18,144 µs in that sample.
  The player also reported 60 FPS.

The logs establish what the nn_save wrapper requested and what the title
observed. They do not establish the internal ACP migration algorithm or
what initially corrupted the heap.

## Cemu coverage

In the local Cemu source, `nn_save.cpp` builds account/common paths using
the virtual save tree. The IOSU FSA implementation returns success from
`FSAProcessCmd_flushQuota` without performing quota work. This checkout
does not export `SAVECheckSaveDirRequiredUpdate` or `SAVEUpdateSaveDir`.
Cemu startup logs classified the tested save paths as directories with
zero reported quota, so the converter's quota path was bypassed. A Cemu
boot tests title startup and file contents. Real hardware is needed to
verify quota expansion, temporary storage pressure, and recovery after
power loss.
