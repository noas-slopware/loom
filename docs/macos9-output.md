# Loom Legacy: playing on the Mac itself

This Mac as a Roon zone. Measured on 2026-12-30 in the emulated G3 with Mac OS 9.2.2 and Sound Manager 3.7.1. Protocol facts are
from raat-endpoint's `RAAT-PROTOCOL.md` (section numbers below).

It is raat-endpoint, the library the other frontends' daemon uses, compiled into the application, unchanged. `src/daemon2/raat-os9/`
is the layer for Mac OS 9 below it. `RaatEndpointManager2` starts and stops it, as on Linux.

## How

- **One thread.** All of the library runs on the application's own, on `base::Loop`. `Net.cpp` gives it sockets and `epoll` over Open
  Transport, `Loop.cpp` its timers.
- **The output** (`Output.cpp`): eight `bufferCmd` buffers of 1024 frames, each followed by a `callBackCmd`. The callback runs at
  interrupt time: it copies from the ring, swaps the bytes (the wire is little-endian) and queues the buffer again. No memory calls,
  no Lua, no floating point.
- **The lock** between the library and the callback never waits. When the callback finds it taken, it leaves its work behind, and
  the unlock does it.
- **The clock** (13.7) counts the frames that were played, smoothed over the callbacks, with `UpTime`. It carries over to the next
  set-up of the same device.
- **Formats**: the rates come from the output that is chosen in the Sound control panel (`siSampleRateAvailable`), always 16 bits and stereo. The Server converts.
- **Settings**: Preferences: Audio has a switch, off at first, and the name. "Play on This Mac" in the Zone menu is the same switch.
  Without a name of its own the zone is "Loom (<the Mac's name in File Sharing>)". Like any device it has to be enabled in Roon once.

## What was checked

| What | Result |
|---|---|
| The library on 32-bit big-endian PowerPC (Linux) | its own tests 44 of 44; answers to recorded sessions of a real Server 115 of 115, as on x86 |
| Music in the emulated G3, sent as a real Server sends it | 24.9 s arrive bit for bit at the sound card, without a gap |
| The application blocked for 4 s meanwhile | no gap either |
| Pause and resume, another track, another set-up, a Server that vanishes and comes back | each starts with its first sample, the clock goes on |
| Being found, on an Ethernet of the emulator's own | joins 239.255.90.90 and leaves it at the end, announces itself there and to the subnet, answers a Server's question in 1 to 5 ms |
| Another address in the TCP/IP control panel, by hand and back to DHCP | Open Transport closes every socket and loads TCP/IP anew; the zone starts again on the new address 2.3 s after it left the old one, announces itself and takes connections. Loom itself connects to its Server again |

## Limits

- A menu held for more than about 5 s leaves a gap; after 10 s the Server drops the connection and has to find the zone again. The
  Server keeps up to 5.4 s in flight (14.3).
- Grouping with other zones needs `sync` and drift correction, which raat-endpoint only records so far.

## Not checked

- A Mac with two outputs, such as a USB DAC next to the built-in one: the emulator has only one.
- A real Server: every test here used a made-up one or recorded sessions.
- A DHCP server that hands out another address while Loom runs.
- A real Mac: its built-in output's rates, whether the volume leaves the samples alone, and the load on a G3.
