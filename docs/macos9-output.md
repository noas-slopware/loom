# Loom Legacy: playing on the Mac itself

A study of stage 4: this Mac as a Roon zone. Measured on 2026-12-30 in the emulated G3 with Mac OS 9.2.2 and Sound Manager
3.7.1; protocol facts are from raat-endpoint's `RAAT-PROTOCOL.md` (section numbers below).

## Verdict

Feasible with raat-endpoint, the library the other frontends' daemon uses, compiled into the application. What it needs is a
layer for Mac OS 9 below it, not changes to the protocol code.

## What was checked

| Question | Answer |
|---|---|
| Does the library compile? | Lua and cJSON: all 34 files as they are (197 KB of code). The other 15 files miss `epoll`, BSD sockets, threads and ALSA. |
| Does sound go on while a menu is held down? | Yes, if it is queued from the Sound Manager's callback. With the application blocked for 4 s: 87 callbacks, 86 expected, no gap. |
| Is there enough music to play meanwhile? | The Core keeps up to 5.4 s in flight (14.3) and drops a connection after 10 s of silence (4). |
| Which formats? | `GetSoundOutputInfo` tells the rates, sizes and channels of the output. They go to the Core as they are, and it converts. The header's rate is 16.16 fixed point, so 65.5 kHz is the limit. |
| Can it be tested without a Mac? | Playback yes, with QEMU's USB sound card and its `wav` backend. That card runs at 48 kHz and scales the volume, so whether samples arrive unchanged can only be seen on a real Mac. |

## How

- **Everything of the library on the application's one thread**, on `base::Loop`: a small layer gives it the socket, `epoll`
  and timer calls it uses, over Open Transport. The mutexes become short stretches with interrupts for the callback held off,
  or go away where one side only writes and the other only reads.
- **The output**: `bufferCmd` and `callBackCmd` pairs, at least four buffers of 2048 frames. The callback runs at interrupt
  time: it copies from the ring, swaps the bytes (the wire is little-endian) and queues the next one. No memory calls, no Lua.
  `SndPlayDoubleBuffer` isn't in CarbonLib.
- **The clock** (13.7): frames handed over minus the queue, smoothed between callbacks with `Microseconds`. It starts at 0
  with the output and carries over to the next setup of the same device.
- **The first buffer** came late once (39 ms of silence at the start), so the output starts with silence at setup, before the
  first `start`, as raat-endpoint does anyway.
- **Settings**: a switch, off at first, and the output's name, as in the other frontends' zone settings.

## Open

- A menu held for more than 10 s drops the zone, and one held for more than about 5 s leaves a gap. Reading the network from
  Open Transport's notifier into a larger buffer would cure the gap, not the dropped connection. First see whether it matters.
- The Core asks for the clock every 2 s in bursts of three. Not answered while a menu is held; it copes with lost answers,
  but for how long is not known.
- Grouping with other zones needs `sync` and drift correction, which raat-endpoint only records so far.
- Speed on a real G3, and the built-in output's rates (the emulator has none).
