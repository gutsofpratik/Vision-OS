# glass-camera — Camera (APPS B1 deepening, 2026-12-18)

macOS-first on `glass-ui`: unified toolbar + traffic lights, 13px
density, hairlines, blue ON, dark + light via Theme, original drawn
icons. GlassWindow root.

Real device state, nothing simulated:
- Devices are probed with V4L2 (`VIDIOC_QUERYCAP` + `VIDIOC_ENUM_FMT`):
  name, driver, bus and pixel formats in the inspector are the
  kernel's words. A node that cannot open, or is not a capture device,
  is shown with its error instead of being hidden.
- Still capture is real: the shutter (or Space) runs a V4L2 mmap
  stream — MJPEG preferred, YUYV converted by hand — skips warm-up
  frames, and saves a JPEG into ~/Pictures. Timer (Off/3s/10s) and
  the rule-of-thirds composition grid work; failures land in the
  status text verbatim.
- Recent photos strip + last-photo thumbnail open a viewer overlay
  with real dimensions/size/date and Open in Default Viewer.

Honest limits, labelled in the UI: live preview and video recording
need QtMultimedia, which is not in this build — the stage stays dark
with the reason written on it (no fake viewfinder) and Video mode is
disabled with its reason. Capture itself does not need QtMultimedia
and is implemented directly on V4L2; it is compile-verified here but
needs a real camera on the VM/PC checklist to prove end-to-end (this
sandbox has no /dev/video device). Adding QtMultimedia (Arch
`qt6-multimedia`) is the unlock for preview + video.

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
No dialogs added (trash confirm stays). Still missing: live preview
and video (QtMultimedia), burst, effects; capture compile-verified
only, no camera in sandbox.
