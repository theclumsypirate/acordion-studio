#include "backgroundeditor.h"
#include "fluent/fluent.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QSlider>
#include <QShortcut>
#include <QSignalBlocker>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace {
const double kFrameW = 1600.0;
const double kFrameH = 900.0;

// Smallest enlargement of the photo that still hides the frame edges: below
// it a bare strip would show, which never looks like a crop, only like a bug.
double coverFactor(const QSizeF &photo) {
    return std::max(kFrameW / photo.width(), kFrameH / photo.height());
}

// The photo centre stays close enough to the middle that the frame is covered.
QPointF clampCenter(const QPointF &center, const QSizeF &photo, double scale) {
    const double halfX = std::max(0.0, (photo.width() * scale - kFrameW) / 2.0);
    const double halfY = std::max(0.0, (photo.height() * scale - kFrameH) / 2.0);
    return QPointF(std::clamp(center.x(), kFrameW / 2.0 - halfX, kFrameW / 2.0 + halfX),
                   std::clamp(center.y(), kFrameH / 2.0 - halfY, kFrameH / 2.0 + halfY));
}
} // namespace

// The crop itself: the photo under a fixed 16:9 frame with the artwork laid on
// top, so the picture can be moved until the instrument sits where the user
// wants it. "scale" is the photo's pixel size as a multiple of the artwork
// size, which is the only number the renderer needs to reproduce the view.
class CropCanvas : public QWidget {
    Q_OBJECT
public:
    CropCanvas(const QImage &photo, const QImage &artwork, QWidget *parent = nullptr)
        : QWidget(parent), m_photo(photo), m_art(artwork) {
        setMouseTracking(true);
        setMinimumSize(380, 214);
        setCursor(Qt::OpenHandCursor);
        if (m_photo.isNull()) {
            // A first picture has to start from something; a plain canvas in
            // the theme colour keeps the frame meaningful until one is picked.
            m_photo = QImage(1600, 900, QImage::Format_RGB32);
            m_photo.fill(Fluent::isDark() ? QColor(28, 30, 34) : QColor(240, 242, 246));
        }
        m_scale = coverFactor(m_photo.size());
    }

    // Placement, expressed the way the renderer stores it: how much bigger
    // than "just covers the frame" the picture is, and where its centre sits
    // in the artwork space.
    float zoom() const {
        const double cover = coverFactor(m_photo.size());
        return static_cast<float>(m_scale / cover);
    }
    QPointF center() const { return m_center; }

    int zoomPercent() const { return static_cast<int>(std::lround(zoom() * 100.0)); }

    void setZoomPercent(int percent) {
        const double cover = coverFactor(m_photo.size());
        setScale(cover * std::clamp(percent, 100, 800) / 100.0);
    }

    void nudgeTo(const QPointF &center) {
        m_center = clampCenter(center, m_photo.size(), m_scale);
        update();
    }

    void resetFit() {
        m_scale = coverFactor(m_photo.size());
        m_center = QPointF(kFrameW / 2.0, kFrameH / 2.0);
        emit zoomChanged(100);
        update();
    }

signals:
    void zoomChanged(int percent);

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        const QRectF frame = frameRect();
        const double sx = frame.width() / kFrameW;
        const double sy = frame.height() / kFrameH;

        QPainterPath rounded;
        rounded.addRoundedRect(frame, 12, 12);
        p.save();
        p.setClipPath(rounded);
        p.fillRect(frame, Fluent::isDark() ? QColor(22, 24, 28) : QColor(246, 247, 250));

        // Exactly the slice of the photo the stage will keep.
        const double w = m_photo.width() * m_scale;
        const double h = m_photo.height() * m_scale;
        const QRectF target(m_center.x() - w / 2.0, m_center.y() - h / 2.0, w, h);
        const QRectF visible = target.intersected(QRectF(0, 0, kFrameW, kFrameH));
        if (!visible.isEmpty()) {
            const QRectF source((visible.left() - target.left()) * m_photo.width() / target.width(),
                                (visible.top() - target.top()) * m_photo.height() / target.height(),
                                visible.width() * m_photo.width() / target.width(),
                                visible.height() * m_photo.height() / target.height());
            p.drawImage(QRectF(frame.left() + visible.left() * sx,
                               frame.top() + visible.top() * sy,
                               visible.width() * sx, visible.height() * sy), m_photo, source);
        }
        // The instrument on top, at the size the perform page shows it.
        if (!m_art.isNull())
            p.drawImage(frame, m_art, QRectF(0, 0, m_art.width(), m_art.height()));
        p.restore();

        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(Fluent::isDark() ? QColor(255, 255, 255, 60) : QColor(0, 0, 0, 45), 1));
        p.drawRoundedRect(frame, 12, 12);
    }

    void mousePressEvent(QMouseEvent *event) override {
        m_dragFrom = event->position();
        m_dragCenter = m_center;
        setCursor(Qt::ClosedHandCursor);
    }

    void mouseMoveEvent(QMouseEvent *event) override {
        if (!(event->buttons() & Qt::LeftButton)) return;
        // The photo follows the pointer one canvas pixel at a time, so the
        // picture under the cursor stays under the cursor while it is moved.
        const QRectF frame = frameRect();
        const QPointF delta = event->position() - m_dragFrom;
        const QPointF moved(m_dragCenter.x() - delta.x() * kFrameW / frame.width(),
                            m_dragCenter.y() - delta.y() * kFrameH / frame.height());
        m_center = clampCenter(moved, m_photo.size(), m_scale);
        update();
    }

    void mouseReleaseEvent(QMouseEvent *) override { setCursor(Qt::OpenHandCursor); }

    void wheelEvent(QWheelEvent *event) override {
        const double step = event->angleDelta().y() > 0 ? 1.12 : 1.0 / 1.12;
        setScale(m_scale * step);
        event->accept();
    }

private:
    void setScale(double scale) {
        const double cover = coverFactor(m_photo.size());
        m_scale = std::clamp(scale, cover, cover * 8.0);
        m_center = clampCenter(m_center, m_photo.size(), m_scale);
        emit zoomChanged(zoomPercent());
        update();
    }

    QRectF frameRect() const {
        const double scale = std::min(width() / kFrameW, height() / kFrameH);
        const double w = kFrameW * scale;
        const double h = kFrameH * scale;
        return QRectF((width() - w) / 2.0, (height() - h) / 2.0, w, h);
    }

    QImage m_photo;
    QImage m_art;
    double m_scale = 1.0;
    QPointF m_center{800, 450};
    QPointF m_dragFrom;
    QPointF m_dragCenter;
};

BackgroundEditor::BackgroundEditor(const QImage &photo, float zoom, const QPointF &center,
                                   const QImage &artwork, QWidget *parent)
    : QDialog(parent) {
    setWindowTitle("Background picture");
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setModal(true);

    auto *sheet = new QVBoxLayout(this);
    sheet->setContentsMargins(0, 0, 0, 0);
    Fluent::Card *card = new Fluent::Card(this);
    card->setRadius(18);
    card->setStrongShadow(true);
    sheet->addWidget(card);
    auto *cv = new QVBoxLayout(card);
    cv->setContentsMargins(22, 20, 22, 18);
    cv->setSpacing(12);

    auto *title = new QLabel("Background picture", card);
    title->setObjectName("h2");
    auto *sub = new QLabel("Drag the photo to place it, scroll or use the slider to zoom.", card);
    sub->setObjectName("sub");
    cv->addWidget(title);
    cv->addWidget(sub);

    // The editor opens on the placement the stage is already showing, so it
    // doubles as the preview of the current background.
    m_canvas = new CropCanvas(photo, artwork, card);
    m_canvas->setFixedSize(760, 428);
    // Zoom first: at "just covers" the photo has no room to move, so centring
    // before zooming would clamp the saved framing back to the middle.
    m_canvas->setZoomPercent(std::max(100, static_cast<int>(std::lround(zoom * 100.0f))));
    m_canvas->nudgeTo(center);
    cv->addWidget(m_canvas, 0, Qt::AlignHCenter);

    auto *controls = new QHBoxLayout;
    controls->setSpacing(10);
    auto *zoomLabel = new QLabel("Zoom", card);
    zoomLabel->setObjectName("field");
    auto *slider = new QSlider(Qt::Horizontal, card);
    slider->setRange(100, 800);
    slider->setFixedWidth(300);
    slider->setValue(std::max(100, static_cast<int>(std::lround(zoom * 100.0f))));
    auto *percent = new QLabel(QString("%1%").arg(slider->value()), card);
    percent->setObjectName("field");
    percent->setFixedWidth(52);
    connect(slider, &QSlider::valueChanged, this, [this, percent](int value) {
        percent->setText(QString("%1%").arg(value));
        m_canvas->setZoomPercent(value);
    });
    connect(m_canvas, &CropCanvas::zoomChanged, this, [slider, percent](int pct) {
        QSignalBlocker block(slider);
        slider->setValue(pct);
        percent->setText(QString("%1%").arg(pct));
    });
    auto *fit = new Fluent::PushButton("Fit", Fluent::PushButton::Subtle, card);
    fit->setCompact(true);
    connect(fit, &QAbstractButton::clicked, this, [this]() { m_canvas->resetFit(); });
    controls->addWidget(zoomLabel);
    controls->addWidget(slider);
    controls->addWidget(percent);
    controls->addWidget(fit);
    controls->addStretch(1);
    cv->addLayout(controls);

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(10);
    buttons->addStretch(1);
    auto *cancel = new Fluent::PushButton("Cancel", Fluent::PushButton::Subtle, card);
    auto *save = new Fluent::PushButton("Save", Fluent::PushButton::Primary, card);
    cancel->setMinimumWidth(104);
    save->setMinimumWidth(104);
    connect(cancel, &QAbstractButton::clicked, this, &QDialog::reject);
    connect(save, &QAbstractButton::clicked, this, &QDialog::accept);
    buttons->addWidget(cancel);
    buttons->addWidget(save);
    cv->addLayout(buttons);

    // Frameless, so Escape has to be wired by hand.
    new QShortcut(QKeySequence(Qt::Key_Escape), this, SLOT(reject()));
}

float BackgroundEditor::zoom() const { return m_canvas ? m_canvas->zoom() : 1.f; }

QPointF BackgroundEditor::center() const { return m_canvas ? m_canvas->center() : QPointF(800, 450); }

// The canvas is declared in this file, so its meta-object has to be compiled
// here too; the header only forward declares it.
#include "backgroundeditor.moc"
