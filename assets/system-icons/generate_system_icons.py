#!/usr/bin/env python3
"""Glass OS system icons: one grid, one stroke, no unicode glyphs.

24-unit grid, 2.0 stroke (=1.33px at 16px optical, ~1.5px at 18px),
round caps/joins, optical box 3..21. Original Lucide-style geometry.
Each name maps to the MacTahoe (locked repo, GPL-3.0) freedesktop
symbolic name where one exists, so the icon theme and the shell
glyphs stay the same vocabulary; gaps are marked mactahoe=null and
ship only as these original SVGs. Regenerates svg/*.svg + manifest.json.
Contact sheet: render_contact_sheet.py (needs ImageMagick convert).
"""
import json, os

HERE = os.path.dirname(os.path.abspath(__file__))

# name: (mactahoe symbolic name or None, svg inner markup)
ICONS = {
 # menu bar / status
 "search": ("edit-find-symbolic", '<circle cx="11" cy="11" r="6.5"/><path d="M15.8 15.8 20.5 20.5"/>'),
 "control-centre": (None, '<rect x="3" y="6" width="18" height="4.6" rx="2.3"/><circle cx="16" cy="8.3" r="1.7" fill="currentColor" stroke="none"/><rect x="3" y="13.4" width="18" height="4.6" rx="2.3"/><circle cx="8" cy="15.7" r="1.7" fill="currentColor" stroke="none"/>'),
 "widgets": ("view-grid-symbolic", '<rect x="3.5" y="3.5" width="7.5" height="7.5" rx="2.2"/><rect x="13" y="3.5" width="7.5" height="7.5" rx="2.2"/><rect x="3.5" y="13" width="7.5" height="7.5" rx="2.2"/><rect x="13" y="13" width="7.5" height="7.5" rx="2.2"/>'),
 "wifi": ("network-wireless-signal-excellent-symbolic", '<path d="M3 9.5a13.5 13.5 0 0 1 18 0"/><path d="M6 13a9 9 0 0 1 12 0"/><path d="M8.8 16.3a4.6 4.6 0 0 1 6.4 0"/><circle cx="12" cy="19.4" r="1.15" fill="currentColor" stroke="none"/>'),
 "wifi-off": ("network-wireless-disabled-symbolic", '<path d="M3 9.5a13.5 13.5 0 0 1 5.2-3.3M21 9.5a13.5 13.5 0 0 0-9-3.9"/><path d="M6 13a9 9 0 0 1 3-2M18 13a9 9 0 0 0-4.5-2.5"/><circle cx="12" cy="19.4" r="1.15" fill="currentColor" stroke="none"/><path d="M4 4l16 16"/>'),
 "bluetooth": ("bluetooth-active-symbolic", '<path d="M7 8.5 16.5 17 12 21V3l4.5 4L7 15.5"/>'),
 "battery": ("battery-full-symbolic", '<rect x="2.5" y="8" width="17" height="8.5" rx="2.6"/><path d="M21.8 11v2.5"/><rect x="4.6" y="10.1" width="10.5" height="4.3" rx="1.2" fill="currentColor" stroke="none"/>'),
 "battery-charging": ("battery-full-charging-symbolic", '<rect x="2.5" y="8" width="17" height="8.5" rx="2.6"/><path d="M21.8 11v2.5"/><path d="M12.6 9.6 10 12.7h2.2l-1 2.7 3.2-3.4h-2.3z" fill="currentColor" stroke="none"/>'),
 "sound": ("audio-volume-high-symbolic", '<path d="M4 9.5v5h3.5L12.5 19V5L7.5 9.5z"/><path d="M15.5 9.2a4.2 4.2 0 0 1 0 5.6"/><path d="M18 6.8a7.6 7.6 0 0 1 0 10.4"/>'),
 "sound-mute": ("audio-volume-muted-symbolic", '<path d="M4 9.5v5h3.5L12.5 19V5L7.5 9.5z"/><path d="M15.5 9.8l5 4.4M20.5 9.8l-5 4.4"/>'),
 "brightness": ("display-brightness-symbolic", '<circle cx="12" cy="12" r="3.6"/><path d="M12 3v2.2M12 18.8V21M3 12h2.2M18.8 12H21M5.6 5.6l1.6 1.6M16.8 16.8l1.6 1.6M18.4 5.6l-1.6 1.6M7.2 16.8l-1.6 1.6"/>'),
 "focus": ("weather-clear-night-symbolic", '<path d="M19.5 15.5A8 8 0 1 1 8.5 4.5a6.6 6.6 0 0 0 11 11z"/>'),
 "sun": ("weather-clear-symbolic", '<circle cx="12" cy="12" r="4"/><path d="M12 2.8v2.4M12 18.8v2.4M2.8 12h2.4M18.8 12h2.4M5.4 5.4l1.7 1.7M16.9 16.9l1.7 1.7M18.6 5.4l-1.7 1.7M7.1 16.9l-1.7 1.7"/>'),
 "lock": ("system-lock-screen-symbolic", '<rect x="5" y="10.5" width="14" height="9.5" rx="2.4"/><path d="M8.2 10.5V8a3.8 3.8 0 0 1 7.6 0v2.5"/><circle cx="12" cy="15.2" r="1.25" fill="currentColor" stroke="none"/>'),
 "bell": ("preferences-system-notifications-symbolic", '<path d="M6 16.5v-5a6 6 0 0 1 12 0v5l1.6 3H4.4z"/><path d="M10 21a2.2 2.2 0 0 0 4 0"/>'),
 "bell-off": ("notifications-disabled-symbolic", '<path d="M6 16.5v-5a6 6 0 0 1 9-5.2M18 11.5v5l1.6 3H8"/><path d="M10 21a2.2 2.2 0 0 0 4 0"/><path d="M4 4l16 16"/>'),
 # settings sidebar
 "gear": ("preferences-system-symbolic", '<circle cx="12" cy="12" r="6.4"/><circle cx="12" cy="12" r="2.6"/><path d="M12 3.4v2.2M12 18.4v2.2M3.4 12h2.2M18.4 12h2.2M5.9 5.9l1.6 1.6M16.5 16.5l1.6 1.6M18.1 5.9l-1.6 1.6M7.5 16.5l-1.6 1.6"/>'),
 "appearance": (None, '<circle cx="12" cy="12" r="8"/><path d="M12 4a8 8 0 0 1 0 16z" fill="currentColor" stroke="none"/>'),
 "accessibility": ("preferences-desktop-accessibility-symbolic", '<circle cx="12" cy="4.8" r="1.9"/><path d="M5 9.2c4.6 1 9.4 1 14 0M12 10.4v4.4M12 14.8 9 20.5M12 14.8l3 5.7"/>'),
 "display": ("video-display-symbolic", '<rect x="3" y="4.5" width="18" height="12.5" rx="2.2"/><path d="M9.5 20.5h5M12 17v3.5"/>'),
 "users": ("system-users-symbolic", '<circle cx="9" cy="8.5" r="3.6"/><path d="M3.5 20a5.6 5.6 0 0 1 11 0"/><path d="M15.5 5.4a3.6 3.6 0 0 1 0 6.4M17.8 14.8a5.6 5.6 0 0 1 2.7 5.2"/>'),
 "privacy": ("security-high-symbolic", '<path d="M12 3.2 19 5.6v5.6c0 4.6-3 7.7-7 9.6-4-1.9-7-5-7-9.6V5.6z"/><path d="M9.2 11.8l2 2 3.6-3.8"/>'),
 "globe": ("network-workgroup-symbolic", '<circle cx="12" cy="12" r="8.5"/><path d="M3.5 12h17M12 3.5c2.4 2.3 3.6 5.2 3.6 8.5s-1.2 6.2-3.6 8.5c-2.4-2.3-3.6-5.2-3.6-8.5S9.6 5.8 12 3.5z"/>'),
 "keyboard": ("input-keyboard-symbolic", '<rect x="2.8" y="6.5" width="18.4" height="11" rx="2.2"/><path d="M6 10h.01M10 10h.01M14 10h.01M18 10h.01M6 13.8h.01M18 13.8h.01M9 13.8h6"/>'),
 "mouse": ("input-mouse-symbolic", '<rect x="7" y="3" width="10" height="18" rx="5"/><path d="M12 6.8v3.4"/>'),
 "printer": ("printer-symbolic", '<path d="M7 8V3.8h10V8"/><rect x="3.5" y="8" width="17" height="8" rx="2"/><path d="M7 13.5h10v6.7H7z"/>'),
 # toolbar / file actions
 "folder": ("folder-symbolic", '<path d="M3.5 6.5a2 2 0 0 1 2-2h4l2.2 2.6h6.8a2 2 0 0 1 2 2v8.4a2 2 0 0 1-2 2h-13a2 2 0 0 1-2-2z"/>'),
 "file": ("text-x-generic-symbolic", '<path d="M6.5 3h7l4.5 4.5V21h-11.5z"/><path d="M13.5 3v4.5H18"/>'),
 "home": ("go-home-symbolic", '<path d="M4 11 12 4l8 7"/><path d="M6.5 9.5V20h11V9.5"/>'),
 "download": ("folder-download-symbolic", '<path d="M12 4v10.5M7.8 10.8 12 15l4.2-4.2"/><path d="M4.5 17.5v1.7a2 2 0 0 0 2 2h11a2 2 0 0 0 2-2v-1.7"/>'),
 "share": ("document-send-symbolic", '<path d="M12 15V4.5M8 8l4-3.8L16 8"/><path d="M5.5 13v6a2 2 0 0 0 2 2h9a2 2 0 0 0 2-2v-6"/>'),
 "trash": ("user-trash-symbolic", '<path d="M4.5 6.5h15M9.5 6V4.2h5V6M6.5 6.5l.9 13a2 2 0 0 0 2 1.8h5.2a2 2 0 0 0 2-1.8l.9-13"/><path d="M10 10.5v6.5M14 10.5v6.5"/>'),
 "edit": ("document-edit-symbolic", '<path d="M15.8 4.8a2.3 2.3 0 0 1 3.4 3.4L8.5 18.9 4 20l1.1-4.5z"/>'),
 "copy": ("edit-copy-symbolic", '<rect x="9" y="9" width="11" height="11" rx="2.2"/><path d="M5.5 15H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h8a2 2 0 0 1 2 2v.5"/>'),
 "star": ("starred-symbolic", '<path d="m12 3.8 2.5 5.2 5.7.8-4.1 4 1 5.6-5.1-2.7-5.1 2.7 1-5.6-4.1-4 5.7-.8z"/>'),
 "clock": ("alarm-symbolic", '<circle cx="12" cy="12" r="8.5"/><path d="M12 7.5V12l3.2 2"/>'),
 "calendar": ("x-office-calendar-symbolic", '<rect x="3.5" y="5" width="17" height="15.5" rx="2.4"/><path d="M3.5 10h17M8 3v4M16 3v4"/>'),
 "refresh": ("view-refresh-symbolic", '<path d="M19.5 12a7.5 7.5 0 1 1-2.2-5.3"/><path d="M19.8 3.8v4h-4"/>'),
 "list-view": ("view-list-symbolic", '<path d="M8.5 6.5h12M8.5 12h12M8.5 17.5h12"/><path d="M4 6.5h.01M4 12h.01M4 17.5h.01"/>'),
 "sort": (None, '<path d="M7 4.5v13M4 14.5 7 17.8l3-3.3M17 19.5v-13M14 9.5l3-3.3 3 3.3"/>'),
 "info": ("dialog-information-symbolic", '<circle cx="12" cy="12" r="8.5"/><path d="M12 11v5.2M12 7.6h.01"/>'),
 "warning": ("dialog-warning-symbolic", '<path d="M12 4 21 19.5H3z"/><path d="M12 10v4.2M12 17h.01"/>'),
 "eye": ("view-reveal-symbolic", '<path d="M3 12s3.4-6 9-6 9 6 9 6-3.4 6-9 6-9-6-9-6z"/><circle cx="12" cy="12" r="2.8"/>'),
 "eye-off": ("view-conceal-symbolic", '<path d="M5 5.5C3.6 7.3 3 9 3 9s3.4 6 9 6c1.9 0 3.6-.7 5-1.7M9.9 6.3A9.6 9.6 0 0 1 12 6c5.6 0 9 6 9 6s-1 1.8-2.8 3.4"/><path d="M9.8 9.9a2.8 2.8 0 0 0 4 4"/><path d="M4 4l16 16"/>'),
 "expand": ("view-fullscreen-symbolic", '<path d="M4 9V4.5A.5.5 0 0 1 4.5 4H9M15 4h4.5a.5.5 0 0 1 .5.5V9M20 15v4.5a.5.5 0 0 1-.5.5H15M9 20H4.5a.5.5 0 0 1-.5-.5V15"/>'),
 # dialogs / generic
 "check": ("object-select-symbolic", '<path d="M4.5 12.8 9.5 17.8 19.5 6.8"/>'),
 "x": ("window-close-symbolic", '<path d="M6 6l12 12M18 6 6 18"/>'),
 "plus": ("list-add-symbolic", '<path d="M12 5v14M5 12h14"/>'),
 "minus": ("list-remove-symbolic", '<path d="M5 12h14"/>'),
 "chevron-right": ("go-next-symbolic", '<path d="M9 5l7 7-7 7"/>'),
 "chevron-down": ("pan-down-symbolic", '<path d="M5 9l7 7 7-7"/>'),
 "chevron-left": ("go-previous-symbolic", '<path d="M15 5l-7 7 7 7"/>'),
 "more": (None, '<circle cx="5" cy="12" r="1.25" fill="currentColor" stroke="none"/><circle cx="12" cy="12" r="1.25" fill="currentColor" stroke="none"/><circle cx="19" cy="12" r="1.25" fill="currentColor" stroke="none"/>'),
 "camera": ("camera-photo-symbolic", '<path d="M4 8h3l1.8-2.5h6.4L17 8h3a1 1 0 0 1 1 1v9a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V9a1 1 0 0 1 1-1z"/><circle cx="12" cy="13.5" r="3.4"/>'),
 "music": ("audio-x-generic-symbolic", '<path d="M9.5 18.2V6l10-2v11.7"/><circle cx="6.8" cy="18.2" r="2.7"/><circle cx="16.8" cy="15.7" r="2.7"/>'),
 "image": ("image-x-generic-symbolic", '<rect x="3.5" y="5" width="17" height="14" rx="2.2"/><circle cx="9" cy="10" r="1.7"/><path d="m4.5 17.5 4.8-4.3 3.4 3 3-2.6 4.3 3.9"/>'),
 "play": ("media-playback-start-symbolic", '<path d="M8 5.2v13.6L18.5 12z"/>'),
 "pause": ("media-playback-pause-symbolic", '<path d="M8.5 5.5v13M15.5 5.5v13"/>'),
}

SVG = ('<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" '
       'viewBox="0 0 24 24" fill="none" stroke="currentColor" '
       'stroke-width="2" stroke-linecap="round" stroke-linejoin="round">{}</svg>\n')

def main():
    out = os.path.join(HERE, "svg")
    os.makedirs(out, exist_ok=True)
    manifest = {}
    for name, (mt, inner) in sorted(ICONS.items()):
        with open(os.path.join(out, name + ".svg"), "w") as f:
            f.write(SVG.format(inner))
        manifest[name] = {"mactahoe": mt, "svg": "svg/%s.svg" % name,
                          "grid": 24, "stroke": 2.0, "optical_px": [15, 16, 18]}
    with open(os.path.join(HERE, "manifest.json"), "w") as f:
        json.dump({"source": "original Glass glyphs; mactahoe = locked "
                             "MacTahoe theme (GPL-3.0) symbolic equivalent",
                   "icons": manifest}, f, indent=1)
    print(len(ICONS), "icons,", sum(1 for v in ICONS.values() if v[0]),
          "with MacTahoe symbolic equivalent")

if __name__ == "__main__":
    main()
