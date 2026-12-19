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
fallback stays available; video recording is not wired yet and Video
mode stays disabled with that reason. Qt device matching is by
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
