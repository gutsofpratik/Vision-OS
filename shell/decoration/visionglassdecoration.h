// Vision OS foreign-window decoration (KDecoration3 plugin).
//
// Why native, not only the Aurorae SVG theme: Aurorae v2 cannot
// round/clip the bottom corners of the client surface, cannot show
// traffic-light glyphs cluster-wide on hover, and cannot follow the
// shell's Dark/Light + Clear/Tinted appearance. This plugin is the
// compat chrome root: exactly three 12px discs on the left
// (close/minimise/maximise), the prototype Columns3 Tile button
// on the right (Pratik Dec 23: the align icon on the windows;
// click opens the shell Tile menu at this window), a 30px glass
// titlebar, KWin-clipped
// 14px corners on all sides, a shared soft shadow, 7px resize-only
// edges with real resize cursors, and a shadow-only style for
// client-side-decorated apps that keep their own toolbar.
// The Aurorae VisionGlass theme stays shipped as the fallback if
// this plugin ever fails to load on a KWin build.
#pragma once

#include <KDecoration3/Decoration>
#include <KDecoration3/DecorationButton>

#include <QColor>
#include <QList>
#include <QVariantAnimation>

namespace VisionGlass
{

class Decoration;

struct CornerRadii { qreal tl, tr, br, bl; };

class Button : public KDecoration3::DecorationButton
{
    Q_OBJECT
public:
    Button(KDecoration3::DecorationButtonType type, Decoration *decoration);

    void paint(QPainter *painter, const QRectF &repaintArea) override;

private:
    QVariantAnimation m_press;
    Decoration *m_decoration = nullptr;
};

class Decoration : public KDecoration3::Decoration
{
    Q_OBJECT
public:
    explicit Decoration(QObject *parent, const QVariantList &args);

    bool init() override;
    void paint(QPainter *painter, const QRectF &repaintArea) override;

    // Read by Button::paint (cluster hover + appearance).
    bool clusterHovered() const;
    bool darkAppearance() const { return m_dark; }
    bool reduceMotion() const { return m_reduceMotion; }
    bool increaseContrast() const { return m_increaseContrast; }

private:
    void reloadAppearance();
    void relayout();
    void refreshButtons();
    void applyOutline(const CornerRadii &r);
    QColor titleBarColor() const;
    QColor captionColor() const;
    std::shared_ptr<KDecoration3::DecorationShadow> shadowFor(bool active) const;

    QList<Button *> m_buttons; // close/minimise/maximise discs
    Button *m_tileButton = nullptr; // Columns3, titlebar right
    bool m_dark = true;
    double m_glassAlpha = 0.2; // Clear preset; Tinted is ~0.78
    bool m_reduceMotion = false;
    bool m_reduceTransparency = false;
    bool m_increaseContrast = false;
};

} // namespace VisionGlass
