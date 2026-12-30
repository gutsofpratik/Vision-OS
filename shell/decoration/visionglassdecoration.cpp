// Vision OS foreign-window decoration. See the header for why this
// is a native KDecoration3 plugin and not only an Aurorae theme.
// Original drawing code; no Apple/Microsoft assets.
#include "visionglassdecoration.h"

#include <KDecoration3/DecoratedWindow>
#include <KDecoration3/DecorationSettings>
#include <KDecoration3/DecorationShadow>
#include <KPluginFactory>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QMap>
#include <QPainter>
#include <QPainterPath>
#include <QSettings>
#include <QStandardPaths>

#include <cmath>

namespace VisionGlass
{
namespace
{
// Geometry shared with first-party TrafficLights.qml: 12px discs,
// 8px gaps (20px hit cells), first disc edge 14px from the window
// edge, centres on one line. Titlebar is 30px: slimmer than the
// first-party 42px unified toolbar because a foreign browser still
// draws its own tab/address toolbar below it -- every extra pixel
// here is double chrome.
constexpr qreal kTitleBarHeight = 30.0;
constexpr qreal kSideBorder = 1.0;
constexpr qreal kBottomBorder = 1.0;
constexpr qreal kCornerRadius = 14.0;
constexpr qreal kResizeMargin = 7.0;
constexpr qreal kButtonCell = 20.0;
constexpr qreal kButtonLeft = 10.0; // cell x; disc edge = 14
constexpr qreal kButtonTop = 5.0;   // cell y; disc centre = 15

QColor withAlpha(QColor color, qreal alpha)
{
    color.setAlphaF(qBound(0.0, alpha, 1.0));
    return color;
}

// batch837 F4: identical semantics to glasspreferences.cpp
// storedBool/storedAlpha (batch458) -- QVariant::toBool() loads
// drift like "banana" as true. Local: plugin does not link glass-ui.
bool storedBool(const QVariant &v, bool fallback)
{
    if (v.typeId() == QMetaType::Bool)
        return v.toBool();
    if (v.typeId() == QMetaType::QString) {
        const QString t = v.toString().trimmed().toLower();
        if (t == QLatin1String("true") || t == QLatin1String("1"))
            return true;
        if (t == QLatin1String("false") || t == QLatin1String("0"))
            return false;
    }
    return fallback;
}
double storedAlpha(const QVariant &v, double fallback)
{
    bool ok = false;
    const double d = v.toDouble(&ok);
    if (!ok || !std::isfinite(d))
        return fallback;
    return qBound(0.0, d, 1.0);
}
// batch837 F8: one corner rule for paint/relayout/blur/outline.
CornerRadii cornerRadii(bool maximized, Qt::Edges adjacent)
{
    CornerRadii r{kCornerRadius, kCornerRadius, kCornerRadius, kCornerRadius};
    if (maximized || (adjacent & Qt::TopEdge)) { r.tl = 0; r.tr = 0; }
    if (adjacent & Qt::LeftEdge) { r.tl = 0; r.bl = 0; }
    if (adjacent & Qt::RightEdge) { r.tr = 0; r.br = 0; }
    if (adjacent & Qt::BottomEdge) { r.bl = 0; r.br = 0; }
    return r;
}
constexpr qreal kTileMinWidth = 150.0; // F8: tile yields below this

// One shared shadow per (active, scale): DecorationShadow is a
// 9-slice image, so it never regenerates on resize (the Aurorae
// v2 stale-shadow-after-resize artifact class cannot occur) and
// every foreign window reuses the same two images.
std::shared_ptr<KDecoration3::DecorationShadow> makeShadow(bool active,
                                                           qreal scale)
{
    static QMap<QString, std::shared_ptr<KDecoration3::DecorationShadow>>
        cache;
    const qreal s = qBound(0.5, scale, 4.0);
    const QString key = QStringLiteral("%1:%2")
                            .arg(active ? 1 : 0)
                            .arg(qRound(s * 100));
    if (auto it = cache.constFind(key); it != cache.constEnd())
        return it.value();

    // Padding: left/right 36, top 24, bottom 44 (shadow falls
    // below the window, mac grammar). Inner rect is the part the
    // window itself covers; KWin stretches the edges between the
    // corners, so the falloff must be smooth along each side.
    constexpr qreal padL = 36.0, padT = 24.0, padR = 36.0, padB = 44.0;
    constexpr qreal innerW = 80.0, innerH = 80.0;
    const QSize size(qRound((padL + innerW + padR) * s),
                     qRound((padT + innerH + padB) * s));
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    image.setDevicePixelRatio(s);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    const QRectF window(padL, padT + 6.0, innerW, innerH - 6.0);
    const qreal peak = active ? 0.34 : 0.20;
    // Layered rounded rects approximate a gaussian falloff; alpha
    // per layer is small so the composite is smooth, not banded.
    constexpr int layers = 22;
    for (int i = layers; i >= 1; --i) {
        const qreal grow = i * 1.35;
        const qreal t = 1.0 - qreal(i) / layers;
        const qreal alpha = peak * 0.055 * (0.25 + 0.75 * t * t);
        painter.setBrush(withAlpha(QColor(0, 0, 0), alpha));
        painter.drawRoundedRect(window.adjusted(-grow, -grow, grow, grow),
                                kCornerRadius + grow,
                                kCornerRadius + grow);
    }
    painter.end();

    auto shadow = std::make_shared<KDecoration3::DecorationShadow>();
    shadow->setShadow(image);
    shadow->setInnerShadowRect(QRectF(padL, padT, innerW, innerH));
    shadow->setPadding(QMarginsF(padL, padT, padR, padB));
    cache.insert(key, shadow);
    return shadow;
}

QPainterPath titleBarPath(const QRectF &rect, qreal topLeft,
                          qreal topRight, qreal bottomRight,
                          qreal bottomLeft)
{
    QPainterPath path;
    const qreal x = rect.x(), y = rect.y();
    const qreal w = rect.width(), h = rect.height();
    path.moveTo(x + topLeft, y);
    path.lineTo(x + w - topRight, y);
    if (topRight > 0)
        path.quadTo(x + w, y, x + w, y + topRight);
    path.lineTo(x + w, y + h - bottomRight);
    if (bottomRight > 0)
        path.quadTo(x + w, y + h, x + w - bottomRight, y + h);
    path.lineTo(x + bottomLeft, y + h);
    if (bottomLeft > 0)
        path.quadTo(x, y + h, x, y + h - bottomLeft);
    path.lineTo(x, y + topLeft);
    if (topLeft > 0)
        path.quadTo(x, y, x + topLeft, y);
    path.closeSubpath();
    return path;
}
} // namespace

Button::Button(KDecoration3::DecorationButtonType type,
               Decoration *decoration)
    : KDecoration3::DecorationButton(type, decoration)
    , m_decoration(decoration)
{
    if (type == KDecoration3::DecorationButtonType::Custom)
        return;
    m_press.setStartValue(1.0);
    m_press.setEndValue(0.88);
    m_press.setDuration(80);
    m_press.setEasingCurve(QEasingCurve::OutQuad);
    connect(&m_press, &QVariantAnimation::valueChanged, this,
            [this] { m_decoration->update(); });
    connect(this, &KDecoration3::DecorationButton::pressedChanged, this, [this] {
        if (m_decoration->reduceMotion()) {
            m_press.stop();
            m_press.setCurrentTime(0);
            return;
        }
        m_press.setDirection(isPressed() ? QAbstractAnimation::Forward
                                         : QAbstractAnimation::Backward);
        m_press.start();
    });
}

void Button::paint(QPainter *painter, const QRectF &repaintArea)
{
    Q_UNUSED(repaintArea)
    if (!isVisible())
        return;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    const QPointF centre = geometry().center();
    if (type() == KDecoration3::DecorationButtonType::Custom) {
        // Columns3 Tile button (prototype glyph exactly:
        // viewBox 24, stroke 2 round, rect 3,3 18x18 rx2,
        // M9 3v18, M15 3v18), 17px in a 28px hover pill --
        // same grammar as the first-party titlebar button.
        const bool live = isEnabled()
            && m_decoration->window()->isActive();
        if (isHovered() && live) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(withAlpha(
                m_decoration->darkAppearance()
                    ? QColor(255, 255, 255) : QColor(0, 0, 0),
                isPressed() ? 0.16 : 0.10));
            painter->drawRoundedRect(geometry(), 8.0, 8.0);
        }
        QColor ink = m_decoration->darkAppearance()
            ? QColor(0xf5, 0xf5, 0xf7) : QColor(0x1c, 0x1c, 0x20);
        ink.setAlphaF(live ? 0.92 : 0.45);
        const qreal u = 17.0 / 24.0; // glyph unit
        const QPointF o(centre.x() - 8.5, centre.y() - 8.5);
        auto pt = [&](qreal x, qreal y) {
            return QPointF(o.x() + x * u, o.y() + y * u);
        };
        QPen pen(ink, 2.0 * u, Qt::SolidLine, Qt::RoundCap,
                 Qt::RoundJoin);
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);
        painter->drawRoundedRect(
            QRectF(pt(3, 3), pt(21, 21)), 2.0 * u, 2.0 * u);
        painter->drawLine(pt(9, 3), pt(9, 21));
        painter->drawLine(pt(15, 3), pt(15, 21));
        painter->restore();
        return;
    }
    const bool active = m_decoration->window()->isActive();
    const bool live = isEnabled() && active;
    QColor disc;
    using Type = KDecoration3::DecorationButtonType;
    if (!live) {
        // Inactive window or disabled verb: grey disc, cluster
        // never shifts (fixed-size windows keep red/yellow/grey).
        disc = m_decoration->darkAppearance()
            ? QColor(0x8e, 0x8e, 0x93)
            : QColor(0xc7, 0xc7, 0xcc);
        disc.setAlphaF(isEnabled() ? 0.85 : 0.55);
    } else if (type() == Type::Close) {
        disc = QColor(0xff, 0x5f, 0x57);
    } else if (type() == Type::Minimize) {
        disc = QColor(0xfe, 0xbc, 0x2e);
    } else {
        disc = QColor(0x28, 0xc8, 0x40);
    }
    if (isPressed() && live)
        disc = disc.darker(118);
    painter->setPen(Qt::NoPen);
    painter->setBrush(disc);
    // Paint only. Keep the hit target fixed while matching TrafficLights.qml.
    if (live && !m_decoration->reduceMotion() && m_press.currentTime() > 0) {
        const qreal scale = m_press.currentValue().toReal();
        painter->translate(centre);
        painter->scale(scale, scale);
        painter->translate(-centre);
    }
    painter->drawEllipse(centre, 6.0, 6.0);

    // Glyphs appear cluster-wide (hovering any disc shows all
    // three), like macOS and first-party TrafficLights -- the
    // per-disc-only glyph was an Aurorae engine limit.
    if (m_decoration->clusterHovered() && isEnabled() && active) {
        QPen pen(withAlpha(QColor(0, 0, 0), isPressed() ? 0.65 : 0.55),
                 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);
        const qreal cx = centre.x(), cy = centre.y();
        if (type() == Type::Close) {
            painter->drawLine(QPointF(cx - 2.4, cy - 2.4),
                              QPointF(cx + 2.4, cy + 2.4));
            painter->drawLine(QPointF(cx + 2.4, cy - 2.4),
                              QPointF(cx - 2.4, cy + 2.4));
        } else if (type() == Type::Minimize) {
            painter->drawLine(QPointF(cx - 2.8, cy),
                              QPointF(cx + 2.8, cy));
        } else if (isChecked()) {
            // Restore: brackets point inward.
            QPainterPath path;
            path.moveTo(cx + 3.2, cy + 0.8);
            path.lineTo(cx + 0.8, cy + 0.8);
            path.lineTo(cx + 0.8, cy + 3.2);
            path.moveTo(cx - 3.2, cy - 0.8);
            path.lineTo(cx - 0.8, cy - 0.8);
            path.lineTo(cx - 0.8, cy - 3.2);
            painter->drawPath(path);
        } else {
            // Maximise: brackets point outward.
            QPainterPath path;
            path.moveTo(cx + 0.8, cy - 3.2);
            path.lineTo(cx + 3.2, cy - 3.2);
            path.lineTo(cx + 3.2, cy - 0.8);
            path.moveTo(cx - 0.8, cy + 3.2);
            path.lineTo(cx - 3.2, cy + 3.2);
            path.lineTo(cx - 3.2, cy + 0.8);
            painter->drawPath(path);
        }
    }
    painter->restore();
}

Decoration::Decoration(QObject *parent, const QVariantList &args)
    : KDecoration3::Decoration(parent, args)
{
}

bool Decoration::clusterHovered() const
{
    for (const Button *button : m_buttons) {
        if (button->isHovered() || button->isPressed())
            return true;
    }
    return false;
}

void Decoration::reloadAppearance()
{
    // Canonical appearance lives in the shared glass-ui store
    // (Settings writes it; the shell mirrors it into kwinrc
    // [Effect-glass] and asks KWin to reconfigure, which reaches
    // us as settings()->reconfigured()). Read the store first so
    // a decoration created before the shell's first sync is still
    // right; fall back to kwinrc, then to the shipped dark/Clear.
    QSettings shared(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-ui"));
    if (shared.contains(QStringLiteral("appearance/dark")))
        m_dark = storedBool(shared.value(QStringLiteral("appearance/dark"), true), true);
    if (shared.contains(QStringLiteral("appearance/glassAlpha")))
        m_glassAlpha = storedAlpha(shared.value(QStringLiteral("appearance/glassAlpha"), 0.2), m_glassAlpha);
    m_reduceMotion = storedBool(shared.value(QStringLiteral("a11y/reduceMotion"), false), false);
    m_reduceTransparency = storedBool(shared.value(QStringLiteral("a11y/reduceTransparency"), false), false);
    m_increaseContrast = storedBool(shared.value(QStringLiteral("a11y/a11y-display-increase-contrast"), false), false);
    if (!shared.contains(QStringLiteral("appearance/dark"))) {
        const QString config = QStandardPaths::locate(
            QStandardPaths::ConfigLocation, QStringLiteral("kwinrc"));
        if (!config.isEmpty()) {
            QSettings kwin(config, QSettings::IniFormat);
            m_dark = storedBool(kwin.value(QStringLiteral("Effect-glass/DarkAppearance"), true), true);
        }
    }
}

QColor Decoration::titleBarColor() const
{
    const bool active = window()->isActive();
    if (m_reduceTransparency || m_increaseContrast) {
        // Solid material: white in light, charcoal in dark --
        // never the milky-white-in-dark slab.
        return m_dark ? QColor(0x2c, 0x2c, 0x2e)
                      : QColor(0xf6, 0xf6, 0xf8);
    }
    // Clear (glassAlpha 0.2) stays translucent so the blur/glass
    // behind shows; Tinted (0.78) firms up. Inactive windows
    // recede. Alpha floor keeps caption/discs legible over a
    // bright wallpaper.
    // batch837 F5: Clear floor 0.62 was a near-solid slab beside
    // truly-clear first-party panels; 0.30 over blur is clear
    // glass, Tinted firms to 0.92, inactive recedes less.
    const qreal tint = qBound(0.0, (m_glassAlpha - 0.2) / 0.58, 1.0);
    qreal alpha = 0.30 + 0.62 * tint;
    if (!active)
        alpha -= 0.06;
    return withAlpha(m_dark ? QColor(0x1e, 0x1e, 0x22)
                            : QColor(0xf2, 0xf2, 0xf5),
                     alpha);
}

QColor Decoration::captionColor() const
{
    const bool active = window()->isActive();
    // batch837 F5: Increase Contrast strengthens caption too.
    if (m_dark)
        return withAlpha(QColor(0xf5, 0xf5, 0xf7), m_increaseContrast ? 1.0 : (active ? 0.95 : 0.72));
    return withAlpha(QColor(0x1c, 0x1c, 0x20), m_increaseContrast ? 1.0 : (active ? 0.92 : 0.68));
}

std::shared_ptr<KDecoration3::DecorationShadow>
Decoration::shadowFor(bool active) const
{
    return makeShadow(active, window()->nextScale());
}

void Decoration::refreshButtons()
{
    const bool titled = style() == KDecoration3::Style::Titled;
    auto *win = window();
    // batch837 F2: sync verb state paint depends on (grey disc
    // fixed-size, restore glyph maximised); never assume KWin did.
    const bool verbs[3] = {win->isCloseable(), win->isMinimizeable(), win->isMaximizeable()};
    for (int i = 0; i < m_buttons.size(); ++i) {
        m_buttons.at(i)->setVisible(titled);
        m_buttons.at(i)->setEnabled(verbs[i]);
    }
    if (m_buttons.size() == 3)
        m_buttons.at(2)->setChecked(win->isMaximized());
    if (m_tileButton) {
        // batch837 F3/F8: tile acts on ACTIVE window, live only
        // there and wide enough -- never another window's menu.
        m_tileButton->setVisible(titled && size().width() >= kTileMinWidth);
        m_tileButton->setEnabled(win->isResizeable() && window()->isActive());
    }
}

void Decoration::applyOutline(const CornerRadii &r)
{
    // batch837 F6: one outline, both styles. F5: IC strengthens.
    const qreal a = m_increaseContrast ? 0.45
        : (window()->isActive() ? (m_dark ? 0.20 : 0.16) : (m_dark ? 0.10 : 0.08));
    setBorderOutline(KDecoration3::BorderOutline(
        1.0, withAlpha(m_dark ? QColor(255,255,255) : QColor(0,0,0), a),
        KDecoration3::BorderRadius(r.tl, r.tr, r.br, r.bl)));
}

void Decoration::relayout()
{
    using Style = KDecoration3::Style;
    auto *win = window();
    const bool titled = style() == Style::Titled;
    const bool maximized = win->isMaximized();
    const Qt::Edges adjacent = win->adjacentScreenEdges();
    const bool shaded = win->isShaded();

    if (!titled) {
        // Shadow-only: client keeps its own toolbar/buttons; we
        // add shadow + outline + rounded clipping + resize edges.
        setBorders(QMarginsF(0, 0, 0, 0));
        setResizeOnlyBorders(win->isResizeable()
            ? QMarginsF(kResizeMargin, kResizeMargin, kResizeMargin,
                        kResizeMargin)
            : QMarginsF(0, 0, 0, 0));
        setTitleBar(QRectF());
        CornerRadii r = cornerRadii(maximized, adjacent);
        if (maximized) r = {0, 0, 0, 0}; // CSD maximised: square all
        setBorderRadius(KDecoration3::BorderRadius(r.tl, r.tr, r.br, r.bl));
        applyOutline(r);
        setShadow(maximized ? nullptr : shadowFor(win->isActive()));
        setBlurRegion(QRegion());
        setOpaque(false);
        refreshButtons();
        return;
    }

    const qreal left = (maximized || (adjacent & Qt::LeftEdge))
        ? 0.0 : kSideBorder;
    const qreal right = (maximized || (adjacent & Qt::RightEdge))
        ? 0.0 : kSideBorder;
    const qreal bottom = (maximized || shaded
                          || (adjacent & Qt::BottomEdge))
        ? 0.0 : kBottomBorder;
    setBorders(QMarginsF(left, kTitleBarHeight, right, bottom));
    // Resize-only margins outside the frame: edges/corners grab
    // for resize (with resize cursors) without visible borders.
    // Maximised windows do not resize.
    setResizeOnlyBorders(!maximized && win->isResizeable()
        ? QMarginsF(kResizeMargin, kResizeMargin, kResizeMargin,
                    kResizeMargin)
        : QMarginsF(0, 0, 0, 0));
    // Title bar interaction area starts below the top resize
    // strip so the top edge/corner resize instead of move.
    setTitleBar(QRectF(0, 3.0, size().width(), kTitleBarHeight - 3.0)); // F8 3px strip

    // Corners: rounded everywhere normally; maximised keeps the
    // bottom radius (flush under the menu bar, Dock visible --
    // first-party GlassWindow grammar); a corner touching a
    // screen edge goes square on that side.
    const CornerRadii radii = cornerRadii(maximized, adjacent);
    const qreal tl = radii.tl, tr = radii.tr, br = radii.br, bl = radii.bl;
    setBorderRadius(KDecoration3::BorderRadius(tl, tr, br, bl));
    applyOutline(radii);
    setShadow(maximized ? nullptr : shadowFor(win->isActive()));
    setOpaque(m_reduceTransparency || m_increaseContrast);

    // Blur only behind the titlebar glass, exactly its shape.
    if (m_reduceTransparency || m_increaseContrast) {
        setBlurRegion(QRegion());
    } else {
        const QPainterPath path = titleBarPath(
            QRectF(0, 0, size().width(), kTitleBarHeight), tl, tr,
            shaded ? br : 0.0, shaded ? bl : 0.0);
        setBlurRegion(QRegion(path.toFillPolygon().toPolygon()));
    }

    for (int i = 0; i < m_buttons.size(); ++i) {
        m_buttons.at(i)->setGeometry(QRectF(
            kButtonLeft + i * kButtonCell, kButtonTop, kButtonCell,
            kButtonCell));
    }
    if (m_tileButton)
        m_tileButton->setGeometry(QRectF(
            size().width() - 38.0, 1.0, 28.0, 28.0));
    refreshButtons();
}

bool Decoration::init()
{
    reloadAppearance();
    using Type = KDecoration3::DecorationButtonType;
    const Type types[] = {Type::Close, Type::Minimize, Type::Maximize};
    for (Type type : types) {
        auto *button = new Button(type, this);
        m_buttons.append(button);
        // Cluster hover: any disc entering/leaving repaints all.
        connect(button, &KDecoration3::DecorationButton::pointerEntered,
                this, [this] { update(); });
        connect(button, &KDecoration3::DecorationButton::pointerLeft,
                this, [this] { update(); });
        connect(button, &KDecoration3::DecorationButton::pressedChanged,
                this, [this] { update(); });
    }
    // batch837 F1: left only like mac -- right/middle never act.
    connect(m_buttons.at(0), &KDecoration3::DecorationButton::clicked, this,
            [this](Qt::MouseButton button) { if (button == Qt::LeftButton) requestClose(); });
    connect(m_buttons.at(1), &KDecoration3::DecorationButton::clicked, this,
            [this](Qt::MouseButton button) { if (button == Qt::LeftButton) requestMinimize(); });
    connect(m_buttons.at(2), &KDecoration3::DecorationButton::clicked, this,
            [this](Qt::MouseButton button) {
                if (button == Qt::LeftButton)
                    requestToggleMaximization(Qt::MouseButtons(button));
            });
    // batch837 F9: AT/tooltip names via property bag.
    const char *names[3] = {"Close window", "Minimise window", "Zoom window"};
    for (int i = 0; i < 3; ++i) {
        m_buttons.at(i)->setProperty("accessibleName", QString::fromLatin1(names[i]));
        m_buttons.at(i)->setProperty("toolTip", QString::fromLatin1(names[i]));
    }
    // Columns3 Tile button, titlebar right. Click fires the
    // glass-tile-menu KWin action: the tile manager reports
    // this window's anchor and the shell opens its Tile menu
    // there (same menu as first-party windows + Window > Tile).
    m_tileButton = new Button(Type::Custom, this);
    m_tileButton->setProperty("accessibleName", QStringLiteral("Tile window"));
    m_tileButton->setProperty("toolTip", QStringLiteral("Tile window"));
    connect(m_tileButton,
            &KDecoration3::DecorationButton::pointerEntered,
            this, [this] { update(); });
    connect(m_tileButton,
            &KDecoration3::DecorationButton::pointerLeft,
            this, [this] { update(); });
    connect(m_tileButton,
            &KDecoration3::DecorationButton::pressedChanged,
            this, [this] { update(); });
    connect(m_tileButton,
            &KDecoration3::DecorationButton::clicked, this,
            [this](Qt::MouseButton button) {
                if (button != Qt::LeftButton || !window()->isActive())
                    return;
                QDBusMessage call = QDBusMessage::createMethodCall(
                    QStringLiteral("org.kde.kglobalaccel"),
                    QStringLiteral("/component/kwin"),
                    QStringLiteral(
                        "org.kde.kglobalaccel.Component"),
                    QStringLiteral("invokeShortcut"));
                call << QStringLiteral("glass-tile-menu");
                QDBusConnection::sessionBus().asyncCall(call);
            });

    auto *win = window();
    const auto relayoutAndUpdate = [this] {
        relayout();
        update();
    };
    connect(win, &KDecoration3::DecoratedWindow::activeChanged, this,
            relayoutAndUpdate);
    connect(win, &KDecoration3::DecoratedWindow::captionChanged, this,
            [this] { update(); });
    connect(win, &KDecoration3::DecoratedWindow::maximizedChanged,
            this, relayoutAndUpdate);
    connect(win,
            &KDecoration3::DecoratedWindow::maximizedHorizontallyChanged,
            this, relayoutAndUpdate);
    connect(win,
            &KDecoration3::DecoratedWindow::maximizedVerticallyChanged,
            this, relayoutAndUpdate);
    connect(win, &KDecoration3::DecoratedWindow::shadedChanged, this,
            relayoutAndUpdate);
    connect(win,
            &KDecoration3::DecoratedWindow::adjacentScreenEdgesChanged,
            this, relayoutAndUpdate);
    connect(win, &KDecoration3::DecoratedWindow::sizeChanged, this,
            relayoutAndUpdate);
    connect(win, &KDecoration3::DecoratedWindow::scaleChanged, this,
            relayoutAndUpdate);
    connect(win, &KDecoration3::DecoratedWindow::nextScaleChanged,
            this, relayoutAndUpdate);
    connect(win, &KDecoration3::DecoratedWindow::resizeableChanged,
            this, relayoutAndUpdate);
    connect(win, &KDecoration3::DecoratedWindow::closeableChanged, this, relayoutAndUpdate);
    connect(win, &KDecoration3::DecoratedWindow::minimizeableChanged, this, relayoutAndUpdate);
    connect(win, &KDecoration3::DecoratedWindow::maximizeableChanged, this, relayoutAndUpdate);
    if (auto settings = this->settings()) {
        connect(settings.get(),
                &KDecoration3::DecorationSettings::reconfigured, this,
                [this] {
                    reloadAppearance();
                    relayout();
                    update();
                });
        connect(settings.get(),
                &KDecoration3::DecorationSettings::fontChanged, this,
                [this] { update(); });
    }
    relayout();
    return true;
}

void Decoration::paint(QPainter *painter, const QRectF &repaintArea)
{
    Q_UNUSED(repaintArea)
    if (style() != KDecoration3::Style::Titled)
        return;
    auto *win = window();
    const qreal w = size().width();
    if (w <= 0)
        return;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setRenderHint(QPainter::TextAntialiasing);

    const bool maximized = win->isMaximized();
    const Qt::Edges adjacent = win->adjacentScreenEdges();
    const CornerRadii radii = cornerRadii(maximized, adjacent);
    const qreal tl = radii.tl, tr = radii.tr;
    const bool shaded = win->isShaded();
    const QRectF bar(0, 0, w, kTitleBarHeight);
    const QPainterPath path = titleBarPath(bar, tl, tr,
        shaded ? radii.br : 0.0, shaded ? radii.bl : 0.0);
    QLinearGradient gradient(bar.topLeft(), bar.bottomLeft());
    const QColor base = titleBarColor();
    gradient.setColorAt(0.0, base.lighter(m_dark ? 112 : 103));
    gradient.setColorAt(1.0, base);
    painter->setPen(Qt::NoPen);
    painter->setBrush(gradient);
    painter->drawPath(path);
    // Dec 26: no painted top specular hairline (fake rim
    // on the window corner in Pratik's photo); the title
    // bar gradient + separator below are the whole edge.
    if (!shaded) {
        painter->setPen(QPen(
            withAlpha(m_dark ? QColor(0, 0, 0) : QColor(0, 0, 0),
                      m_dark ? 0.35 : 0.12),
            1.0));
        painter->drawLine(QPointF(0, kTitleBarHeight - 0.5),
                          QPointF(w, kTitleBarHeight - 0.5));
    }

    // batch837 F7/F8: centred on WINDOW (symmetric margins),
    // newlines stripped, user font size honoured, caption yields
    // narrow. Empty caption: no app-name API, honest blank.
    QString captionClean = win->caption();
    captionClean.replace(QLatin1Char('\n'), QLatin1Char(' '));
    captionClean.replace(QLatin1Char('\r'), QLatin1Char(' '));
    captionClean.replace(QLatin1Char('\t'), QLatin1Char(' '));
    captionClean = captionClean.trimmed();
    const qreal symMargin = kButtonLeft + 3 * kButtonCell + 8.0;
    if (!captionClean.isEmpty() && w > 2 * symMargin + 24.0) {
        QFont font = settings() ? settings()->font() : QFont();
        font.setFamily(QStringLiteral("Inter"));
        const int userPx = font.pixelSize();
        font.setPixelSize(userPx > 0 ? qBound(11, userPx, 16) : 13);
        font.setWeight(QFont::DemiBold);
        painter->setFont(font);
        painter->setPen(captionColor());
        const QRectF textRect(symMargin, 0, w - 2 * symMargin, kTitleBarHeight);
        const QFontMetricsF metrics(font);
        painter->drawText(textRect, Qt::AlignHCenter | Qt::AlignVCenter,
            metrics.elidedText(captionClean, Qt::ElideMiddle, textRect.width()));
    }

    for (Button *button : m_buttons)
        button->paint(painter, repaintArea);
    if (m_tileButton)
        m_tileButton->paint(painter, repaintArea);
    painter->restore();
}

} // namespace VisionGlass

K_PLUGIN_FACTORY_WITH_JSON(VisionGlassFactory, "visionglass.json",
                           registerPlugin<VisionGlass::Decoration>();)

#include "visionglassdecoration.moc"
