#include "fluent.h"

#include <QApplication>
#include <QEnterEvent>
#include <QEvent>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QStyle>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QResizeEvent>
#include <QStyleFactory>

#include <cmath>

namespace Fluent {
namespace {

Palette g_pal;
QColor g_accent(0x4F, 0x9D, 0xFF);
QString g_family;
const double kPi = 3.14159265358979323846;

QString cssColor(const QColor &c) {
    return QString("rgba(%1,%2,%3,%4)")
        .arg(c.red()).arg(c.green()).arg(c.blue())
        .arg(QString::number(c.alphaF(), 'f', 3));
}

void buildPalette(bool dark) {
    Palette &p = g_pal;
    p.dark = dark;
    if (dark) {
        p.window     = QColor(0x14, 0x16, 0x1B);
        p.windowAlt  = QColor(0x1B, 0x1E, 0x25);
        p.card       = QColor(0x21, 0x24, 0x2C);
        p.cardSoft   = QColor(0x1A, 0x1D, 0x24);
        p.stroke     = QColor(0x36, 0x3B, 0x47);
        p.strokeSoft = QColor(0x2B, 0x30, 0x3A);
        p.text       = QColor(0xF3, 0xF5, 0xF9);
        p.textDim    = QColor(0xA5, 0xAB, 0xB8);
        p.textFaint  = QColor(0x76, 0x7C, 0x8B);
        p.hover      = QColor(255, 255, 255, 26);
        p.press      = QColor(255, 255, 255, 40);
    } else {
        p.window     = QColor(0xEC, 0xEF, 0xF5);
        p.windowAlt  = QColor(0xF8, 0xFA, 0xFD);
        p.card       = QColor(0xFF, 0xFF, 0xFF);
        p.cardSoft   = QColor(0xF3, 0xF5, 0xFA);
        p.stroke     = QColor(0xD7, 0xDC, 0xE6);
        p.strokeSoft = QColor(0xE5, 0xE9, 0xF1);
        p.text       = QColor(0x16, 0x19, 0x1F);
        p.textDim    = QColor(0x58, 0x5E, 0x6C);
        p.textFaint  = QColor(0x89, 0x8F, 0x9C);
        p.hover      = QColor(0, 0, 0, 14);
        p.press      = QColor(0, 0, 0, 24);
    }
    p.accent      = g_accent;
    p.accentHover = mix(g_accent, dark ? QColor(255, 255, 255) : QColor(0, 0, 0), dark ? 0.16 : 0.10);
    p.accentSoft  = alpha(g_accent, dark ? 48 : 34);
    const qreal luma = 0.2126 * g_accent.redF() + 0.7152 * g_accent.greenF() + 0.0722 * g_accent.blueF();
    p.onAccent = luma > 0.62 ? QColor(0x0B, 0x10, 0x18) : QColor(0xFF, 0xFF, 0xFF);
}

QString pickFamily() {
    static const QStringList wanted = {
        "Inter", "Segoe UI Variable Text", "Segoe UI", "SF Pro Text",
        "Noto Sans", "Cantarell", "Ubuntu", "DejaVu Sans"
    };
    const QStringList have = QFontDatabase::families();
    for (const QString &want : wanted)
        for (const QString &f : have)
            if (f.compare(want, Qt::CaseInsensitive) == 0) return f;
    return QString();
}

void drawGlyph(QPainter &p, Glyph glyph, const QRectF &r, const QColor &color) {
    if (glyph == Glyph::None) return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    const qreal w = r.width();
    const qreal h = r.height();
    switch (glyph) {
    case Glyph::Play: {
        QPainterPath path;
        path.moveTo(r.left() + w * 0.30, r.top() + h * 0.16);
        path.lineTo(r.left() + w * 0.84, r.center().y());
        path.lineTo(r.left() + w * 0.30, r.bottom() - h * 0.16);
        path.closeSubpath();
        p.drawPath(path);
        break;
    }
    case Glyph::Stop:
        p.drawRoundedRect(QRectF(r.left() + w * 0.26, r.top() + h * 0.26, w * 0.48, h * 0.48), 2.5, 2.5);
        break;
    case Glyph::Grid: {
        const qreal s = w * 0.34;
        const qreal gap = w * 0.16;
        for (int i = 0; i < 2; ++i)
            for (int j = 0; j < 2; ++j)
                p.drawRoundedRect(QRectF(r.left() + i * (s + gap), r.top() + j * (s + gap), s, s), 2, 2);
        break;
    }
    case Glyph::Gear: {
        QPen pen(color);
        pen.setWidthF(1.7);
        pen.setCapStyle(Qt::RoundCap);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        const QPointF c = r.center();
        const qreal rad = w * 0.30;
        p.drawEllipse(c, rad, rad);
        for (int i = 0; i < 8; ++i) {
            const qreal a = i * kPi / 4.0;
            p.drawLine(QPointF(c.x() + std::cos(a) * rad, c.y() + std::sin(a) * rad),
                       QPointF(c.x() + std::cos(a) * (rad + w * 0.17), c.y() + std::sin(a) * (rad + w * 0.17)));
        }
        break;
    }
    case Glyph::Download: {
        p.drawRoundedRect(QRectF(r.left() + w * 0.22, r.bottom() - h * 0.28, w * 0.56, h * 0.13), 1.6, 1.6);
        QPainterPath path;
        path.moveTo(r.left() + w * 0.35, r.top() + h * 0.14);
        path.lineTo(r.left() + w * 0.65, r.top() + h * 0.14);
        path.lineTo(r.left() + w * 0.65, r.top() + h * 0.44);
        path.lineTo(r.left() + w * 0.80, r.top() + h * 0.44);
        path.lineTo(r.center().x(), r.top() + h * 0.70);
        path.lineTo(r.left() + w * 0.20, r.top() + h * 0.44);
        path.lineTo(r.left() + w * 0.35, r.top() + h * 0.44);
        path.closeSubpath();
        p.drawPath(path);
        break;
    }
    case Glyph::Menu: {
        // Three soft bars, the usual "open the navigation" mark.
        const qreal barH = h * 0.13;
        const qreal barW = w * 0.56;
        for (int i = 0; i < 3; ++i)
            p.drawRoundedRect(QRectF(r.center().x() - barW / 2,
                                     r.top() + h * 0.24 + i * h * 0.21,
                                     barW, barH), barH / 2, barH / 2);
        break;
    }
    case Glyph::Warning: {
        // A triangle with the exclamation mark cut out of it. The cut is made
        // on a small image first so nothing behind the glyph is touched.
        QImage img(qMax(1, int(std::ceil(w))), qMax(1, int(std::ceil(h))),
                   QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter ip(&img);
        ip.setRenderHint(QPainter::Antialiasing, true);
        QPainterPath tri;
        tri.moveTo(w / 2.0, h * 0.08);
        tri.lineTo(w * 0.96, h * 0.90);
        tri.lineTo(w * 0.04, h * 0.90);
        tri.closeSubpath();
        ip.setPen(Qt::NoPen);
        ip.setBrush(color);
        ip.drawPath(tri);
        ip.setCompositionMode(QPainter::CompositionMode_Clear);
        ip.setBrush(Qt::black);
        ip.drawRoundedRect(QRectF(w / 2.0 - w * 0.05, h * 0.30, w * 0.10, h * 0.34), 1.2, 1.2);
        ip.drawEllipse(QPointF(w / 2.0, h * 0.74), w * 0.055, w * 0.055);
        ip.end();
        p.drawImage(r.topLeft(), img);
        break;
    }
    case Glyph::Note: {
        p.drawEllipse(QPointF(r.left() + w * 0.34, r.bottom() - h * 0.22), w * 0.16, h * 0.13);
        p.drawRoundedRect(QRectF(r.left() + w * 0.46, r.top() + h * 0.14, w * 0.10, h * 0.62), 1.5, 1.5);
        QPainterPath flag;
        flag.moveTo(r.left() + w * 0.54, r.top() + h * 0.14);
        flag.quadTo(r.left() + w * 0.86, r.top() + h * 0.26, r.left() + w * 0.72, r.top() + h * 0.52);
        flag.quadTo(r.left() + w * 0.70, r.top() + h * 0.30, r.left() + w * 0.54, r.top() + h * 0.32);
        flag.closeSubpath();
        p.drawPath(flag);
        break;
    }
    default:
        break;
    }
    p.restore();
}

} // namespace

QColor mix(const QColor &a, const QColor &b, qreal t) {
    t = qBound(0.0, t, 1.0);
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t,
                            a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t,
                            a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

QColor alpha(const QColor &c, int a) {
    QColor out = c;
    out.setAlpha(qBound(0, a, 255));
    return out;
}

Palette &pal() { return g_pal; }
bool isDark() { return g_pal.dark; }
QColor accent() { return g_accent; }

void setAccent(const QColor &color) {
    if (!color.isValid()) return;
    g_accent = color;
    buildPalette(g_pal.dark);
    refresh();
}

void setDark(bool dark) {
    if (g_family.isEmpty()) g_family = pickFamily();
    buildPalette(dark);
    QPalette qp;
    qp.setColor(QPalette::Window, g_pal.window);
    qp.setColor(QPalette::WindowText, g_pal.text);
    qp.setColor(QPalette::Base, g_pal.cardSoft);
    qp.setColor(QPalette::AlternateBase, g_pal.card);
    qp.setColor(QPalette::Text, g_pal.text);
    qp.setColor(QPalette::Button, g_pal.card);
    qp.setColor(QPalette::ButtonText, g_pal.text);
    qp.setColor(QPalette::Highlight, g_pal.accent);
    qp.setColor(QPalette::HighlightedText, g_pal.onAccent);
    qp.setColor(QPalette::ToolTipBase, g_pal.card);
    qp.setColor(QPalette::ToolTipText, g_pal.text);
    qp.setColor(QPalette::PlaceholderText, g_pal.textFaint);
    qp.setColor(QPalette::Disabled, QPalette::Text, g_pal.textFaint);
    qp.setColor(QPalette::Disabled, QPalette::ButtonText, g_pal.textFaint);
    if (auto *app = qobject_cast<QApplication *>(QCoreApplication::instance())) {
        app->setPalette(qp);
        app->setStyleSheet(styleSheet());
    }
    refresh();
}

void install(QApplication *app, bool dark) {
    if (!app) return;
    if (QStyle *fusion = QStyleFactory::create("Fusion")) QApplication::setStyle(fusion);
    g_family = pickFamily();
    QFont f = font(14);
    app->setFont(f);
    setDark(dark);
}

void refresh() {
    if (auto *app = qobject_cast<QApplication *>(QCoreApplication::instance())) {
        app->setStyleSheet(styleSheet());
        for (QWidget *w : QApplication::allWidgets())
            if (w) w->update();
    }
}

QFont font(int pixels, int weight) {
    QFont f;
    if (!g_family.isEmpty()) f.setFamily(g_family);
    f.setPixelSize(pixels);
    f.setWeight(QFont::Weight(weight));
    f.setStyleStrategy(QFont::PreferAntialias);
    return f;
}

QString styleSheet() {
    const Palette &p = g_pal;
    QString qss = QStringLiteral(
        "QWidget { color: @text; font-size: 14px; }\n"
        "QMainWindow, QDialog { background: @window; }\n"
        "QToolTip { background: @card; color: @text; border: 1px solid @stroke; border-radius: 6px; padding: 6px 9px; }\n"
        "QLabel { background: transparent; }\n"
        "QLabel#h1 { font-size: 26px; font-weight: 700; color: @text; }\n"
        "QLabel#h2 { font-size: 15px; font-weight: 600; color: @text; }\n"
        "QLabel#sub { font-size: 13px; color: @dim; }\n"
        "QLabel#field { font-size: 11px; font-weight: 600; color: @dim; }\n"
        // The logo carries a picture, so it only rounds the corners.
 "QLabel#logo { background: transparent; border-radius: 11px; }\n"
 "QLabel#logoLetter { background: @accent; color: @onAccent; border-radius: 11px; font-size: 19px; font-weight: 700; }\n"
        "QLabel#brand { font-size: 16px; font-weight: 700; color: @text; }\n"
        "QLabel#brandSub { font-size: 10px; font-weight: 600; color: @faint; }\n"
        "QPlainTextEdit { background: @cardSoft; border: 1px solid @strokeSoft; border-radius: 9px; padding: 8px 10px; color: @text; font-size: 14px; selection-background-color: @accent; selection-color: @onAccent; }\n"
        "QPlainTextEdit:focus { border: 1px solid @accent; }\n"
        "QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }\n"
        "QScrollBar::handle:vertical { background: @stroke; min-height: 32px; border-radius: 3px; }\n"
        "QScrollBar::handle:vertical:hover { background: @faint; }\n"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }\n"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }\n"
        "QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }\n"
        "QScrollBar::handle:horizontal { background: @stroke; min-width: 32px; border-radius: 3px; }\n"
        "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0px; }\n"
        "QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: transparent; }\n"
        "QSpinBox { background: @cardSoft; border: 1px solid @strokeSoft; border-radius: 9px; padding: 6px 12px; color: @text; font-size: 15px; font-weight: 600; }\n"
        "QSpinBox:focus { border: 1px solid @accent; }\n"
        "QSpinBox::up-button, QSpinBox::down-button { width: 0px; height: 0px; border: none; }\n"
        "QSlider { background: transparent; }\n"
        "QSlider::groove:horizontal { height: 4px; background: @stroke; border-radius: 2px; }\n"
        "QSlider::sub-page:horizontal { background: @accent; border-radius: 2px; }\n"
        "QSlider::handle:horizontal { width: 16px; height: 16px; margin: -7px 0; border-radius: 8px; background: @accent; border: 2px solid @card; }\n"
        "QSlider::handle:horizontal:hover { background: @accentHover; }\n"
        "QScrollArea { background: transparent; border: none; }\n"
        "QScrollArea > QWidget, QScrollArea > QWidget > QWidget { background: transparent; }\n"
       
        "QPushButton#bassButton { background: @cardSoft; border: 1px solid @strokeSoft; border-radius: 7px; color: @text; font-size: 12px; font-weight: 600; padding: 0px; }\n"
        "QPushButton#bassButton:hover { background: @hover; border-color: @stroke; }\n"
        "QPushButton#bassButton[kind=\"bass\"] { background: @accentSoft; border-color: @accent; }\n"
        "QPushButton#bassButton:checked { background: @accent; color: @onAccent; border-color: @accent; }\n"
        "QMenu { background: @card; border: 1px solid @stroke; border-radius: 8px; padding: 6px; }\n"
        "QMenu::item { padding: 6px 20px; border-radius: 6px; }\n"
        "QMenu::item:selected { background: @accentSoft; }\n"
    );
    const QList<QPair<QString, QColor>> tokens = {
        {"@accentSoft", p.accentSoft},
        {"@accentHover", p.accentHover},
        {"@accent", p.accent},
        {"@onAccent", p.onAccent},
        {"@strokeSoft", p.strokeSoft},
        {"@stroke", p.stroke},
        {"@cardSoft", p.cardSoft},
        {"@card", p.card},
        {"@windowAlt", p.windowAlt},
        {"@window", p.window},
        {"@textFaint", p.textFaint},
        {"@textDim", p.textDim},
        {"@text", p.text},
        {"@dim", p.textDim},
        {"@faint", p.textFaint},
        {"@hover", p.hover},
    };
    for (const auto &t : tokens) qss.replace(t.first, cssColor(t.second));
    return qss;
}

// ---------------------------------------------------------------- Card

Card::Card(QWidget *parent) : QFrame(parent) {
    setAttribute(Qt::WA_StyledBackground, false);
    setFrameShape(QFrame::NoFrame);
}

void Card::setRadius(int radius) { m_radius = radius; update(); }
void Card::setSoft(bool soft) { m_soft = soft; update(); }
void Card::setStrongShadow(bool strong) { m_strong = strong; update(); }

void Card::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const Palette &t = pal();
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const int layers = m_strong ? 5 : 3;
    for (int i = layers; i >= 1; --i) {
        const QRectF s = r.adjusted(-i * 1.4, i * 0.4, i * 1.4, i * 1.8);
        QColor shade(0, 0, 0, (t.dark ? 16 : 10) + i * 2);
        if (m_strong) shade.setAlpha(shade.alpha() + 10);
        p.setPen(Qt::NoPen);
        p.setBrush(shade);
        p.drawRoundedRect(s, m_radius + i * 1.1, m_radius + i * 1.1);
    }
    QPainterPath path;
    path.addRoundedRect(r, m_radius, m_radius);
    p.fillPath(path, m_soft ? t.cardSoft : t.card);
    QLinearGradient shine(r.topLeft(), r.bottomLeft());
    shine.setColorAt(0.0, QColor(255, 255, 255, t.dark ? 16 : 0));
    shine.setColorAt(0.16, QColor(255, 255, 255, 0));
    p.fillPath(path, shine);
    QPen pen(alpha(t.stroke, t.dark ? 210 : 255));
    pen.setWidthF(1.0);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
}

// ---------------------------------------------------------------- Mica

Mica::Mica(QWidget *parent) : QWidget(parent) {
    setAutoFillBackground(false);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
}

void Mica::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const Palette &t = pal();
    QLinearGradient base(0, 0, width() * 0.35, height());
    base.setColorAt(0.0, t.windowAlt);
    base.setColorAt(1.0, t.window);
    p.fillRect(rect(), base);
    QRadialGradient bloom(QPointF(width() * 0.14, -height() * 0.10), qMax(width(), height()) * 0.75);
    bloom.setColorAt(0.0, alpha(t.accent, t.dark ? 52 : 30));
    bloom.setColorAt(1.0, alpha(t.accent, 0));
    p.fillRect(rect(), bloom);
    QRadialGradient bloom2(QPointF(width() * 1.02, height() * 1.05), qMax(width(), height()) * 0.65);
    bloom2.setColorAt(0.0, alpha(QColor(0xA7, 0x8B, 0xFA), t.dark ? 38 : 20));
    bloom2.setColorAt(1.0, alpha(QColor(0xA7, 0x8B, 0xFA), 0));
    p.fillRect(rect(), bloom2);
}

// ---------------------------------------------------------------- NavButton

NavButton::NavButton(Glyph glyph, const QString &text, QWidget *parent)
    : QAbstractButton(parent), m_glyph(glyph) {
    setText(text);
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFixedHeight(42);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_anim.setDuration(140);
    m_anim.setEasingCurve(QEasingCurve::OutCubic);
    connect(&m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        m_hover = v.toReal();
        update();
    });
}

QSize NavButton::sizeHint() const { return QSize(200, 42); }

void NavButton::setSelected(bool selected) {
    if (m_selected == selected) return;
    m_selected = selected;
    update();
}

void NavButton::animate(qreal target) {
    m_anim.stop();
    m_anim.setStartValue(m_hover);
    m_anim.setEndValue(target);
    m_anim.start();
}

void NavButton::enterEvent(QEnterEvent *e) { animate(1.0); QAbstractButton::enterEvent(e); }
void NavButton::leaveEvent(QEvent *e) { animate(0.0); QAbstractButton::leaveEvent(e); }

void NavButton::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const Palette &t = pal();
    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
    const qreal radius = 10.0;
    if (m_selected) {
        p.setPen(Qt::NoPen);
        p.setBrush(alpha(t.accent, t.dark ? 54 : 40));
        p.drawRoundedRect(r, radius, radius);
        p.setBrush(t.accent);
        p.drawRoundedRect(QRectF(r.left() + 6, r.center().y() - 9, 3.5, 18), 1.75, 1.75);
    } else if (m_hover > 0.01) {
        p.setPen(Qt::NoPen);
        p.setBrush(alpha(t.hover, int(t.hover.alpha() * m_hover)));
        p.drawRoundedRect(r, radius, radius);
    }
    const QColor fg = m_selected ? t.text : mix(t.textDim, t.text, m_hover);
    drawGlyph(p, m_glyph, QRectF(r.left() + 17, r.center().y() - 9, 18, 18),
              m_selected ? t.accent : mix(t.textDim, t.accent, m_hover * 0.6));
    p.setPen(fg);
    p.setFont(Fluent::font(14, m_selected ? QFont::DemiBold : QFont::Medium));
    p.drawText(QRectF(r.left() + 46, r.top(), r.width() - 56, r.height()),
               Qt::AlignVCenter | Qt::AlignLeft, text());
}

// ---------------------------------------------------------------- PushButton

PushButton::PushButton(const QString &text, Kind kind, QWidget *parent)
    : QAbstractButton(parent), m_kind(kind) {
    setText(text);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_hoverAnim.setDuration(120);
    m_pressAnim.setDuration(90);
    connect(&m_hoverAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { m_hover = v.toReal(); update(); });
    connect(&m_pressAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { m_press = v.toReal(); update(); });
}

void PushButton::setKind(Kind kind) { m_kind = kind; update(); }
void PushButton::setGlyph(Glyph glyph) { m_glyph = glyph; updateGeometry(); update(); }
void PushButton::setCompact(bool compact) { m_compact = compact; updateGeometry(); update(); }

void PushButton::animate(QVariantAnimation &anim, qreal &field, qreal target) {
    anim.stop();
    anim.setStartValue(field);
    anim.setEndValue(target);
    anim.setEasingCurve(QEasingCurve::OutCubic);
    anim.start();
}

void PushButton::enterEvent(QEnterEvent *e) { animate(m_hoverAnim, m_hover, 1.0); QAbstractButton::enterEvent(e); }
void PushButton::leaveEvent(QEvent *e) { animate(m_hoverAnim, m_hover, 0.0); QAbstractButton::leaveEvent(e); }
void PushButton::mousePressEvent(QMouseEvent *e) { QAbstractButton::mousePressEvent(e); animate(m_pressAnim, m_press, 1.0); }
void PushButton::mouseReleaseEvent(QMouseEvent *e) { QAbstractButton::mouseReleaseEvent(e); animate(m_pressAnim, m_press, 0.0); }

QSize PushButton::sizeHint() const {
    const QFontMetricsF fm(Fluent::font(14, QFont::DemiBold));
    const int pad = m_compact ? 26 : 44;
    const int glyphSpace = (m_glyph == Glyph::None) ? 0 : 24;
    return QSize(int(fm.horizontalAdvance(text()) + pad + glyphSpace), m_compact ? 32 : 40);
}

void PushButton::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const Palette &t = pal();
    const bool enabled = isEnabled();
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal radius = 9.0;
    QColor bg;
    QColor fg;
    QColor border = Qt::transparent;
    if (m_kind == Primary) {
        bg = mix(mix(t.accent, QColor(255, 255, 255), m_hover * 0.14), QColor(0, 0, 0), m_press * 0.12);
        fg = t.onAccent;
    } else if (m_kind == Subtle) {
        bg = mix(t.cardSoft, t.dark ? QColor(255, 255, 255) : QColor(0, 0, 0), m_hover * 0.06 + m_press * 0.04);
        fg = t.text;
        border = alpha(t.stroke, 230);
    } else {
        bg = alpha(t.hover, int(m_hover * 40 + m_press * 30));
        fg = mix(t.textDim, t.text, m_hover);
    }
    if (!enabled) {
        bg = alpha(t.strokeSoft, 120);
        fg = t.textFaint;
        border = Qt::transparent;
    }
    if (bg.alpha() > 0) {
        p.setPen(Qt::NoPen);
        p.setBrush(bg);
        p.drawRoundedRect(r, radius, radius);
    }
    if (border.alpha() > 0) {
        p.setPen(QPen(border, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r, radius, radius);
    }
    const QFont fnt = Fluent::font(m_compact ? 13 : 14, QFont::DemiBold);
    p.setFont(fnt);
    const QFontMetricsF fm(fnt);
    const qreal textW = fm.horizontalAdvance(text());
    const qreal glyphW = (m_glyph == Glyph::None) ? 0.0 : 20.0;
    const qreal gap = (m_glyph == Glyph::None) ? 0.0 : 8.0;
    const qreal total = textW + glyphW + gap;
    qreal x = r.center().x() - total / 2.0;
    if (m_glyph != Glyph::None) {
        drawGlyph(p, m_glyph, QRectF(x, r.center().y() - 9, 18, 18), fg);
        x += glyphW + gap;
    }
    p.setPen(fg);
    p.drawText(QRectF(x, r.top(), textW + 2, r.height()), Qt::AlignVCenter | Qt::AlignLeft, text());
}

// ---------------------------------------------------------------- ToggleSwitch

ToggleSwitch::ToggleSwitch(QWidget *parent) : QAbstractButton(parent) {
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFixedSize(48, 26);
    m_posAnim.setDuration(160);
    m_posAnim.setEasingCurve(QEasingCurve::OutCubic);
    m_hoverAnim.setDuration(120);
    connect(&m_posAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { m_pos = v.toReal(); update(); });
    connect(&m_hoverAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { m_hover = v.toReal(); update(); });
    connect(this, &QAbstractButton::toggled, this, [this](bool on) { animate(m_posAnim, m_pos, on ? 1.0 : 0.0); });
}

QSize ToggleSwitch::sizeHint() const { return QSize(48, 26); }

void ToggleSwitch::animate(QVariantAnimation &anim, qreal &field, qreal target) {
    anim.stop();
    anim.setStartValue(field);
    anim.setEndValue(target);
    anim.start();
}

void ToggleSwitch::enterEvent(QEnterEvent *e) { animate(m_hoverAnim, m_hover, 1.0); QAbstractButton::enterEvent(e); }
void ToggleSwitch::leaveEvent(QEvent *e) { animate(m_hoverAnim, m_hover, 0.0); QAbstractButton::leaveEvent(e); }

void ToggleSwitch::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const Palette &t = pal();
    const QRectF track((width() - 46) / 2.0, (height() - 24) / 2.0, 46, 24);
    QColor trackColor = mix(t.stroke, t.accent, m_pos);
    if (m_hover > 0.01) trackColor = mix(trackColor, t.accentHover, m_hover * m_pos * 0.5);
    p.setPen(Qt::NoPen);
    p.setBrush(trackColor);
    p.drawRoundedRect(track, track.height() / 2.0, track.height() / 2.0);
    if (m_pos < 0.99) {
        p.setPen(QPen(alpha(t.text, 22), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(track, track.height() / 2.0, track.height() / 2.0);
    }
    const qreal knob = 18.0;
    const qreal travel = track.width() - knob - 6.0;
    const QPointF c(track.left() + 3.0 + knob / 2.0 + travel * m_pos, track.center().y());
    p.setPen(Qt::NoPen);
    p.setBrush(mix(t.text, t.onAccent, m_pos));
    p.drawEllipse(c, knob / 2.0, knob / 2.0);
}

// ---------------------------------------------------------------- Badge

Badge::Badge(const QString &text, QWidget *parent) : QWidget(parent), m_text(text) {
    // Preferred, not Fixed: a status is the thing that gives way when the row
    // gets tight, instead of pushing the transport off the window.
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    setFixedHeight(30);
    setToolTip(text);
}

void Badge::setText(const QString &text) {
    m_text = text;
    setToolTip(text);
    updateGeometry();
    update();
}
void Badge::setDotColor(const QColor &color) { m_dot = color; update(); }

QSize Badge::sizeHint() const {
    const QFontMetricsF fm(Fluent::font(12, QFont::DemiBold));
    return QSize(int(fm.horizontalAdvance(m_text) + 40), 30);
}

void Badge::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const Palette &t = pal();
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(alpha(t.stroke, 190), 1));
    p.setBrush(alpha(t.card, t.dark ? 170 : 210));
    p.drawRoundedRect(r, r.height() / 2.0, r.height() / 2.0);
    p.setPen(Qt::NoPen);
    p.setBrush(m_dot.isValid() ? m_dot : t.accent);
    p.drawEllipse(QPointF(r.left() + 14, r.center().y()), 3.5, 3.5);
    p.setPen(t.textDim);
    const QFont statusFont = Fluent::font(12, QFont::DemiBold);
    const QFontMetricsF fm(statusFont);
    p.setFont(statusFont);
    const qreal room = qMax<qreal>(0.0, r.width() - 32);
    const QString shown = fm.horizontalAdvance(m_text) <= room
            ? m_text
            : fm.elidedText(m_text, Qt::ElideRight, room);
    p.drawText(QRectF(r.left() + 24, r.top(), room, r.height()),
               Qt::AlignVCenter | Qt::AlignLeft, shown);
}

// -------------------------------------------------------------- WarningPill

WarningPill::WarningPill(const QString &text, QWidget *parent) : QWidget(parent), m_text(text) {
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setFixedHeight(30);
    setToolTip(text);
}

void WarningPill::setText(const QString &text) {
    m_text = text;
    setToolTip(text);
    updateGeometry();
    update();
}

QSize WarningPill::sizeHint() const {
    const QFontMetricsF fm(Fluent::font(12, QFont::DemiBold));
    return QSize(int(fm.horizontalAdvance(m_text) + 48), 30);
}

void WarningPill::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor amber(0xF5A524);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(alpha(amber, 150), 1));
    p.setBrush(alpha(amber, pal().dark ? 38 : 30));
    p.drawRoundedRect(r, r.height() / 2.0, r.height() / 2.0);
    p.setPen(Qt::NoPen);
    drawGlyph(p, Glyph::Warning, QRectF(r.left() + 9, r.top() + 6, 18, 18), amber);
    p.setPen(pal().dark ? QColor(0xFFD08A) : QColor(0x8A5A00));
    p.setFont(Fluent::font(12, QFont::DemiBold));
    p.drawText(QRectF(r.left() + 32, r.top(), r.width() - 40, r.height()),
               Qt::AlignVCenter | Qt::AlignLeft, m_text);
}

// ---------------------------------------------------------------- ColorChip

ColorChip::ColorChip(const QColor &color, QWidget *parent) : QAbstractButton(parent), m_color(color) {
    setCursor(Qt::PointingHandCursor);
    setCheckable(true);
    setFixedSize(34, 34);
    m_color = color;
}

QSize ColorChip::sizeHint() const { return QSize(34, 34); }

void ColorChip::setSelected(bool selected) {
    m_selected = selected;
    setChecked(selected);
    update();
}

void ColorChip::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QPointF c = QRectF(rect()).center();
    p.setPen(Qt::NoPen);
    p.setBrush(alpha(pal().hover, 90));
    if (underMouse()) p.drawEllipse(c, 16, 16);
    p.setBrush(m_color);
    p.drawEllipse(c, 9.5, 9.5);
    if (m_selected) {
        QPen pen(pal().text, 2.0);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(c, 14.5, 14.5);
    }
}

// ---------------------------------------------------------------- AspectBox

AspectBox::AspectBox(QWidget *parent) : QWidget(parent) {
    setAttribute(Qt::WA_StyledBackground, false);
}

void AspectBox::setContent(QWidget *content) {
    m_content = content;
    if (m_content && m_content->parentWidget() != this) m_content->setParent(this);
    relayout();
}

void AspectBox::setAspect(qreal aspect) {
    if (aspect > 0.01) m_aspect = aspect;
    relayout();
}

void AspectBox::setRadius(int radius) {
    m_radius = radius;
    relayout();
}

void AspectBox::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    relayout();
}

void AspectBox::relayout() {
    if (!m_content) return;
    const qreal w = width();
    const qreal h = height();
    qreal tw = w;
    qreal th = w / m_aspect;
    if (th > h) {
        th = h;
        tw = h * m_aspect;
    }
    const int cw = qMax(1, int(tw));
    const int ch = qMax(1, int(th));
    m_content->setGeometry(QRect(int((w - cw) / 2.0), int((h - ch) / 2.0), cw, ch));
    QPainterPath clip;
    clip.addRoundedRect(QRectF(0, 0, cw, ch), m_radius, m_radius);
    m_content->setMask(QRegion(clip.toFillPolygon().toPolygon()));
}

// ---------------------------------------------------------------- RoundedOverlay

RoundedOverlay::RoundedOverlay(QWidget *parent, int radius) : QWidget(parent), m_radius(radius) {
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    if (parent) {
        parent->installEventFilter(this);
        setGeometry(parent->rect());
    }
    raise();
}

bool RoundedOverlay::eventFilter(QObject *watched, QEvent *event) {
    if (watched == parentWidget() && event->type() == QEvent::Resize) {
        setGeometry(parentWidget()->rect());
        raise();
    }
    return QWidget::eventFilter(watched, event);
}

void RoundedOverlay::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const Palette &t = pal();
    QPainterPath outer;
    outer.addRect(QRectF(rect()));
    QPainterPath inner;
    inner.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), m_radius, m_radius);
    p.fillPath(outer.subtracted(inner), t.card);
    p.setPen(QPen(alpha(t.stroke, t.dark ? 200 : 255), 1));
    p.setBrush(Qt::NoBrush);
    p.drawPath(inner);
}

// ---------------------------------------------------------------- RangeSlider

RangeSlider::RangeSlider(QWidget *parent) : QWidget(parent) {
    setMinimumHeight(30);
    setMinimumWidth(200);
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setCursor(Qt::PointingHandCursor);
    setMouseTracking(true);
}

void RangeSlider::setMaximum(double seconds) {
    m_max = qMax(0.1, seconds);
    setValues(m_start, m_end);
}

void RangeSlider::setMinimumSpan(double seconds) {
    m_minSpan = qMax(0.0, seconds);
    setValues(m_start, m_end);
}

void RangeSlider::setTicks(int count) {
    m_ticks = qMax(0, count);
    update();
}

// Keeps the handles ordered and at least the minimum span apart, so the range
// can never collapse to nothing.
void RangeSlider::setValues(double start, double end) {
    const double gap = spanGap();
    if (end - start < gap) end = start + gap;
    if (end > m_max) {
        end = m_max;
        start = qMax(0.0, m_max - gap);
    }
    start = qBound(0.0, start, qMax(0.0, m_max - gap));
    end = qBound(start + gap, end, m_max);
    if (qFuzzyCompare(start + 1.0, m_start + 1.0) && qFuzzyCompare(end + 1.0, m_end + 1.0)) return;
    m_start = start;
    m_end = end;
    update();
    emit valuesChanged(m_start, m_end);
}

double RangeSlider::spanGap() const {
    return qMin(m_minSpan, m_max * 0.5);
}

QSize RangeSlider::sizeHint() const {
    return QSize(320, 30);
}

// Two handles need room to be grabbed, so the track stops a handle and a half
// short of both edges of the widget.
QRectF RangeSlider::trackRect() const {
    const qreal inset = 11.0;
    const qreal y = height() / 2.0 - 2.0;
    return QRectF(inset, y, qMax(0.0, width() - inset * 2), 4.0);
}

qreal RangeSlider::pixelAt(double seconds) const {
    const QRectF t = trackRect();
    if (m_max <= 0.0) return t.left();
    return t.left() + qBound(0.0, seconds, m_max) / m_max * t.width();
}

double RangeSlider::valueAt(qreal x) const {
    const QRectF t = trackRect();
    if (t.width() <= 0.0) return 0.0;
    return qBound(0.0, (x - t.left()) / t.width() * m_max, m_max);
}

void RangeSlider::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const Palette &t = pal();
    const QRectF track = trackRect();
    if (track.width() <= 0.0) return;
    const qreal a = pixelAt(m_start);
    const qreal b = pixelAt(m_end);

    p.setPen(Qt::NoPen);
    p.setBrush(t.dark ? QColor(255, 255, 255, 28) : QColor(0, 0, 0, 22));
    p.drawRoundedRect(track, 2, 2);
    p.setBrush(isEnabled() ? t.accent : t.textFaint);
    p.drawRoundedRect(QRectF(a, track.top(), qMax(2.0, b - a), track.height()), 2, 2);

    // Beat marks: faint, drawn inside the lit part only, so they help the eye
    // find a bar without turning the track into a ruler.
    if (m_ticks > 1) {
        p.setBrush(t.dark ? QColor(0, 0, 0, 70) : QColor(255, 255, 255, 90));
        for (int i = 1; i < m_ticks; ++i) {
            const qreal x = pixelAt(m_max * i / m_ticks);
            if (x < a + 2 || x > b - 2) continue;
            p.drawRect(QRectF(x, track.top() + 1, 1, track.height() - 2));
        }
    }

    for (int handle = 1; handle <= 2; ++handle) {
        const qreal x = handle == 1 ? a : b;
        const qreal grow = (m_hover == handle || m_focus == handle) ? 1.5 : 0.0;
        const QRectF grip(x - 5.0 - grow, height() / 2.0 - 8.0 - grow,
                          10.0 + grow * 2, 16.0 + grow * 2);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, t.dark ? 90 : 40));
        p.drawEllipse(grip.translated(0, 1));
        p.setBrush(t.dark ? QColor(0xF2, 0xF2, 0xF2) : QColor(0xFF, 0xFF, 0xFF));
        p.drawEllipse(grip);
        if (m_focus == handle && hasFocus()) {
            p.setPen(QPen(t.accent, 1.5));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(grip.adjusted(-2, -2, 2, 2));
        }
    }
}

void RangeSlider::mousePressEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) return;
    const qreal x = event->position().x();
    m_drag = qAbs(x - pixelAt(m_start)) <= qAbs(x - pixelAt(m_end)) ? 1 : 2;
    m_focus = m_drag;
    setFocus(Qt::MouseFocusReason);
    dragTo(x);
}

void RangeSlider::mouseMoveEvent(QMouseEvent *event) {
    const qreal x = event->position().x();
    if (m_drag) {
        dragTo(x);
        return;
    }
    const int near = qAbs(x - pixelAt(m_start)) <= qAbs(x - pixelAt(m_end)) ? 1 : 2;
    const int hover = qAbs(x - pixelAt(near == 1 ? m_start : m_end)) <= 10.0 ? near : 0;
    if (hover != m_hover) {
        m_hover = hover;
        setCursor(hover ? Qt::SizeHorCursor : Qt::PointingHandCursor);
        update();
    }
}

void RangeSlider::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) return;
    m_drag = 0;
}

void RangeSlider::dragTo(qreal x) {
    const double value = valueAt(x);
    const double gap = spanGap();
    if (m_drag == 1) m_start = qBound(0.0, value, m_end - gap);
    else m_end = qBound(m_start + gap, value, m_max);
    update();
    emit valuesChanged(m_start, m_end);
}

void RangeSlider::nudge(int handle, double seconds) {
    const double gap = spanGap();
    if (handle == 1) m_start = qBound(0.0, m_start + seconds, m_end - gap);
    else m_end = qBound(m_start + gap, m_end + seconds, m_max);
    update();
    emit valuesChanged(m_start, m_end);
}

// Tab moves between the two handles; once one is picked, the arrows move it,
// a second at a time and a tenth of a second with Shift, the way a timeline
// is usually edited without the mouse.
void RangeSlider::keyPressEvent(QKeyEvent *event) {
    const double step = (event->modifiers() & Qt::ShiftModifier) ? 0.1 : 1.0;
    switch (event->key()) {
    case Qt::Key_Tab:
        m_focus = m_focus == 1 ? 2 : 1;
        update();
        return;
    case Qt::Key_Left:
        nudge(m_focus == 2 ? 2 : 1, -step);
        return;
    case Qt::Key_Right:
        nudge(m_focus == 2 ? 2 : 1, step);
        return;
    default:
        QWidget::keyPressEvent(event);
    }
}

void RangeSlider::enterEvent(QEnterEvent *event) {
    m_hover = 0;
    QWidget::enterEvent(event);
}

void RangeSlider::leaveEvent(QEvent *event) {
    m_hover = 0;
    setCursor(Qt::PointingHandCursor);
    update();
    QWidget::leaveEvent(event);
}

// ----------------------------------------------------------------- Playhead

Playhead::Playhead(QWidget *parent) : QWidget(parent) {
    setMinimumHeight(26);
    setMinimumWidth(160);
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setCursor(Qt::PointingHandCursor);
    setMouseTracking(true);
}

void Playhead::setDuration(double seconds) {
    m_duration = qMax(0.1, seconds);
    if (m_pos > m_duration) m_pos = m_duration;
    update();
}

void Playhead::setPosition(double seconds) {
    const double value = qBound(0.0, seconds, m_duration);
    if (qFuzzyCompare(value + 1.0, m_pos + 1.0)) return;
    m_pos = value;
    update();
}

QSize Playhead::sizeHint() const {
    return QSize(320, 26);
}

QRectF Playhead::trackRect() const {
    const qreal inset = 7.0;
    const qreal y = height() / 2.0 - 2.0;
    return QRectF(inset, y, qMax(0.0, width() - inset * 2), 4.0);
}

qreal Playhead::pixelAt(double seconds) const {
    const QRectF t = trackRect();
    if (m_duration <= 0.0) return t.left();
    return t.left() + qBound(0.0, seconds, m_duration) / m_duration * t.width();
}

double Playhead::valueAt(qreal x) const {
    const QRectF t = trackRect();
    if (t.width() <= 0.0) return 0.0;
    return qBound(0.0, (x - t.left()) / t.width() * m_duration, m_duration);
}

void Playhead::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const Palette &t = pal();
    const QRectF track = trackRect();
    if (track.width() <= 0.0) return;
    p.setPen(Qt::NoPen);
    p.setBrush(t.dark ? QColor(255, 255, 255, 28) : QColor(0, 0, 0, 22));
    p.drawRoundedRect(track, 2, 2);
    const qreal played = pixelAt(m_pos);
    p.setBrush(t.accent);
    p.drawRoundedRect(QRectF(track.left(), track.top(), qMax(0.0, played - track.left()), track.height()), 2, 2);
    const qreal grow = (m_hover || m_drag) ? 1.5 : 0.0;
    const QRectF knob(played - 5.0 - grow, height() / 2.0 - 8.0 - grow, 10.0 + grow * 2, 16.0 + grow * 2);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, t.dark ? 90 : 40));
    p.drawEllipse(knob.translated(0, 1));
    p.setBrush(t.dark ? QColor(0xF2, 0xF2, 0xF2) : QColor(0xFF, 0xFF, 0xFF));
    p.drawEllipse(knob);
}

void Playhead::jump(qreal x, bool released) {
    m_pos = valueAt(x);
    update();
    emit seeking(m_pos);
    if (released) emit seekReleased(m_pos);
}

void Playhead::mousePressEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) return;
    m_drag = true;
    setFocus(Qt::MouseFocusReason);
    jump(event->position().x(), false);
}

void Playhead::mouseMoveEvent(QMouseEvent *event) {
    if (m_drag) {
        jump(event->position().x(), false);
        return;
    }
    if (!m_hover) {
        m_hover = true;
        update();
    }
}

void Playhead::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton || !m_drag) return;
    m_drag = false;
    emit seekReleased(m_pos);
}

void Playhead::keyPressEvent(QKeyEvent *event) {
    const double step = (event->modifiers() & Qt::ShiftModifier) ? 0.1 : 1.0;
    if (event->key() == Qt::Key_Left || event->key() == Qt::Key_Right) {
        m_pos = qBound(0.0, m_pos + (event->key() == Qt::Key_Left ? -step : step), m_duration);
        update();
        emit seeking(m_pos);
        emit seekReleased(m_pos);
        return;
    }
    QWidget::keyPressEvent(event);
}

void Playhead::enterEvent(QEnterEvent *event) {
    m_hover = true;
    update();
    QWidget::enterEvent(event);
}

void Playhead::leaveEvent(QEvent *event) {
    m_hover = false;
    update();
    QWidget::leaveEvent(event);
}

} // namespace Fluent