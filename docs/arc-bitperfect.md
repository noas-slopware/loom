# Loom ARC on Android: bit-perfect output on the built-in DAC

For digital audio players (DAPs): Android devices with a good DAC inside. ARC resamples everything to the rate Android
calls native, so such a player never sees the file's own rate. "Bit-perfect output" (Settings, Playback) hands every
file over at its own rate and depth. External DACs have their own path, the USB driver (`arc-usb.md`), which comes first
when a DAC is connected.

## What it does

- An `AudioTrack` at the stream's rate with 16, 24 or 32-bit integers. 24 and 32-bit tracks exist since Android 12
  (API 31); before that 24-bit goes as float, which holds it exactly, and 32-bit takes the ordinary way.
- No MUSE, no volume leveling, and not Media3's 20 ms fade-in (`DefaultAudioSink.maybeRampUpVolume`). Spatial audio is
  asked to stay out.
- Tracks in the same format are gapless. Another format plays out what is queued, releases the track, and only then
  opens the next one, so the DAC never sees two rates at once. That leaves a short gap.
- Lossy files go out as the decoder's float at the file's rate. DSD is converted to PCM and takes the ordinary way.
- It applies to the device's own outputs: speaker, headphone jack, line and digital out. Bluetooth, USB, HDMI and cars
  keep MUSE.
- A format Android refuses plays the ordinary way, and the signal path says so.

## What it claims

Loom ARC can only see what it hands over. Android's public API doesn't say what happens next:

- AOSP sends ordinary stereo PCM up to its maximum mixer rate to the mixer, even where the device lists a direct output for
  the format (`AudioPolicyManager::openDirectOutput` returns early unless the app asked for `AUDIO_OUTPUT_FLAG_DIRECT`,
  which an app can't). So `AudioTrack.isDirectPlaybackSupported` proves nothing and isn't asked.
- DAP makers patch this part of Android so their DAC follows the rate an app opens. They don't document it.
- Android 14's bit-perfect mixer mode is for USB devices only.

The signal path therefore says "Sent unchanged at source rate" and adds the rate Android reports for its output once
sound comes out (`AudioTrack.getNativeOutputSampleRate`). It never says "bit-perfect" for the built-in DAC. A phone will
usually report 48 kHz and resample.

## Code

`player/direct/BuiltinPort.kt` is the track, as a `DacPort`, so `UsbRoutingAudioSink` drives it like a USB DAC (draining,
gapless reuse, seeking, changing outputs). `BuiltinOutput.kt` holds the switch and the route. `BuiltinOutputTest` compares
every byte and format that reaches the AudioTrack layer with the decoder's output.

Measured on an Android 17 emulator with a real Core (debug build, `OutputCapture`): a 96/24 FLAC went out as 96 kHz packed
24-bit and a 44.1/16 one as 44.1 kHz 16-bit, and every sample equals what arcd decodes from the same files, from the
first frame, across a seek, a pause and the rate change. No real DAP has been tested.
