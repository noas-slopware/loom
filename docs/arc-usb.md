# USB DAC driver: what ARC does, what Loom ARC does

Roon ARC 1.88 for Android has a setting **Enable USB Driver** (BETA). With it on, ARC plays to a USB DAC
itself, through libusb on the file descriptor Android hands out, past Android's mixer and resampler.
Loom ARC does the same (this document, `android/app/src/main/cpp/usbdac`, `player/usb`).

Tags: **[app]** learned by studying the Core and the ARC app (ARC 1.88), **[inf]** inferred, **[impl]** our choice
(what Loom ARC does).

## 1. Where it lives in ARC

- `lib/<abi>/libusb1.0.so`: libusb, a separate shared library; `libplaybackengine_wrappers.so` lists it as
  `NEEDED` [app]. Version not read.
- `libplaybackengine_wrappers.so`: the driver. Log tags `[usbaudiodriver]` (USB Audio Class layer) and
  `[output/usb]` (RAAT output plugin `android-usb::output`), volume plugin `android-usb::volume`, C entry
  points `RAAT__usb_device_new/stream/end_stream/get_supported_formats/get_delay_ns/set_volume/get_volume/
  set_mute/get_mute/join_teardown/delete`, `RAAT__pack_dop_samples`, `RAAT__pack_dcs_samples` [app].
- `libplaybackengine_api.so` (Rust): `pbe_usb_attach`, `pbe_usb_detach`, `pbe_usb_set_lost_callback`,
  threads `pbe-usb-poll`, `pbe-usb-events` [app]. Used by `UsbPermissionManager` below, which 1.88 does not
  wire up yet [app].
- Java (`com.roonlabs.playbackengine`): `USBManager` (live: `PlaybackenginePlugin` creates it and routes the
  method channel calls `configureUSBAudio`, `detectUSBAudioDevices`, `requestUSBAudioPermission`,
  `openUSBDevice`, `closeUSBDevice`, `getUSBAudioDeviceInformation`, `logUSBDevices`) and a newer
  `UsbPermissionManager`/`EngineUsbPort`/`UsbLink` path that hands a duplicated fd to the Rust engine,
  present but not referenced by the plugin [app].
- Dart: `PreferencesManager` fields `enableUSBDriver_Android` (bool), `dsdPlaybackStrategy` (int),
  `usbDeviceVolumeLevelTable_Android` (string) [app]; `PlaybackEngineWrapper._getRAATConfig`,
  `_doUseAndroidUSBDriver`, `_updateUSBDeviceID`; `Transport._reconfigureRAAT` [app].

## 2. Settings and texts

- Settings > PLAYBACK: **Volume leveling**, **DSD Playback Strategy**, **Enable USB Driver** with a **BETA**
  label (`betaLabel`), Android only (settings item id `enable_usb_driver_android`) [app].
- DSD Playback Strategy, USB list (`_dsdPlaybackStrategyItemsAndroidUSB`): **DSD over PCM v1.0 (DoP)**
  (`DsdPlaybackStrategy.dop`) and **Initial dCS method** (`DsdPlaybackStrategy.dcs`). The general formatter
  also knows **Convert to PCM** [app].
- Toggling the setting logs "changed enable usbandroid setting;" and reconfigures RAAT (`_reconfigureRAAT`)
  [app].
- Error text: **Error communicating with USB DAC** (`errorOpeningUSBDAC`) [app].
- Device info drawer (DSP tab): protocol label **USB Audio 1.0** / **USB Audio 2.0** (`usbAudioOne`,
  `usbAudioTwo`; `usbAudioThree` also says "USB Audio 2.0"), **Max DSD sample rate** dropdown, the output
  type `usbdac` shows as **USB Output** [app].
- Signal path texts around DSD: "DSD content is being encapsulated losslessly within a PCM stream as part of
  the communication with your DAC.", "Audio is being converted from DSD to PCM." [app].

## 3. Finding the DAC and permission (USBManager)

- Manifest: `MANAGE_USB` permission, `android.hardware.usb.host`, `USB_DEVICE_ATTACHED` intent filter on
  the main activity with `@xml/usb_device_filter`: 4537 `<usb-device vendor-id product-id>` entries [app].
- A device is a USB audio device when one of its interfaces is class 1 (Audio), subclass 1 (Control) or
  2 (Streaming), protocol 0 (UAC1) or 0x20 (UAC2). UAC3 (0x30) is not accepted (`USBManager`
  `_detectUSBAudioDevices`; `UsbPermissionManager.isUsbAudioDevice` checks Streaming only) [app].
- Permission states per device name: `no`, `requesting`, `granted`, `rejected`, `open`, `error` [app].
  `requestPermission` only asks when the state is `no`, through `UsbManager.requestPermission` with a
  broadcast `PendingIntent` for `com.roonlabs.playbackengine.USB_PERMISSION`, flags `FLAG_MUTABLE`
  (33554432) [app]. A refusal stays `rejected` until the device is detached [app].
- Receiver registered `RECEIVER_NOT_EXPORTED` (flag 4) for the permission action, `USB_DEVICE_ATTACHED`,
  `USB_DEVICE_DETACHED`; detach closes the `UsbDeviceConnection` and forgets the device [app].
- `openUSBDevice` returns `UsbDeviceConnection.getFileDescriptor()`; Dart builds the engine config with it;
  if it is not a valid fd it logs "...; reverting to 'default' plugins" and plays to Android's output [app].
- Device info sent to Dart: `deviceId` "vid:pid", name, `type: usbdac`, vendor/product ids, manufacturer,
  "device audio protocol" 1/2/3 [app].

## 4. Engine configuration (`_getRAATConfig`)

```
{ "unique_id": "...",
  "output": { "type": "android-usb", "device": "fd:<n>", "dsd_mode": "dop",
              "initial_volume_level": <stored level or 0.6>, "app": "roon arc" },
  "volume": { "type": "android-usb", "device": "fd:<n>" },
  "transport": { "type": "...", "app": "roon arc" } }
```
[app] (`_getRAATConfig`; `_reconfigureRAAT` substitutes the DSD strategy for "dop").
The engine accepts `dsd_mode` values `dop`, `dcs`, `native`, `native_or_dop`, `dop_or_native`,
`native_or_dcs`, `dcs_or_native`, and output options `max_dsd_rate`, `max_pcm_rate`, `force_max_volume`,
`preferred buffer duration`, `resync delay` [app]. Dart does not set `force_max_volume` [app], so it is off
[inf]. `initial_volume_level` is the device's entry in `usbDeviceVolumeLevelTable_Android`, 0.6 when there
is none [app]; the table is updated on `usbDeviceVolumeLevelTableChanged` [app].

## 5. The driver (`[usbaudiodriver]`)

- libusb setup: `libusb_set_option(LIBUSB_OPTION_NO_DEVICE_DISCOVERY)`, `libusb_init`,
  `libusb_wrap_sys_device(fd)` [app]. No bus scan, no root.
- Reads and logs the device and active configuration descriptors (every field of the device, interface,
  endpoint, AC header, input/output terminal, feature unit, clock source/selector and AS general/format
  descriptors) [app].
- Finds a control interface and a streaming interface for UAC 1.0, else UAC 2.0 ("couldn't find an
  interface that supports USB Audio 1.0 or 2.0") [app]. Detaches the kernel driver from both and claims
  them [app].
- Only stereo: "input terminal does not support stereo output" [app].
- Alt setting: walks the streaming alt settings and keeps "the widest iface so far" [app], i.e. the largest
  sample size, padding narrower sources [inf].
- Endpoints: classifies the data endpoint as async ("got async data ep ... sync address"), adaptive,
  synchronous, or "weird (synctype=0)"; an async endpoint's feedback endpoint ("got fb ep") runs a feedback
  loop ("starting feedback loop"; "skipping feedback loop, sync_address=%d" when there is none) [app].
- UAC2 rates: "Got Sample Rates from Clock Source" (RANGE request); a clock selector is followed; the rate is
  set with CUR and read back ("asked for sample rate %d but got %d"), the clock's validity is read
  (`CS_CLOCK_VALID_CONTROL`) [app]. UAC1: per alt-setting `tSamFreq` lists or ranges, rate set on the
  endpoint [app].
- Formats offered to the engine: "supports PCM format %d/%d/%d" and "supports DSD format %d/%d/%d
  (Encapsulated)" [app]: DSD to the USB driver is always DoP or dCS framing, never native [inf]. The DSP
  planner must keep sample rate and channels ("DSP is not allowed to change sample rate/channels") and
  produce "DSD or integer PCM" [app]: no resampling, integer samples.
- DoP (`RAAT__pack_dop_samples`): per output frame two DSD bytes per channel, input laid out
  channel-interleaved byte by byte ([L0 R0 L1 R1]); each 24-bit little-endian word is
  marker | older byte | newer byte, marker 0x05 / 0xFA alternating per frame, the phase carried across calls
  [app]. dCS (`RAAT__pack_dcs_samples`): the same layout with a constant marker 0xAA [app].
- Volume: "found a (UAC2) feature unit connected to our input terminal"; counts UAC1/UAC2 volume and mute
  controls, reads min/max/res (UAC1 GET_MIN/MAX/RES, UAC2 RANGE), "volume control is host controllable",
  `set_volume`, `set_mute`, `refresh_volume_mute` [app]. Volume plugin status
  `VOLUME_NOT_SUPPORTED` exists for DACs without one [app].
- Unplug: a device-lost thread ("quit usb_output_thread due to device lost"); the Java side drops the
  device on `USB_DEVICE_DETACHED` [app]; Dart falls back to the default output on the next RAAT config [inf].
- While USB plays, `RAATAudio` keeps a silent track playing on Android's output (`ForegroundSilence`,
  `raatStartForegroundUSB`), which holds audio focus and the foreground state [app].

## 6. Loom ARC

### Native driver [impl]

- `android/app/src/main/cpp/libusb`: libusb 1.0.30 sources, unmodified, built by the NDK into
  `libusb1.0.so` (ARC's name). `cpp/usbdac`: `uac_desc` (descriptor parser), `pcm_pack.h` (sample packing,
  DoP/dCS), `usbdac` (the driver), `usbdac_jni` (JNI for `UsbDacNative`), built into `libarcusb.so`.
- Open: `libusb_init_context` with `NO_DEVICE_DISCOVERY`, `libusb_wrap_sys_device(fd)`, full
  configuration descriptor by GET_DESCRIPTOR, kernel driver detached from the control and streaming
  interfaces (given back on close), interfaces claimed. One event thread blocks in `libusb_handle_events`
  (priority -19 where allowed); everything else is event driven: transfer callbacks, condition variables.
- UAC1 and UAC2: terminals, feature units, clock source/selector/multiplier, AS general/format type I,
  data endpoint with sync type, explicit feedback endpoint (usage type or UAC1 `bSynchAddress`). UAC2 rates
  from the clock source's RANGE (discrete and continuous ranges, stepped), UAC1 from the alt setting.
- Alt setting for a stream: channels equal, rate listed, depth that holds the source; exact depth first,
  else the smallest wider one (ARC takes the widest: both pad, so both are bit-transparent; the closest fit
  uses less bus bandwidth). Never narrower for a bit-perfect stream: a 32-bit source on a 24-bit DAC goes through MUSE (TPDF dither to 24 bits) to the DAC.
- Setup per format: alt 0; UAC2 clock CUR then read back (0 = unreadable, accepted as Linux does; another
  rate is an error), clock validity; alt N; UAC1 sampling frequency on the endpoint after alt N.
- Streaming: 8 isochronous transfers of 4 ms each on the bus. High speed counts microframes, full speed
  frames, and the endpoint is served every 2^(bInterval-1) of them (usbfs takes the interval from the
  descriptor). Packet sizes come from an exact nominal accumulator, or from the feedback value when there
  is one: 3-byte 10.14 or 4-byte 16.16, per frame or per packet, normalised the way Linux snd-usb-audio
  does (power-of-two shift found once against the nominal rate), accepted within ±12.5 %.
- Samples: integer PCM copied as is (left-justified into a wider slot, zeros below); float from MediaCodec
  turned back into the source's integers (`lrint(f * 2^(bits-1))`, exact for 16/24-bit because Android's
  FLAC decoder makes the float as `int << (32-bits) / 2^31`; FLAC itself now comes as integers from
  libFLAC, so this is for other codecs and the FLAC fallback); DSD as DoP or dCS words. Silence while
  starved: zeros, or the DSD idle pattern 0x69 inside DoP/dCS framing.
- Ring of wire-format frames (250 ms), single producer (the sink) and single consumer (the callbacks).
  Starts once a full bus load is queued (or at end of stream). Pause lets the packets in flight finish and
  keeps what is queued, so resume continues sample-exact (VM-tested); flush (seek) cancels the newest
  transfers first and drops the queue, so the DAC hears the old stream up to a point and then the new one with
  nothing out of order (VM-tested); a format change waits until everything played, then sets up again.
  Same-format track changes never stop the stream (gapless). Position re-anchors on Media3's item
  discontinuities as DefaultAudioSink does.
- Unplug: a transfer or submit reporting `NO_DEVICE` marks the device lost once and calls the lost listener;
  all transfers are reaped and the event thread joined on close, even after an unplug.
- Volume: the feature unit fed by the streaming input terminal, master channel or every channel; level
  0..1 linear in dB between min and max, rounded to the resolution. A DAC without one has fixed volume.

### Android side [impl]

- `UsbDacManager` (ARC's USBManager/UsbPermissionManager): same device test (Audio/Streaming, protocol 0x00
  or 0x20), same permission states, `requestPermission` with a mutable broadcast `PendingIntent`, receiver not
  exported, open on an engine thread, close on detach/lost/setting off, attachment generations so a late
  "lost" from an old attachment is ignored. Manifest: `usb.host` (not required), `USB_DEVICE_ATTACHED` on
  the main activity with a class filter (`<usb-device class="1" subclass="2">`) instead of ARC's 4537 ids.
- Settings (PLAYBACK): **DSD Playback Strategy** (DoP / Initial dCS method), **Enable USB Driver** with
  **BETA**, and a status line (DAC name and USB Audio version, waiting for access, access denied, no DAC,
  "Error communicating with USB DAC: ..."). DAC volume per device (`vvvv:pppp`), 0.6 when new (ARC).
- Media3: `UsbRoutingAudioSink` in `ArcRenderersFactory`, ahead of Media3's `DefaultAudioSink`, which can't
  be the USB path (it always converts PCM to 16-bit or float). FLAC (libFLAC, docs/arc-protocol.md 15a)
  and ALAC (Apple's decoder) reach the sink as integers at the stream's depth from their own renderers. For
  what still goes through MediaCodec, the sink reports float as directly supported while a DAC is on, so the
  decoder gives float instead of truncating 24-bit to 16, and the MediaCodec renderer reports the stream's
  integer depth to the sink (`SourceDepth`); FLAC only takes that path when libarcflac is missing.
  Encoder delay/padding trimmed with Media3's `TrimmingAudioProcessor`; mono doubled for a stereo DAC.
  Streams the DAC can't take as is are converted for it by MUSE (below). Unplug or the setting turned off mid-stream:
  the next buffer goes to the default sink; a DAC plugged in mid-stream takes over from the next buffer.
- Buffer boundaries on the default output: DefaultAudioSink may take part of a buffer, return false and then
  requires that same buffer back (`checkArgument(inputBuffer == null || buffer == inputBuffer)`); a new
  configuration meanwhile would also apply to the rest of that buffer. So the sink tracks the buffer
  DefaultAudioSink holds and the time it was first handed with, and every switch (a DAC, MUSE turned on or
  off, new MUSE settings, the next item) waits until DefaultAudioSink took all of it. Before this, turning
  Crossfeed on mid-track while a 44.1/16 FLAC played straight to DefaultAudioSink handed it MUSE's output
  buffer instead and crashed (IllegalArgumentException in `DefaultAudioSink.handleBuffer`).
- Volume keys: the media session's player is `UsbVolumePlayer`, which turns the session's device volume into
  the DAC's (remote playback type, 50 steps) while a DAC with a volume control plays.
- Signal path sheet (quality pill on Now Playing, while playing): Source (codec, rate, depth, channels from
  the decoder's input format), Bit depth when the wire depth differs, Output ("<DAC> · USB Audio 2.0 ·
  96 kHz 24bit · Bit-perfect"), and a DAC volume slider.
- Staying awake: ARC keeps a silent AudioTrack playing on Android's output while USB plays, which holds audio
  focus and, through the audio HAL, keeps the CPU awake. Loom ARC holds Media3's wake lock while playing
  (`WAKE_MODE_NETWORK`) instead; audio focus and the foreground service come from Media3 as before.
- "Audio becoming noisy": detaching Android's USB audio driver looks to Android like the output going away,
  so while the driver has (or is about to take) a DAC Media3's noisy pause is off; unplugging the playing DAC
  pauses playback instead (as Android does for headphones), on the phone's output.
- Float exactness: the driver counts float samples that are not exact integers of the source depth (or clip);
  the first one turns the signal path's "Bit-perfect" off for that stream.

### Formats the DAC can't take, bandwidth, DSD (round 2) [impl]

- Rates offered are the ones whose packets fit: at the endpoint's interval (2^(bInterval-1) frames or microframes) a
  packet carries rate x interval frames, rounded up, within wMaxPacketSize (a feedback request for more is clamped to it)
  (`UsbDac::playableRates`, used by `infoJson` and `configure`). f_uac1 at full speed says bInterval 4 (8 ms) with
  200-byte packets, so only up to 6 kHz fits for 16-bit stereo; 44.1/48 kHz are not offered there.
- A stream the DAC can't take as is (a rate it doesn't list or can't carry, deeper than it, more than 2 channels, DSD
  without DoP at rate/16) goes through MUSE (`libarcmuse`) for the DAC: resampled to a rate it lists
  ("For Compatibility Only", the rule in arc-protocol.md 23), integers at the DAC's deepest depth for that rate with TPDF
  dither. Nothing goes to the phone while a DAC is attached and enabled; if the DAC refuses a format it lists, the stream
  is converted once more to what it lists, and only when that fails too the error shows ("Error communicating with USB
  DAC") and Android's output plays.
- DSD: the DSF/DFF extractors feed DSD bytes (MSB first, byte-interleaved). With the DSD Playback Strategy DoP or dCS
  and a DAC that lists rate/16 at 24 bits, they go straight to the driver as DoP/dCS words (bit-transparent); otherwise
  MUSE converts DSD to PCM (arc-protocol.md 23) and the result goes to the DAC as above.
- MUSE in front of the DAC: with any block on, the chain runs after the trimming and the DAC gets integers at its depth;
  the signal path lists the chain's stages and is no longer called bit-perfect.
- Unplug still pauses (Android's "becoming noisy" is off while the driver holds the DAC; the device-lost callback pauses).

### Not done or open [impl]

- Not run on a phone yet: everything device-side is proven in the VM only (section 7).
- UAC3 devices, implicit feedback (async without a feedback endpoint plays at the nominal rate), native DSD (not DoP).
- The DSD to PCM and SRC filters are Loom ARC's own (Roon's tables are in an encrypted resource).

## 7. Tests [impl]

- JVM (`UsbDacTest`, host build of `libarcusb`): parser on the emulated DACs' real descriptors, rate ranges,
  packing (integer untouched, padding, float back to exact 16/24-bit integers, DoP/dCS words), and the sink
  against a recording fake of the driver (bytes reach the JNI boundary unchanged, gapless trimming, format
  change drain, mono, unplug fallback, position).
- JVM, round 2: the sink with MUSE loaded (every block off stays byte-exact; 32-bit on a 24-bit DAC dithered on the
  DAC; a rate the DAC lacks resampled for it; a refused format converted, the error only after a second refusal; depth
  picked per rate; EQ and live setting changes; DSD as DoP, or DSD to PCM; timestamps across items in front of the
  default sink), `MuseTest` (rate rule, crossfeed vs libbs2b, SRC, dither, DSF/DFF tones, EQ), `AppMockTest` (DSF/DFF
  through Media3 to STATE_ENDED with DSD to PCM, a DFF with an odd byte count per channel and an odd chunk size),
  `DsdOddTest` (the DSF and DFF extractors pad an odd per-channel tail with 0x69 to whole DoP frames and never read a
  stray byte or the IFF pad as audio).
- JVM, the default output taking buffers in parts: the fake DefaultAudioSink in `UsbDacTest` can take part of a
  buffer and enforces Media3's rules (the same buffer back, with its first time, and no configuration while it holds
  one): MUSE on mid-track, MUSE off mid-track, a settings change mid-track, a gapless next item, and a sine through
  MUSE off then on (a gain-only chain) that comes out with every frame once.
- VM (`tools/arc/usbvm`, see its README): the same driver sources built for Linux x86_64, run in a throwaway
  QEMU/KVM guest against a configfs `f_uac2`/`f_uac1` gadget on an iso-capable `dummy_hcd`; the gadget's
  ALSA capture (the rig's own recorder: a gadget's capture stalls whenever the host does not stream, which a blocking
  `arecord` turns into EIO, see the rig README "Capture") is compared sample by sample with what was played.
