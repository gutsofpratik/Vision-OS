#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
// Compositor blur-behind for the sidebar pane (Pratik Dec 27:
// ALL app sidebars not mac-like). Root cause: the sidebar was a
// translucent fill over SHARP wallpaper -- no client ever asked
// KWin for blur (decoration blur covers only its own titlebar,
// and first-party apps are CSD/untitled so that region is empty).
// Alpha was raised again and again to hide wallpaper stripes,
// which is exactly what made every sidebar a near-black slab.
// macOS sidebar = vibrancy: backdrop blurred first, low tint on
// top. GlassWindow calls apply() whenever the sidebar cut-out
// geometry changes; region = left pane + right inspector pane,
// full window height. No-op when KF6 WindowSystem is absent at
// build time (Ubuntu dev builds) or the compositor has no blur.
class GlassBlur : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(GlassBlur)
    QML_SINGLETON
    // True only when apply() can actually blur: KF6 built in AND
    // not a VM/software renderer (gen736 stand-down). Theme keys
    // the sidebar tint alpha off this: the low Dec 27 tint assumed
    // blur averaging the wallpaper, but on VM (Pratik's VMware,
    // QEMU gate) blur never runs, so that tint sat over SHARP
    // wallpaper stripes -- still not mac vibrancy.
    Q_PROPERTY(bool available READ available CONSTANT)
public:
    bool available() const;
    explicit GlassBlur(QObject* parent = nullptr);
    // window: the GlassWindow (QWindow). leftWidth/rightWidth in
    // logical px, already RTL-resolved by the caller. enabled=false
    // (Reduce Transparency / Increase Contrast / bodyTransparent /
    // hidden) clears the region so solid material stays solid.
    Q_INVOKABLE void apply(QObject* window, qreal leftWidth,
                           qreal rightWidth, bool enabled);
};
