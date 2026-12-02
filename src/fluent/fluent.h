#pragma once

#include <QAbstractButton>
#include <QColor>
#include <QFont>
#include <QFrame>
#include <QVariantAnimation>
#include <QWidget>

class QApplication;
class QPainter;
class QPaintEvent;
class QEnterEvent;
class QMouseEvent;

namespace Fluent {

// Fluent (Windows 11 / qfluentwidgets) inspired theme tokens.
struct Palette {
    bool dark = true;
    QColor window;
    QColor windowAlt;
    QColor card;
    QColor cardSoft;
    QColor stroke;
    QColor strokeSoft;
    QColor text;
    QColor textDim;
    QColor textFaint;
    QColor accent;
    QColor accentHover;
    QColor accentSoft;
    QColor onAccent;
    QColor hover;
    QColor press;
};

Palette &pal();
bool isDark();
void setDark(bool dark);
QColor accent();
void setAccent(const QColor &color);
QColor mix(const QColor &a, const QColor &b, qreal t);
QColor alpha(const QColor &c, int a);
void install(QApplication *app, bool dark);
void refresh();
QString styleSheet();
QFont font(int pixels, int weight = QFont::Normal);

enum class Glyph { None, Play, Stop, Grid, Gear, Download, Note, Menu, Warning };

// Soft rounded panel with a 1px fluent stroke and a hand painted drop shadow.
class Card : public QFrame {
    Q_OBJECT
public:
    explicit Card(QWidget *parent = nullptr);
    void setRadius(int radius);
    void setSoft(bool soft);
    void setStrongShadow(bool strong);
protected:
    void paintEvent(QPaintEvent *event) override;
private:
    int m_radius = 12;
    bool m_soft = false;
    bool m_strong = false;
};

// Window background: fluent "Mica" gradient with accent blooms.
class Mica : public QWidget {
    Q_OBJECT
public:
    explicit Mica(QWidget *parent = nullptr);
protected:
    void paintEvent(QPaintEvent *event) override;
};

// Sidebar navigation item with hover fade and accent selection pill.
class NavButton : public QAbstractButton {
    Q_OBJECT
public:
    explicit NavButton(Glyph glyph, const QString &text, QWidget *parent = nullptr);
    QSize sizeHint() const override;
    void setSelected(bool selected);
    bool isSelected() const { return m_selected; }
protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
private:
    void animate(qreal target);
    Glyph m_glyph = Glyph::None;
    bool m_selected = false;
    qreal m_hover = 0.0;
    QVariantAnimation m_anim;
};

// Fluent push button: Primary (accent), Subtle (bordered), Ghost (flat).
class PushButton : public QAbstractButton {
    Q_OBJECT
public:
    enum Kind { Primary, Subtle, Ghost };
    explicit PushButton(const QString &text, Kind kind = Subtle, QWidget *parent = nullptr);
    void setKind(Kind kind);
    void setGlyph(Glyph glyph);
    void setCompact(bool compact);
    QSize sizeHint() const override;
protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
private:
    void animate(QVariantAnimation &anim, qreal &field, qreal target);
    Kind m_kind = Subtle;
    Glyph m_glyph = Glyph::None;
    bool m_compact = false;
    qreal m_hover = 0.0;
    qreal m_press = 0.0;
    QVariantAnimation m_hoverAnim;
    QVariantAnimation m_pressAnim;
};

class ToggleSwitch : public QAbstractButton {
    Q_OBJECT
public:
    explicit ToggleSwitch(QWidget *parent = nullptr);
    QSize sizeHint() const override;
protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
private:
    void animate(QVariantAnimation &anim, qreal &field, qreal target);
    qreal m_pos = 0.0;
    qreal m_hover = 0.0;
    QVariantAnimation m_posAnim;
    QVariantAnimation m_hoverAnim;
};

// Amber pill for something the player has to know before pressing play. It
// stays in the header only while the thing it warns about is switched on.
class WarningPill : public QWidget {
    Q_OBJECT
public:
    explicit WarningPill(const QString &text, QWidget *parent = nullptr);
    void setText(const QString &text);
    QString text() const { return m_text; }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }
protected:
    void paintEvent(QPaintEvent *event) override;
private:
    QString m_text;
};

// Small status pill with a coloured dot.
class Badge : public QWidget {
    Q_OBJECT
public:
    explicit Badge(const QString &text, QWidget *parent = nullptr);
    // Long sentences are cut with an ellipsis when the row is tight; the whole
    // text stays in the tooltip, so nothing is lost for good.
    void setText(const QString &text);
    QString text() const { return m_text; }
    void setDotColor(const QColor &color);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return QSize(96, 30); }
protected:
    void paintEvent(QPaintEvent *event) override;
private:
    QString m_text;
    QColor m_dot;
};

class ColorChip : public QAbstractButton {
    Q_OBJECT
public:
    explicit ColorChip(const QColor &color, QWidget *parent = nullptr);
    QColor color() const { return m_color; }
    void setSelected(bool selected);
    QSize sizeHint() const override;
protected:
    void paintEvent(QPaintEvent *event) override;
private:
    QColor m_color;
    bool m_selected = false;
};

// Keeps an opaque child locked to an aspect ratio and clipped to rounded corners.
class AspectBox : public QWidget {
    Q_OBJECT
public:
    explicit AspectBox(QWidget *parent = nullptr);
    void setContent(QWidget *content);
    void setAspect(qreal aspect);
    void setRadius(int radius);
protected:
    void resizeEvent(QResizeEvent *event) override;
private:
    void relayout();
    QWidget *m_content = nullptr;
    qreal m_aspect = 16.0 / 9.0;
    int m_radius = 10;
};

// Paints rounded corners + border on top of an opaque child (e.g. the 3D view).
class RoundedOverlay : public QWidget {
    Q_OBJECT
public:
    explicit RoundedOverlay(QWidget *parent, int radius = 12);
protected:
    void paintEvent(QPaintEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
private:
    int m_radius = 12;
};

// Horizontal track with two handles for picking a time range, e.g. the part of
// a song that should go into a video. Values are seconds.
class RangeSlider : public QWidget {
    Q_OBJECT
public:
    explicit RangeSlider(QWidget *parent = nullptr);
    void setMaximum(double seconds);
    void setMinimumSpan(double seconds);
    void setTicks(int count);
    void setValues(double start, double end);
    double start() const { return m_start; }
    double end() const { return m_end; }
    QSize sizeHint() const override;
signals:
    void valuesChanged(double start, double end);
protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
private:
    QRectF trackRect() const;
    double valueAt(qreal x) const;
    qreal pixelAt(double seconds) const;
    double spanGap() const;
    void dragTo(qreal x);
    void nudge(int handle, double seconds);
    double m_max = 1.0;
    double m_start = 0.0;
    double m_end = 1.0;
    double m_minSpan = 0.5;
    int m_ticks = 0;
    int m_drag = 0;
    int m_hover = 0;
    int m_focus = 2;
};

// Single handle track showing where playback is, and a shaded band for the
// range that would be exported.
class Playhead : public QWidget {
    Q_OBJECT
public:
    explicit Playhead(QWidget *parent = nullptr);
    void setDuration(double seconds);
    void setPosition(double seconds);
    double position() const { return m_pos; }
    QSize sizeHint() const override;
signals:
    void seeking(double seconds);
    void seekReleased(double seconds);
protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
private:
    QRectF trackRect() const;
    double valueAt(qreal x) const;
    qreal pixelAt(double seconds) const;
    void jump(qreal x, bool released);
    double m_duration = 1.0;
    double m_pos = 0.0;
    bool m_drag = false;
    bool m_hover = false;
};

} // namespace Fluent
