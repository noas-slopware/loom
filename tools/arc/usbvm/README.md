# USB DAC driver VM test

Tests Loom ARC's USB DAC driver (`android/app/src/main/cpp/usbdac`, docs/arc-usb.md) without any real hardware:
the same C++ sources, built for Linux x86_64 with the same vendored libusb, play to an emulated USB Audio
Class device inside a throwaway QEMU/KVM guest, and the device side's capture is compared sample by sample
with what was played.

Nothing here touches the host's USB devices, ALSA, PipeWire or WirePlumber. The guest boots the host kernel
with the host root filesystem shared **read-only** over virtiofs, its own devtmpfs/sysfs/tmpfs, and QEMU runs
with `-nodefaults` (no network, no USB host controller, no audio backend). No sudo on the host: root is only
the guest's. The test binaries and gadget helpers refuse to run unless the kernel command line has
`usbvm.test=1`.

## The rig

- **Device side**: a configfs USB gadget with `f_uac2` (async, explicit feedback endpoint, feature unit with
  volume and mute) or `f_uac1` (adaptive), bound to `dummy_hcd`. Its ALSA capture card (`UAC2Gadget`,
  `UAC1Gadget`) is what a DAC would turn into sound; `usbdac-test record` saves it (see "Capture" for why not `arecord`).
- **Host side**: the guest's view of the same device on `dummy_hcd`'s root hub, driven by `usbdac-test`
  through `libusb_wrap_sys_device` on the opened `/dev/bus/usb/BBB/DDD` node, exactly the Android path.
- **dummy_hcd with isochronous transfers**: upstream `dummy_hcd` fails every isochronous URB ("We don't
  support isochronous"), so an audio gadget enumerates but no sample ever flows. `dummy_hcd-iso.patch` adds
  isochronous support (one packet per `urb->interval`, a timer tick being one microframe and a full-speed
  frame 8 ticks; OUT data goes into the gadget's queued request or is dropped as on a real bus; IN returns the
  queued request or a zero-length packet) and enables its iso endpoints. It also times the microframes from when the
  previous one started, not from when its handler ran: upstream re-arms the timer 125 us after the handler, so every
  microframe lasted 125 us plus the handler's latency and the bus ran slower than USB; and it counts each microframe once
  per iso endpoint (see "Bus clock"). `build-kmod.sh` fetches the running
  kernel's `dummy_hcd.c` (gregkh/linux tag of `uname -r`), applies the patch and builds it out of tree into
  `.tmp-usbvm/kmod/` against `/lib/modules/$(uname -r)/build`. It is only ever loaded inside the guest.
  The rig itself was checked with the guest's own `snd-usb-audio` + `aplay` (`rigproof.sh`): bit-identical.

## Files

| File | What |
|---|---|
| `run-vm.py <scenario> [args]` | boots the guest, streams its console, exits 0 when it prints `USBVM-RESULT PASS` |
| `guest-init.sh` | PID 1 in the guest: mounts, runs the scenario, powers off |
| `gadget.sh` | gadget helpers (load the iso `dummy_hcd`, set up `f_uac1`/`f_uac2`, unplug) |
| `uevent_wait.py` | waits for the device node on kernel uevents (no polling) |
| `dac.sh` | the driver scenario: gadget, `usbdac-test record`, `usbdac-test play`, then `usbdac-test check` |
| `descriptors.sh` | prints the gadgets' configuration descriptors (the JVM parser tests use them) |
| `rigproof.sh` | rig check without Loom code (`snd-usb-audio` + `aplay`) |
| `usbdac-test.cpp` | play/record/check tool around the app's driver; PRNG samples so every bit, LSBs included, counts |
| `build-host.sh`, `build-kmod.sh` | build `usbdac-test` (plus an AddressSanitizer build) and the iso `dummy_hcd` |
| `run-all.sh [filter]` | the whole matrix, with a summary |

Everything built or captured goes under `.tmp-usbvm/` (gitignored): `bin/`, `kmod/`, `logs/<scenario>.log`.

## Run

```
tools/usbvm/run-all.sh            # all scenarios, about 5 minutes
tools/usbvm/run-all.sh 05-        # one
```

Needs `/dev/kvm`, `qemu-system-x86_64`, `virtiofsd`, alsa-lib (headers and `libasound`), `amixer`/`aplay` (alsa-utils) and `python3` on the host
(the guest uses the host's binaries read-only), the kernel build headers and the compiler the kernel was built
with (clang here, `LLVM=1` is picked from the kernel config), and network once for the `dummy_hcd.c` download.

## What a scenario checks

`dac.sh <uac1|uac2> <high|full> <bytes per sample> <rates a+b+c> <async|adaptive> [track=RATE:BYTES:KIND:SEED:SECONDS ...] [pitch=N] [volume=L] [unplug=SEC]`

- Every track's wire image (`KIND` `int`, `float24`/`float16` as Android's FLAC decoder makes float, `dop`/`dcs`
  DSD) must appear in the capture bit for bit, in order. A same-format track must follow the previous one with
  no gap (gapless); after a format change (rate, depth, DSD framing) silence between them is allowed. 300 ms of
  silence precede the first track and 200 ms follow the last, so the capture handing over whole
  periods only ever costs silence.
- `RESULT` prints packets, average frames per packet, xruns (packets padded because the queue ran dry while
  playing), bus starvation (a completion with nothing else queued), isochronous errors, the feedback value
  against the nominal rate.
- `pitch=1001000` moves the gadget's `Capture Pitch` once streaming has started (u_audio resets it at stream
  start), so its feedback asks for 0.1 % more samples: the packet sizes must follow.
- `unplug=SEC` (AddressSanitizer build) clears the gadget's `UDC` mid-stream: the driver must report the loss
  exactly once, reap every transfer, join its thread and close cleanly; what was captured before must be exact.
- `volume=L` sets the DAC volume through the feature unit; the gadget's `PCM Capture Volume` shows it.
- Converted kinds (`sine`, `dsd`): the track goes through the app's MUSE library (`android/app/src/main/cpp/muse` with
  the vendored libsoxr) exactly as the app plans it for this DAC: rate by `muse::pickRate` over the playable rates,
  integers at the DAC's depth with TPDF dither, DSD to PCM. Resampled samples can't be compared bit for bit, so the
  checker measures each tone: its length in the capture (within 1 %), both channels' frequency (within 0.2 %, which
  would catch a wrong rate) and level (within 0.1 dB, DSD 0.5 dB). `cap=RATE` sets the capture's rate when the first
  track is converted.
- `realtime`: the bus must carry the audio in real time (wall clock within 15 % + 1.5 s of the audio's length), which
  proves packet scheduling per bInterval (13: f_uac1 at full speed, bInterval 4 = one packet per 8 ms).
- `startdelay=SEC` starts the host side that long after the capture (17 uses 1 s at 96 kHz: a capture that waits on the
  host must never fail); `trace` prints the kernel timeline (below); `arecord` uses `arecord` instead of the recorder,
  to show the failure described below.
- The scenario fails if the play tool, the recorder (overruns, read errors) or the checker fails.

## Capture: why the rig has its own recorder

A gadget's ALSA capture only moves while the host streams: `u_audio` advances the capture pointer in
`u_audio_iso_complete`, once per OUT packet, and nothing else. So the capture stalls before the host starts, between
formats and after an unplug, as a real DAC's input would. `arecord` reads with a blocking `read()`, and ALSA's
`wait_for_avail` (`sound/core/pcm_lib.c`) gives up after `max(100 ms, 1.1 x buffer)` with "capture read timeout (DMA or
IRQ trouble?)" and `-EIO`. `u_audio` caps the buffer at 64 KiB (`BUFF_SIZE_MAX = PAGE_SIZE * 16`), so that is 125 ms at
96 kHz 24-bit, 250 ms at 48 kHz 24-bit, 370 ms at 44.1 kHz 16-bit. `arecord` then stops, and everything after is lost.

Shown with `trace` (kprobes on `u_audio_start/stop_capture`, `u_audio_iso_complete`, `uac_pcm_trigger`,
`__snd_pcm_lib_xfer`'s return, `pcm_lib.c` dynamic debug), `arecord` and `startdelay`, 2 s tracks:

| Capture | Host starts after the capture | First OUT packet after `START` | Result |
|---|---|---|---|
| 96 kHz 24-bit (125 ms) | 50 ms | 63 ms | pass |
| 96 kHz 24-bit | 150 ms | none before the read | `read` = -5 at +128.9 ms, kernel "capture read timeout", 0 bytes captured |
| 48 kHz 24-bit (250 ms) | 150 ms | 181 ms | pass |
| 48 kHz 24-bit | 300 ms | none before the read | `read` = -5 at +254.4 ms, 0 bytes |
| recorder, 96 kHz 24-bit | 150 ms, 2 s | 212 ms, 2057 ms | pass, every frame |

The three behaviours the earlier notes only worked around are this one timeout:

- **EIO unless each track's audio was made after the DAC was set up.** Making the sources first moved the first packet
  later; once past the window, `arecord` failed. Sources are made up front again.
- **`| tee` made the unplug run capture nothing.** The unplug run uses the AddressSanitizer build, whose start (ASan
  runtime) put the host's stream start 173 to 347 ms after `arecord`'s `START` in four traced runs, against 250 ms at
  48 kHz 24-bit. Those runs wrote the play output to a file, no pipe, and two of the four still lost everything (stream
  start at 347 ms, `-EIO` at 253 ms; stream start at 252 ms, `-EIO` at 259 ms; 0 bytes each). With `| tee` all five
  traced runs failed (below), so the pipe adds a little to the start in this small sample, but the mechanism is the
  timeout either way: with the recorder the same scenario passes with `| tee`, which `dac.sh` uses again (with
  `PIPESTATUS`).
- **A 96 kHz-capable gadget kept failing scenario 16.** At 96 kHz the window is 125 ms, and the DSD scenario sets up the
  DSD to PCM and resampler chain before its first packet. In seven traced `arecord` runs on an idle host it stayed under
  the window (35 to 100 ms) and passed; the earlier failing log has the same signature as the sweep (`arecord` read
  error EIO, 0 bytes captured while the host side played all of it), and the window shrinks with the rate, so this one
  rests on that signature and the sweep rather than on a reproduction. Scenario 16 is back on the 96 kHz-capable DAC.

The fix is on the DAC side of the rig, where the misbehaviour was: `usbdac-test record` opens the capture non-blocking,
sleeps in `poll()` with no timeout on the PCM and a `signalfd`, reads what is there and stops on SIGINT after taking
the rest. It tells `dac.sh` through a fifo when it is capturing (or why it could not), so the host side starts only
then. A stall of any length costs nothing; an overrun (the recorder too slow) fails the scenario.

The tee case reproduced with `arecord`, `trace` and `unplug=2` five times in a row: the stream started 223 to 376 ms
after `START` and every run failed with `-EIO` 252 to 265 ms after it (the first data packet comes a few ms after
`u_audio_start_capture`). With the recorder the same scenario, `| tee` included, passes in the matrix.

## Bus clock

Two things made the emulated bus run at the wrong speed, both measured with `trace` (a kprobe on `dummy_timer` counts
the microframe ticks) against the packets the driver counted:

- Upstream `dummy_hcd` re-arms its timer 125 us after each tick's handler (`HRTIMER_MODE_REL`), so a microframe lasted
  125 us plus the handler's and the timer's latency: with an audio stream about 12 % slow (scenario 06 took 68.2 s for
  60.5 s of audio, 887 packets per second instead of 1000; 13 `ratio=1.116`). A real bus is never late. The patch keeps
  the next microframe's start (`next_tick`, `HRTIMER_MODE_ABS`): each tick is armed 125 us after the previous one
  started, a late tick is caught up at once, and after a stall of more than 8 ms (a descheduled vCPU) the bus restarts
  from now instead of bursting. Ticks: 7941 to 7970 per second over a run (8000 while streaming, idle gaps included).
- With the clock right, the bus was 3 % fast (1033 packets per second, `ratio=0.969`). The iso patch's per-endpoint wait
  was counted down once per urb visit, and when an urb completes `dummy_timer` restarts its walk and meets the
  endpoint's next urb in the same tick: one extra count per urb. Each endpoint now counts a tick once (`iso_tick`).
  Now 1000.8 packets per second and `ratio=1.000`.

## Host load

`run-vm.py` prints how long the guest's threads waited on the host's run queues during the scenario
(`/proc/<qemu>/task/*/schedstat`, second field, from the first `[dac]` line to the result): 4 to 21 ms per scenario
on an idle host.

Under load there are two classes, measured with the guest pinned to host CPUs 0 to 3 and one CPU hog per pinned CPU
started when the scenario starts (before that, a loaded guest does not even boot in minutes):

- **The capture timeout above.** `arecord` failed with EIO in all four loaded runs (03, 10, 13, 16: `read error: Input/output
  error`, 0 bytes), since everything before the first packet takes longer. This is what made the matrix fail under
  host load before; the recorder removes it.
- **A starved guest cannot move audio in real time, on either end.** With the qemu threads waiting 150 to 365 s on
  the run queues during 17 to 48 s scenarios, the recorder runs failed too, each with counters that show it: the host
  driver ran dry (16: `xruns=1158`, 10: `xruns=100`), the DAC side could not keep up (03: the recorder's `overrun after
  592224 frames`), or the bus fell behind wall time (13: `ratio=3.350`, `REALTIME FAIL`; the bus restarts from now
  after a stall over 8 ms rather than bursting). The driver, MUSE and the DAC's recorder all run inside the starved
  guest, so this is a limit of the setup, the same as a phone whose CPU is taken away, not a bug to fix in the rig.

So run the matrix alone (`run-all.sh` on an otherwise quiet host): it passes 17/17 with no xruns.
