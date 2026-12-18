# glass-archive — Archive (apps B2, deepened)

Status: **deepened 2026-12-18; targeted compile (Qt 6.4.2, against
`build/prefix` glass-ui) + qmllint (0 warnings) + backend harness
(zip/tar.gz/7z list, extract, create, traversal refusals) +
offscreen screenshots (dark + light,
`iso/screenshots/appsB-archive*.png`) verified. NOT in the ISO yet;
Arch/VM session test still pending.**

macOS-first: unified toolbar + traffic lights, 13px density,
hairlines, blue ON, glass chrome via `glass-ui`, original icon.
Replaces interim placeholder `ark` (placeholder stays until this
builds + passes the VM checklist).

Drop an archive anywhere in the window (or pass it as argv[1];
desktop `Exec=... %f` + archive MimeTypes) to inspect it in a
contents table (name / kind / size, parsed from unzip/tar/7z verbose
listings, filterable, unsafe rows flagged). Extract to a fresh
folder or beside the archive. Drop files/folders to create
(.zip/.tar/.tar.gz/.tar.xz/.tar.bz2/.7z via zip/tar/7z, format
picker, source sizes totalled, never overwrites, tar entries
relative to each item's folder). Jobs are async with progress
(percent from 7z, files-processed otherwise) and a real cancel;
failures carry the tool's stderr, a failed/cancelled create removes
its partial archive, a failed extract says partial files remain.

Safety (preserved and strengthened): extract pre-lists every entry
and refuses absolute, drive-letter, backslash or ".."-component
paths, device/fifo entries, link entries pointing outside, entries
writing through an earlier link, and zip archives containing
symlinks (targets unverifiable from a zip listing). Nothing is
written when refused — harness-verified. Password-protected
archives are not supported and are labelled as such.

Build order: `glass-ui` first, then this package
(`packaging/glass-archive/PKGBUILD`). Joins
`profile/packages.x86_64` and the `glass-apps` metapackage only
after build + VM pass.

Polish (2026-12-18, apps8 team5): Open/Create crossfade, animated
status-bar height, row hover, list add/remove/displaced transitions,
drop-overlay fade/scale, filter match count + no-match empty state.
Compile + qmllint 0 warnings; screenshots
`iso/screenshots/apps8/team5/archive-{dark,light}.png` (sample.zip).
Team 3 audit (2026-12-18): archive tools get stdin from /dev/null
(encrypted archives fail fast instead of hanging on a password
prompt); extract refuses while another job runs before probing;
create refuses duplicate top-level names that would collide inside
the archive. Still missing: extract probe blocks the UI thread
(up to 30 s on huge archives), extract overwrites same-name files
in the destination without a per-file prompt, zip/7z create embeds
absolute source paths (tar is relative), 7z symlink targets are
not verified, password archives unsupported.
