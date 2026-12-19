# glass-camera — Camera (APPS B1 deepening, 2026-12-18)

macOS-first on `glass-ui`: unified toolbar + traffic lights, 13px
density, hairlines, blue ON, dark + light via Theme, original drawn
icons. GlassWindow root.

Real device state, nothing simulated:
- Devices are probed with V4L2 (`VIDIOC_QUERYCAP` + `VIDIOC_ENUM_FMT`):
  name, driver, bus and pixel formats in the inspector are the
  kernel's words. A node that cannot open, or is not a capture device,
  is shown with its error instead of being hidden.
- Live preview is real QtMultimedia: selecting a device opens its
  QCamera through a QMediaCaptureSession into the stage VideoOutput
  (mirror toggle flips the preview to match the saved photo), and the
  resolution request picks the closest QCameraFormat offered.
- Still capture is real: the shutter (or Space) captures through
  QImageCapture while the Qt camera is live, and falls back to the
  direct V4L2 mmap stream — MJPEG preferred, YUYV converted by hand —
  when Qt has no usable camera for the selected node. Either route
  saves into ~/Pictures with the same naming/mirror/format rules.
  Timer (Off/3s/10s) and the rule-of-thirds grid work; failures land
  in the status text verbatim.
- Recent photos strip + last-photo thumbnail open a viewer overlay
  with real dimensions/size/date and Open in Default Viewer.

Honest limits, labelled in the UI: no camera, no Qt match for the
selected node, or a camera error leaves the stage dark with the
reason written on it (no fake viewfinder) while the V4L2 shutter
fallback stays available for stills; video recording (below)
needs the live Qt preview. Qt device matching is by
QCameraDevice id (== /dev path on the V4L2 backend) else description
vs the kernel name; Qt-only devices are listed too. Needs a real
camera on the VM/PC checklist to prove preview + capture end-to-end
(this sandbox has no /dev/video device).

Build order: `glass-ui` first, then this package.

Team 4 pass (2026-12-18): capture runs off the UI thread (the
"Capturing…" state and capsule stay live); panel gains resolution
request (640×480/720p/1080p — driver may grant another size and the
saved size is reported), Mirror, and JPEG/PNG format; same-second
captures no longer overwrite; countdown is cancellable (Esc,
Space, or the shutter) with a pulse; shutter flash on a landed
photo; viewer prev/next (buttons + arrows) and Move to Trash;
device bus info shown; G/T/I shortcuts; grid/panel fades. Still
missing: live preview and video (QtMultimedia), burst, effects.
Finisher audit (2026-12-18): YUYV conversion honours the driver's
row stride and odd widths; mmap buffers unmapped on setup failure;
refresh keeps the chosen device; viewer Move to Trash confirms
first. Compile + qmllint 0 + dark/light screenshots in
iso/screenshots/apps8/team4/. No camera in sandbox, so capture
remains compile-verified only.
Team 3 audit (2026-12-18): YUYV conversion now expands limited-range
BT.601 (captures were washed out); capture thread no longer calls
into a possibly-destroyed backend on quit (static capture +
QPointer); minimum window 760x540.
Team 5 polish (2026-12-18): shutter dead-centre in a fixed-width
floating capsule (thumb left, timer left of shutter, Photo label +
grid right, soft shadow); settings panel slides in with a close
button and Esc, Mirror/Format rows anchored right; status is a
centred glass pill under the toolbar (was over the filmstrip);
filmstrip centres when it fits, thumbs lift, viewing ring; viewer
fades/settles with anchored header; refresh spins; format chips wrap.
No dialogs added (trash confirm stays). Still missing: video recording, burst, effects.

QtMultimedia wiring (2026-12-18): QMediaDevices merged into the V4L2
enumeration (qtId per entry, Qt-only devices appended, hotplug
re-enumeration, selected-camera disconnect stops preview),
selectDevice/attachPreview/setRequestedResolution on the backend,
VideoOutput stage, QImageCapture shutter with V4L2 fallback
(Multimedia in CMake + IMPORTS QtMultimedia, qt6-multimedia in the
PKGBUILD). Code-only pass — not yet compile/run-verified; needs the
Arch build + a real camera.

Burst mode (2026-12-19): panel Capture gains Burst Off/5/10/20
(B cycles it; capsule label reads "Burst ×N"). The shutter then
saves that many stills in a row to Pictures — chained
QImageCapture shots on the live Qt camera, or consecutive frames
from one V4L2 stream on the fallback route (the stream setup is
now shared with single-still capture). Frames save as
"Glass Camera <stamp> Burst 03" so they sort in capture order;
a progress pill counts "Burst 3 of 10" with Cancel, and Esc or
the shutter also cancels — the frame in flight still lands and
saved frames stay. A dropped frame does not kill the burst;
three consecutive failures (or a device that stops delivering)
end it, and the final status always states how many of the
requested frames actually saved. Count clamps to 2..30 in the
backend; 1 delegates to a single still. Rules live in the pure
src/burst.h; tests/run-burst-test.sh proves them plus the
backend's no-device paths (integration cases need QtMultimedia
dev files; without them the runner says so and runs plan-only).
Honest gaps: burst frame rate is whatever the camera delivers
(no interval control yet), the filmstrip refreshes once at the
end rather than per frame, and — like the rest of capture —
end-to-end burst on real hardware is unproven in this sandbox
(no /dev/video, no QtMultimedia); backend compile was verified
against stub Multimedia headers and qmllint against stub
modules, both clean. Still missing: video recording, effects.

Photo effects (Dec 19, 2026, app-depth pass): panel Capture gains
Effect None/Mono/Sepia/Vivid (E cycles it). The effect is baked
into the saved still on both capture routes — QImageCapture and
the V4L2 fallback share the one save function, burst frames
included — and the saved status names it ("Saved … (1280×720,
Mono)"). Pixel maths lives in pure src/effects.h (BT.601 mono,
classic sepia matrix, vivid = saturation ×1.35 + gentle contrast,
alpha preserved, unknown names = no effect). Honest limit,
labelled in the panel: the live preview stays unfiltered.
Verified: tests/run-effects-test.sh 11/11 PASS (exact channel
values, alpha, grey stability, identity cases). End-to-end on
real hardware remains unproven in this sandbox (no /dev/video).
Still missing: video recording.

Video recording (Dec 19, 2026, app-depth chunk): the last named
gap is wired. Video mode is selectable (panel chip or V; leaving
Video mid-recording is refused until stop), the shutter (or
Space, timer included) starts/stops a real QMediaRecorder on
the capture session: MPEG4 into ~/Pictures with the stills'
naming family and same-second dedupe (src/videorec.h), fed by
the default microphone when one exists and honestly video-only
when none does (recording pill + saved summary both say so).
Elapsed time shows in the pill and capsule; stop finalises
asynchronously and the status reports the file that really
landed (actualLocation, size-checked) with its real duration --
a recorder error keeps its verbatim text, and a stop that wrote
nothing says so. Guards: no live preview (the V4L2 fallback is
stills-only), a still/burst in flight, camera switching and
photo capture during recording all refuse in the status line
instead of corrupting a file. Recent strip lists videos beside
stills (kind-tagged, "Video" badge, no invented
duration/resolution); the viewer opens them in the default
player. Mirror and photo effects apply to photos only, labelled
in the panel. Verified: tests/run-videorec-test.sh 12/12 rules
(backend cases compile in only with QtMultimedia dev files),
backend syntax-compile against stub QtMultimedia headers (no
qt6-multimedia in this sandbox), effects 11/11 + burst suites
unchanged, QML parse clean and qmllint delta vs HEAD is only
the pre-existing unresolved-module classes. End-to-end
recording on real hardware remains unproven here (no
/dev/video, no microphone) -- needs the Arch build + a camera
to prove start/stop/file/mic. Still missing: in-app video
playback in the viewer, pause/resume, quality/format choice
(MPEG4/VeryHigh fixed), burst interval control.

Recording pause/resume + quality (Dec 19, 2026, app-depth
chunk): two of the labelled video gaps are closed. Pause rides
QMediaRecorder::pause() and resume is record() from the paused
state (same file, recorder-frozen duration): recording pill
Pause/Resume, P key, capsule reads "Paused 0:07", shutter still
stops from paused, and recordingPaused mirrors the recorder's
real state -- a platform that cannot pause leaves it false and
the status says recording continues instead of faking a pause.
Quality is a real choice (panel Video Quality
Low/Normal/High/Very High, persisted in QSettings, ladder in
src/videorec.h; unknown/stale values snap to Very High, the old
fixed behaviour): applied at record start, a mid-recording
change is stored for the next recording and says so, and the
saved summary names the quality that actually ran ("Saved …
(1:05, High quality)"). Verified: tests/videorec-test.cpp
17/17 rules (quality snap/label/summary) run against a minimal
QString shim in /tmp -- this sandbox currently has no Qt6 dev
files at all (pkg-config Qt6Core missing, no /dev/video), so
the official runner's backend cases (idle pause/resume/quality
added), backend compile and qmllint are owed on the Arch build,
and live pause/resume/quality on a real camera remains
unproven here. Still missing: in-app video playback in the
viewer, container/format choice (MPEG4 fixed).

In-app video playback + container choice (Dec 19, 2026,
app-depth chunk): the last two labelled video gaps are closed.
The viewer now plays videos itself (QML MediaPlayer +
AudioOutput + VideoOutput, src/videoplay.h rules bridged
through the backend): autoplay on open -- except into a live
recording, whose microphone would hear it, and a recording
starting under the viewer pauses playback -- click/Space/K
play-pause with a centre play affordance, seek bar with
elapsed/remaining, -10s/+10s buttons and J/L, mute (M), loop
toggle, 0.5/1/1.5/2x rate cycling, ended state replays from
the start, loading/buffering stated, and a decode error shows
the player's verbatim text with Open in Default Player as the
fallback (the header button says so for videos now). Closing
the viewer or stepping to a photo stops playback and clears
the source; file URLs are encoded properly (spaces/# in names
no longer break the viewer image either). Container is a real
choice (panel Video Format MP4/MOV/MKV/WebM, persisted, ladder
in src/videorec.h): the backend intersects the ladder with
QMediaFormat's encodable formats so only containers this
system can really record are offered, an unsupported stored
choice falls back to an offered one, a mid-recording change
applies to the next recording, the file extension follows the
container, and the saved summary names it ("Saved … (1:05,
MOV, High quality)"). The codec stays the system's pick for
the container, stated in the panel. Verified:
tests/run-videorec-test.sh 27/27 rules (container snap/label/
extension/summary, seek/skip/fraction/ended/rate; backend
cases still compile in only with QtMultimedia dev files),
backend syntax-compile warning-free against stub QtMultimedia
headers (no qt6-multimedia in this sandbox), effects suite
unchanged, qmllint 127 warnings vs 82 at HEAD -- the delta is
the unresolved-QtMultimedia/GlassCamera classes only (the new
MediaPlayer surface; no new warning kinds). End-to-end
playback and recording in each container remain unproven here
(no /dev/video, no microphone, no QtMultimedia) -- needs the
Arch build + a camera and a recorded file to prove
play/seek/rate and each offered container. Still missing:
burst interval is capped at the existing ladder, no trim/
export of recordings, playback volume is mute-only (no level
slider), and the filmstrip still shows a "Video" badge instead
of a poster frame.

Viewer volume (Dec 19, 2026, app-depth chunk): playback
volume is a real level slider in the viewer controls (plus
Up/Down keys), separate from mute so unmuting returns to the
chosen level; the mute glyph also shows at zero volume.
Still missing: burst interval ladder cap, trim/export of
recordings, filmstrip poster frames.

Viewer volume persistence + burst ladder (Dec 19, 2026,
app-depth chunk): the "burst interval ladder cap" gap
closes — the ladder is now Fastest/0.5s/1s/2s/5s/10s
(src/burst.h snap/cycle/labels/wait, panel segmented +
Shift+B cycle extended). Viewer volume and mute persist
across launches in the backend (QSettings
camera/viewerVolume + camera/viewerMuted, like
videoQuality/videoFormat; clamp/NaN rule in src/videoplay.h)
and the QML binds to Camera.viewerVolume/viewerMuted —
mute stays separate from the level, raising the level
unmutes. Verified: tests/run-burst-test.sh BURST TEST OK,
tests/run-videorec-test.sh ALL PASS (28 rule checks incl.
volume clamp); backend persistence cases are in the
videorec harness but compile only with QtMultimedia dev
files, absent in this sandbox, so relaunch persistence is
code-reviewed, not yet run — Arch build proves it. Still
missing: trim/export of recordings, filmstrip poster
frames.

Filmstrip poster frames (Dec 19, 2026, app-depth chunk):
the "Video badge instead of a poster frame" gap is closed.
Each recent video gets one real decoded frame -- a silent
QMediaPlayer + QVideoSink in the backend (no audio output
attached, so a live recording's microphone can never hear
extraction, and extraction waits out a recording entirely),
seeked a tenth in (250 ms floor, 5 s cap; first frame when
the container reports no duration), scaled to fit 320x180
and cached as a JPEG under the app cache dir keyed by
path+size+mtime (src/poster.h), so a replaced file never
shows the old video's frame and unchanged files hit the
cache across launches. The filmstrip card and the
last-capture thumb show the poster with a small play badge;
until extraction lands -- or if the file cannot be decoded
-- the plain Video badge stays, a failure marker suppresses
retries for a day (or until the file changes), and no frame
is ever invented. Extraction is one decode at a time, FIFO,
10 s timeout (a real frame already decoded still counts);
stale cache entries are pruned to the current strip and
trashing a video removes its poster. Verified:
tests/run-poster-test.sh 22/22 (cache identity, seek
target, thumbnail size, retry cadence, prune guard),
burst/videorec/effects suites unchanged, backend
syntax-compile warning-free against stub QtMultimedia
headers (still no qt6-multimedia in this sandbox), qmllint
warning kinds unchanged (unqualified-Camera and
unresolved-QtMultimedia classes only). End-to-end poster
extraction remains unproven here (no recorded file, no
QtMultimedia) -- needs the Arch build + a real recording
to prove the frame lands in the strip. Still missing:
trim/export of recordings.

Trim/export of recordings (Dec 19, 2026, app-depth chunk):
the last labelled video gap closes. The viewer gains a trim
row (Start/End set at the playhead, I/O keys, in/out rules in
src/trim.h so the range can never invert) and exports a new
"… Trim" file beside the original via ffmpeg -- Lossless
stream copy (every stream kept, cut lands on the keyframe
at/before Start and the row + summary say so) or Accurate
re-encode (H.264+AAC, VP9+Opus for WebM, frame-accurate,
subtitle/data streams not carried). The original is never
touched: ffmpeg writes a hidden ".…trim-part" partial that is
renamed only on success with a non-empty result, deleted on
failure/cancel; progress rides ffmpeg -progress with a
Cancel button; an existing export is never overwritten
(deduped "Trim 2"…); trimming the live recording, a bad
range, a non-video or a second concurrent export refuses in
status, and a system without ffmpeg states that in the row
and refuses instead of faking it (ffmpeg presence is checked
live, so installing it mid-session counts). Verified:
tests/run-trim-test.sh TRIM TEST OK (53 checks: validation,
clamping, both argument lists, progress parsing, naming,
error tail; plus real ffmpeg exports of a generated clip in
both modes with ffprobe durations -- copy within keyframe
lead, accurate tight -- and a junk-input refusal),
run-videorec-test.sh ALL PASS (backend trim refusal cases
added; they compile in only with QtMultimedia dev files),
the new backend functions extracted verbatim into a QtCore
harness and run end-to-end here (export, dedupe, cancel
leaving no partial, bad-range and junk refusals with
ffmpeg's error verbatim), moc + syntax compile of backend.h
clean, qmllint warning kinds unchanged (unresolved
GlassUI/GlassCamera/QtMultimedia imports only). Still
unproven: the full backend compile + viewer row on the Arch
build (no qt6-multimedia in this sandbox), and trimming a
real camera recording in each container. Still missing:
nothing labelled for video; effects still apply to stills
only and the preview stays unfiltered (stated in the panel).

Video effect export (Dec 19, 2026, app-depth chunk): the
"effects still apply to stills only" gap closes for
recordings. The viewer gains an Effect row under Trim --
Mono/Sepia/Vivid segmented (starting from the capture
effect when one is chosen) and Export with Effect, which
writes the whole video with the effect baked in as a new
"… Mono" / "… Sepia" / "… Vivid" file beside the original
(deduped, never overwriting), via the same one-ffmpeg-at-a-
time machinery as trim: async with -progress and Cancel, a
hidden ".…effect-part" partial renamed only on success and
deleted on failure/cancel, the original byte-unchanged,
and honest refusals (no ffmpeg stated in the row, the live
recording, a non-video, a second concurrent export, no
effect chosen). Rules live in pure src/videoeffect.h; the
filter is the closest ffmpeg equivalent of the stills
maths (Mono hue=s=0 keeping the luma, Sepia the identical
colorchannelmixer matrix, Vivid eq saturation x1.35 +
contrast x1.08), and because a filter cannot stream-copy
the export always re-encodes (H.264+AAC, VP9+Opus for
WebM, subtitle/data streams not carried) -- stated in the
row and the summary. The live preview and the recording
itself stay unfiltered; the panel text now says so.
Verified: tests/run-videoeffect-test.sh VIDEOEFFECT TEST
OK (27 checks: filters, validation, naming, both argument
lists, plus real ffmpeg exports of a generated colour+tone
clip in all three effects, pixel-checked -- mono grey at
the BT.601 luma, sepia warm-shifted, vivid more saturated
-- audio stream kept, original byte-unchanged, junk-input
refusal), run-trim-test.sh TRIM TEST OK (54 checks),
run-effects-test.sh ALL PASS (11), run-videorec-test.sh
ALL PASS rules-only (28) with the backend effect-refusal
cases compiled in only where QtMultimedia dev files link,
backend moc + compile against the archroot Qt (one
pre-existing QImage::mirrored deprecation warning,
untouched code), qmllint warning classes unchanged
(unresolved GlassUI/GlassCamera/QtMultimedia imports
only). Still unproven: the viewer row on the Arch build
(the archroot backend binary cannot run here -- its
libpulsecommon is absent -- so progress/cancel/dedupe of
the shared export engine are proven for trim and by the
shared code path, not yet clicked through for an effect),
and exporting a real camera recording in each container.
Still missing: nothing labelled for video; the preview
stays unfiltered and effects are not baked into a
recording as it records (export afterwards instead).
