#include "renderer.h"
#include "theory.h"
#ifndef ASSET_DIR
#define ASSET_DIR "assets"
#endif
#include <QPainter>
#include <QPen>
#include <QColor>
#include <QLinearGradient>
#include <QPolygonF>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QPointF>
#include <QRectF>
#include <cmath>
#include <algorithm>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QStringList>

// Free helper functions for polygon scaling and Synthesia-style overlay

QPolygonF scalePoly(const QPolygonF &src, double sx, double sy) {
    QPolygonF result;
    for (const QPointF &q : src) result << QPointF(q.x() * sx, q.y() * sy);
    return result;
}

QPolygonF tightPoly(const QPolygonF &poly) {
    QRectF r = poly.boundingRect();
    QPointF c = r.center();
    QPolygonF tight;
    for (const QPointF &q : poly)
        tight << QPointF(c.x() + (q.x() - c.x()) * 0.95, c.y() + (q.y() - c.y()) * 0.97);
    return tight;
}

QPolygonF glowPoly(const QPolygonF &poly) {
    QRectF r = poly.boundingRect();
    QPointF c = r.center();
    QPolygonF glow;
    for (const QPointF &q : poly)
        glow << QPointF(c.x() + (q.x() - c.x()) * 1.06, c.y() + (q.y() - c.y()) * 1.08);
    return glow;
}

static QPainterPath pathOf(const QPolygonF &poly) {
    QPainterPath path;
    path.addPolygon(poly);
    path.closeSubpath();
    return path;
}

static QPolygonF scaledAbout(const QPolygonF &poly, double fx, double fy) {
    const QRectF r = poly.boundingRect();
    const QPointF c = r.center();
    QPolygonF out;
    for (const QPointF &q : poly)
        out << QPointF(c.x() + (q.x() - c.x()) * fx, c.y() + (q.y() - c.y()) * fy);
    return out;
}

static QColor tone(QColor c, int alpha) { c.setAlpha(alpha); return c; }
QPolygonF shadowPoly(const QPolygonF &tight) {
    QPolygonF shadow;
    for (const QPointF &q : tight) shadow << QPointF(q.x(), q.y() + 2);
    return shadow;
}

// Synthesia-style key highlight with glow, shadow, gradient, edge highlight
QImage highlightPoly(const QImage &base, const QPolygonF &poly) {
    if (poly.isEmpty()) return base;
    QImage result = base.copy();
    QPainter p(&result);
    p.setRenderHint(QPainter::Antialiasing, true);

    QPolygonF tight = tightPoly(poly);
    QPolygonF glow = glowPoly(poly);
    QPolygonF shadow = shadowPoly(tight);

    // Glow
    QPainter gp(&result);
    gp.setRenderHint(QPainter::Antialiasing, true);
    gp.setPen(Qt::NoPen);
    gp.setBrush(QColor(120, 200, 255, 70));
    gp.drawPolygon(glow);

    // Shadow
    QPainter sp(&result);
    sp.setRenderHint(QPainter::Antialiasing);
    sp.setPen(Qt::NoPen);
    sp.setBrush(QColor(15, 30, 50, 25));
    sp.drawPolygon(shadow);

    // Gradient tint
    QRectF r = tight.boundingRect();
    QPainter tp(&result);
    tp.setRenderHint(QPainter::Antialiasing);
    tp.setCompositionMode(QPainter::CompositionMode_SourceOver);
    tp.setClipRegion(QRegion(QPolygon(tight.toPolygon())));

    QLinearGradient grad(QPointF(r.left(), r.top()), QPointF(r.left(), r.bottom()));
    grad.setColorAt(0.0, QColor(140, 215, 255, 110));
    grad.setColorAt(0.55, QColor(90, 180, 255, 145));
    grad.setColorAt(1.0, QColor(40, 140, 255, 180));
    tp.setBrush(QBrush(grad));
    tp.setPen(QPen(QColor(225, 245, 255, 200), 1.4));
    tp.drawPolygon(tight);

    // Edge highlight
    QPainter ep(&result);
    ep.setRenderHint(QPainter::Antialiasing);
    ep.setPen(QPen(QColor(225, 245, 255, 200), 1.4));
    ep.drawLine(tight[0], tight[1]);

    // Contact shadow
    QPainter sp2(&result);
    sp2.setRenderHint(QPainter::Antialiasing);
    sp2.setPen(Qt::NoPen);
    sp2.setBrush(QColor(10, 25, 45, 25));
    QPolygonF shadowPoly;
    for (const QPointF &q : tight) {
        shadowPoly << QPointF(q.x(), q.y() + 1.5);
    }
    sp2.drawPolygon(shadowPoly);

    return result;
}

// Synthesia-style bass button highlight with glow, shadow, gradient, edge highlight
QImage highlightBass(const QImage &base, const QPolygonF &poly) {
    if (poly.isEmpty()) return base;
    QImage result = base.copy();
    QPainter p(&result);
    p.setRenderHint(QPainter::Antialiasing, true);

    QPolygonF tight = tightPoly(poly);
    QRectF r = poly.boundingRect();
    QPointF c = poly.boundingRect().center();

    // Glow
    QPolygonF glow;
    for (const QPointF &q : poly)
        glow << QPointF(c.x() + (q.x() - c.x()) * 1.08, c.y() + (q.y() - c.y()) * 1.10);
    QPainter gp(&result);
    gp.setRenderHint(QPainter::Antialiasing);
    gp.setPen(Qt::NoPen);
    gp.setBrush(QColor(170, 210, 255, 18));
    gp.drawPolygon(glow);

    // Shadow
    QPolygonF shadow;
    for (const QPointF &q : tight)
        shadow << QPointF(q.x(), q.y() + 1.5);
    QPainter sp(&result);
    sp.setRenderHint(QPainter::Antialiasing);
    sp.setPen(Qt::NoPen);
    sp.setBrush(QColor(15, 30, 50, 25));
    sp.drawPolygon(shadow);

    // Mask for bass button area
    QImage mask(result.size(), QImage::Format_Alpha8);
    mask.fill(0);
    QPainter mp(&mask);
    mp.setRenderHint(QPainter::Antialiasing);
    mp.setBrush(Qt::white);
    QPolygonF localPoly = tight.translated(-tight.boundingRect().topLeft());
    mp.drawPolygon(localPoly);

    // Gradient tint
    QImage tint(result.size(), QImage::Format_ARGB32_Premultiplied);
    tint.fill(0);
    int y0 = tight.boundingRect().top(), y1 = tight.boundingRect().bottom();
    for (int y = y0; y <= y1 && y < result.height(); ++y) {
        float t = (y - y0) / std::max(1.0, static_cast<double>(y1 - y0));
        float v = 0.45 + 0.55 * (y - y0) / std::max(1.0, static_cast<double>(y1 - y0));
        int r = int(180 + 55 * std::min(v, 1.0f));
        int g = int(210 + 40 * std::min(v, 1.0f));
        int b = 255;
        int a = int(16 + 24 * std::min(v, 1.0f));
        for (int x = 0; x < result.width(); ++x) {
            if (mask.pixelColor(x, y).alpha() > 0) {
                tint.setPixelColor(x, y, QColor(r, g, b, a));
            }
        }
    }
    QPainter tp(&result);
    tp.setRenderHint(QPainter::Antialiasing);
    tp.setClipRegion(QRegion(QPolygon(tight.toPolygon())));
    tp.drawImage(0, 0, tint);

    // Edge highlight
    QPainter ep(&result);
    ep.setRenderHint(QPainter::Antialiasing);
    ep.setPen(QPen(QColor(240, 248, 255, 40), 1.0));
    ep.drawLine(tight[0], tight[1]);

    return result;
}

Renderer::Renderer(QWidget *parent) : QWidget(parent) {
    setAttribute(Qt::WA_OpaquePaintEvent);
    setAttribute(Qt::WA_NoSystemBackground);
}

Renderer::~Renderer() {}

bool Renderer::loadModel(const QString &path, QString *error) {
    m_baseImg = QImage(path);
    if (m_baseImg.isNull()) {
        if (error) *error = "Cannot load base image: " + path;
        return false;
    }
    // The flat artwork ships next to a cut-out twin that keeps the same
    // 1600x900 frame but drops the grey studio wall, which is what lets a
    // user photo show behind the instrument. Same coordinates, so every
    // polygon in key_map.json still lands on its own key. It is an extra, not
    // a replacement: without it the stage simply has no backdrop.
    const QFileInfo info(path);
    m_cutout = QImage(info.absoluteDir().filePath("acordion_transparent.png"));
    if (m_cutout.isNull())
        qWarning("Renderer: accordion cut-out not found next to %s", qPrintable(path));
    m_artLit = QImage(); // the lit copy follows whatever the stage draws now
    // Load key polygons from key_map.json. The path must not depend on the
    // working directory, otherwise launching the binary from anywhere else
    // silently disables every highlight.
    QFile kmFile(QString(ASSET_DIR) + "/key_map.json");
    if (!kmFile.exists()) kmFile.setFileName("assets/key_map.json");
    if (kmFile.open(QIODevice::ReadOnly)) {
        QJsonDocument doc = QJsonDocument::fromJson(kmFile.readAll());
        QJsonObject kmRoot = doc.object();
        
        // Load key polygons
        QJsonArray keysArray = kmRoot.value("keys").toArray();
        m_keyPoly.clear();
        m_blackKeyPoly.clear();
        for (const QJsonValue &v : keysArray) {
            QJsonObject k = v.toObject();
            QPolygonF poly;
            if (k.value("poly").isArray()) {
                QJsonArray polyArr = k.value("poly").toArray();
                for (const QJsonValue &val : polyArr) {
                    QJsonArray q = val.toArray();
                    if (q.size() >= 2) poly << QPointF(q[0].toDouble(), q[1].toDouble());
                }
            }
            if (!poly.isEmpty()) {
                const QString keyName = k.value("name").toString();
                m_keyPoly[keyName] = poly;
                // Black keys carry a sharp in their name; every entry also has a
                // "half" measurement, so that field cannot tell them apart.
                if (keyName.contains('#')) m_blackKeyPoly[keyName] = poly;
            }
        }
        
        // Load bass polygons (row major: 6 rows x 20 buttons)
        QJsonArray bassArray = kmRoot.value("bass").toArray();
        m_bassPolyById.clear();
        for (const QJsonValue &b : bassArray) {
            QJsonObject bj = b.toObject();
            QPolygonF poly;
            if (bj.value("poly").isArray()) {
                QJsonArray polyArr = bj.value("poly").toArray();
                for (const QJsonValue &val : polyArr) {
                    QJsonArray q = val.toArray();
                    if (q.size() >= 2) poly << QPointF(q[0].toDouble(), q[1].toDouble());
                }
            }
            if (!poly.isEmpty()) {
                m_bassPolyById.append(poly);
            }
        }
    }
    m_ready = true;
    update();
    return true;
}

// The drawn keyboard is the real 41-key range F3..A6, so a note outside it is
// folded by octaves onto the key that actually exists (the audio engine folds
// exactly the same way, so the key that lights is the key that sounds).
QString Renderer::displayNameFor(const QString &note) const {
    if (m_keyPoly.contains(note)) return note;
    const int midi = Theory::noteToMidi(note);
    if (midi < 0) return QString();
    for (int d = 1; d <= 4; ++d) {
        const QString down = Theory::midiToNote(midi - 12 * d);
        if (m_keyPoly.contains(down)) return down;
        const QString up = Theory::midiToNote(midi + 12 * d);
        if (m_keyPoly.contains(up)) return up;
    }
    return QString();
}

void Renderer::setActiveNotes(const QSet<QString> &notes) {
    QSet<QString> mapped;
    for (const QString &n : notes) {
        const QString d = displayNameFor(n);
        if (!d.isEmpty()) mapped.insert(d);
    }
    if (m_activeNotes != mapped) {
        m_activeNotes = mapped;
        update();
    }
}

QSet<QString> Renderer::activeNotes() const {
    return m_activeNotes;
}

void Renderer::setActiveBassIds(const QSet<int> &ids) {
    if (m_activeBass != ids) {
        m_activeBass = ids;
        update();
    }
}

void Renderer::setBackdrop(const QImage &image) {
    m_backdrop = image;
    m_artLit = QImage();
    // "No backdrop" clears the picture and leaves the stage on the theme
    // background, the same look the app had before any photo was chosen.
    m_backdropEnabled = !image.isNull();
    update();
}

void Renderer::setBackdropPlacement(float zoom, const QPointF &center) {
    m_backdropZoom = std::clamp(zoom, 1.f, 8.f);
    m_backdropCenter = center;
    update();
}

void Renderer::setBackdropEnabled(bool enabled) {
    if (m_backdropEnabled == enabled) return;
    m_backdropEnabled = enabled;
    m_artLit = QImage(); // the picture behind the keys swaps with the cut-out
    update();
}

// The whole window is the canvas, but the polygons live in a 1600x900 space
// and are stretched to the widget, so the backdrop is stretched the same way.
// Otherwise a chosen photo would drift against the keys when it is resized.
void Renderer::paintCanvas(QPainter &p, const QSizeF &canvas) const {
    if (m_backdropEnabled && !m_backdrop.isNull()) {
        // At zoom 1 the photo just covers the 1600x900 frame, so a portrait
        // picture is not squeezed into a landscape one; zooming in enlarges
        // that cover instead of revealing the edges.
        const double cover = std::max(1600.0 / m_backdrop.width(), 900.0 / m_backdrop.height());
        const double w = m_backdrop.width() * cover * m_backdropZoom;
        const double h = m_backdrop.height() * cover * m_backdropZoom;
        const QRectF target(m_backdropCenter.x() - w / 2.0, m_backdropCenter.y() - h / 2.0, w, h);
        // The stretch keeps the picture's own ratio, so the photo can be
        // handed over in one piece: only the part of the frame that falls
        // outside the 1600x900 space has to be trimmed first.
        const QRectF visible = target.intersected(QRectF(0, 0, 1600, 900));
        if (visible.isEmpty()) return;
        const QRectF source((visible.left() - target.left()) * m_backdrop.width() / target.width(),
                            (visible.top() - target.top()) * m_backdrop.height() / target.height(),
                            visible.width() * m_backdrop.width() / target.width(),
                            visible.height() * m_backdrop.height() / target.height());
        const QRectF dest(visible.left() * canvas.width() / 1600.0,
                          visible.top() * canvas.height() / 900.0,
                          visible.width() * canvas.width() / 1600.0,
                          visible.height() * canvas.height() / 900.0);
        p.drawImage(dest, m_backdrop, source);
        return;
    }
    // Nothing to do without a photo: the transparent artwork lets the card
    // behind the stage show through, which is the plain theme background.
}

void Renderer::setSqueeze(float v) {
    m_squeeze = std::clamp(v, 0.35f, 1.6f);
    update();
}

float Renderer::squeeze() const {
    return m_squeeze;
}

void Renderer::setKeyHighlight(const QColor &c) {
    if (!c.isValid() || c == m_keyColor) return;
    m_keyColor = c;
    update();
}

void Renderer::setBassHighlight(const QColor &c) {
    if (!c.isValid() || c == m_bassColor) return;
    m_bassColor = c;
    update();
}

bool Renderer::isReady() const {
    return m_ready;
}

int Renderer::primitiveCount() const {
    return m_ready ? 1 : 0;
}

QImage Renderer::grabFramebuffer() const {
    QImage img(size(), QImage::Format_RGBA8888);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    paintCanvas(p, size());
    // Already the size of the stage: scaling it again would copy the whole
    // picture on every frame for nothing.
    p.drawImage(rect(), scaledLitArt());
    renderScene(p);
    return img;
}

void Renderer::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    update();
}

void Renderer::paintEvent(QPaintEvent *event) {
    Q_UNUSED(event);
    if (!m_ready) return;

    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    paintCanvas(p, size());
    // IgnoreAspectRatio on purpose: the key polygons are mapped with the same
    // width/1600 and height/900 factors, so the picture has to stretch with
    // them or a highlight sits a few pixels off its key. The opaque picture
    // covers the whole stage, so a lingering page behind it cannot show
    // through after switching pages.
    // Already the size of the stage: scaling it again would copy the whole
    // picture on every frame for nothing.
    p.drawImage(rect(), scaledLitArt());
    renderScene(p);
}

const QImage &Renderer::scaledArt() const {
    if (m_artScaledSize != size() || m_artScaled.isNull()) {
        m_artScaled = stageArt().scaled(size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        m_artScaledSize = size();
    }
    return m_artScaled;
}

// The light is a gamma lift and not a multiply: a multiply clips the pale
// bellows to white while the dark case barely moves, which reads as a broken
// photo instead of a brighter instrument. The gamma leaves the highlights
// alone and lifts the shadows, and the masks are built from the untouched copy
// so a brighter stage never changes which pixels count as a white key.
const QImage &Renderer::scaledLitArt() const {
    const float light = std::clamp(m_light, 0.5f, 2.0f);
    if (qFuzzyCompare(light, 1.0f)) return scaledArt();
    if (!m_artLit.isNull() && m_artLitSize == size() && qFuzzyCompare(m_artLitLight, light))
        return m_artLit;
    QImage lit = stageArt().scaled(size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    if (!lit.isNull()) {
        QImage straight = lit.convertToFormat(QImage::Format_ARGB32);
        uchar table[256];
        const double gamma = 1.0 / double(light);
        for (int i = 0; i < 256; ++i)
            table[i] = uchar(std::clamp(int(std::pow(i / 255.0, gamma) * 255.0 + 0.5), 0, 255));
        for (int y = 0; y < straight.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(straight.scanLine(y));
            for (int x = 0; x < straight.width(); ++x) {
                const QRgb s = line[x];
                line[x] = qRgba(table[qRed(s)], table[qGreen(s)], table[qBlue(s)], qAlpha(s));
            }
        }
        lit = straight;
    }
    m_artLit = lit;
    m_artLitSize = size();
    m_artLitLight = light;
    return m_artLit;
}

void Renderer::setInstrumentLight(float v) {
    v = std::clamp(v, 0.5f, 2.0f);
    if (qFuzzyCompare(v, m_light)) return;
    m_light = v;
    m_artLit = QImage(); // the cached picture was lifted with the old value
    update();
}

// A lit key has to fade at its edge: a hard stop on the polygon outline is
// what makes a chord of sharps look pasted on the picture.
//
// Only alpha is blurred and the colour stays the one the key is painted with,
// read from an untouched copy of the field: reading the layer back would blend
// the transparent pixels in as black and leave a grey halo around every sharp.
static void blurKeyAlpha(QImage &img, int radius, const QColor &colour) {
    if (radius <= 0 || img.isNull()) return;
    const QImage src = img;
    const int w = img.width(), h = img.height();
    QVector<int> acc(static_cast<size_t>(w) * h);
    const int span = 2 * radius + 1;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int sum = 0;
            for (int d = -radius; d <= radius; ++d)
                sum += qAlpha(src.pixel(std::clamp(x + d, 0, w - 1), y));
            acc[static_cast<size_t>(y) * w + x] = sum / span;
        }
    }
    for (int x = 0; x < w; ++x) {
        for (int y = 0; y < h; ++y) {
            int sum = 0;
            for (int d = -radius; d <= radius; ++d)
                sum += acc[static_cast<size_t>(std::clamp(y + d, 0, h - 1)) * w + x];
            QColor c = colour;
            c.setAlpha(sum / span);
            img.setPixelColor(x, y, c);
        }
    }
}

void Renderer::drawBlackKey(QPainter &p, const QPolygonF &poly) const {
    const QRect box = poly.boundingRect().toAlignedRect().adjusted(-3, -3, 3, 3)
                          .intersected(QRect(QPoint(0, 0), size()));
    if (box.isEmpty()) return;
    const QImage &art = scaledArt();
    if (art.size() != size()) return;
    QImage layer(box.size(), QImage::Format_ARGB32_Premultiplied);
    layer.fill(Qt::transparent);
    for (int y = 0; y < box.height(); ++y) {
        for (int x = 0; x < box.width(); ++x) {
            const QRgb s = art.pixel(box.x() + x, box.y() + y);
            const int lum = (qRed(s) * 299 + qGreen(s) * 587 + qBlue(s) * 114) / 1000;
            if (lum > 96) continue;
            const int soft = std::clamp((96 - lum) * 3, 0, 255);
            const double t = static_cast<double>(y) / std::max(1, box.height() - 1);
            QColor c = m_keyColor.lighter(135);
            c.setAlpha(std::clamp(static_cast<int>((160.0 + 60.0 * t) * soft / 255.0), 0, 255));
            layer.setPixelColor(x, y, c);
        }
    }
    blurKeyAlpha(layer, 2, m_keyColor.lighter(135));
    // Cut the soft edge with a coverage mask: subtracting a path here would
    // leave the glow of a sharp on the white key next to it.
    QImage cover(box.size(), QImage::Format_ARGB32_Premultiplied);
    cover.fill(Qt::transparent);
    {
        QPainter mp(&cover);
        mp.setRenderHint(QPainter::Antialiasing, true);
        mp.setPen(Qt::NoPen);
        mp.setBrush(Qt::white);
        mp.translate(-box.x(), -box.y());
        mp.drawPolygon(poly);
    }
    for (int y = 0; y < box.height(); ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(layer.scanLine(y));
        const QRgb *coverLine = reinterpret_cast<const QRgb *>(cover.constScanLine(y));
        for (int x = 0; x < box.width(); ++x) {
            const int a = qAlpha(line[x]) * qAlpha(coverLine[x]) / 255;
            if (!a) { line[x] = 0; continue; }
            const QColor c = m_keyColor.lighter(135);
            line[x] = qRgba(c.red() * a / 255, c.green() * a / 255, c.blue() * a / 255, a);
        }
    }
    p.save();
    p.setClipping(false);
    p.drawImage(box.topLeft(), layer);
    p.restore();
}

// Every black key that is not being pressed, grown by one pixel: a straight
// cut along the traced outline still lets the antialiased border of a sharp be
// tinted by the white key behind it.
const QImage &Renderer::blackMask() const {
    QSet<QString> pressed;
    for (const QString &note : m_activeNotes)
        if (note.contains('#')) pressed.insert(note);
    if (!m_blackMask.isNull() && m_blackMaskSize == size() && m_blackMaskPressed == pressed)
        return m_blackMask;
    QImage mask(size(), QImage::Format_ARGB32_Premultiplied);
    mask.fill(Qt::transparent);
    {
        QPainter mp(&mask);
        mp.setRenderHint(QPainter::Antialiasing, true);
        // The stroke is what grows the cut: half of it lands outside the
        // outline, which is exactly the pixel the old path subtraction missed.
        mp.setPen(QPen(Qt::white, 2.0));
        mp.setBrush(Qt::white);
        const double sx = width() / 1600.0, sy = height() / 900.0;
        for (auto it = m_blackKeyPoly.constBegin(); it != m_blackKeyPoly.constEnd(); ++it) {
            if (pressed.contains(it.key())) continue;
            mp.drawPolygon(scalePoly(it.value(), sx, sy));
        }
    }
    m_blackMask = mask;
    m_blackMaskSize = size();
    m_blackMaskPressed = pressed;
    return m_blackMask;
}

// A white key face is about 103 grey, a black key 16 and the grey tip of a
// sharp about 85, so a threshold at 95 keeps the highlight on the drawn white
// key and off every dark part of a sharp, its tip included.
const QImage &Renderer::brightMask() const {
    if (!m_brightMask.isNull() && m_brightMaskSize == size()) return m_brightMask;
    QImage mask(size(), QImage::Format_ARGB32_Premultiplied);
    mask.fill(Qt::transparent);
    const QImage &art = scaledArt();
    if (art.size() == size()) {
        for (int y = 0; y < height(); ++y) {
            const QRgb *src = reinterpret_cast<const QRgb *>(art.constScanLine(y));
            QRgb *out = reinterpret_cast<QRgb *>(mask.scanLine(y));
            for (int x = 0; x < width(); ++x) {
                const QRgb s = src[x];
                const int lum = (qRed(s) * 299 + qGreen(s) * 587 + qBlue(s) * 114) / 1000;
                out[x] = lum >= 95 ? qRgba(255, 255, 255, 255) : qRgba(0, 0, 0, 0);
            }
        }
    }
    m_brightMask = mask;
    m_brightMaskSize = size();
    return m_brightMask;
}

void Renderer::drawWhiteKey(QPainter &p, const QPolygonF &poly) const {
    // Filled a little inside the outline and without any stroke: the key reads
    // as lit glass, and nothing draws a straight line over the drawn key. The
    // soft edge comes from where the lit area stops, not from a blur: a blurred
    // edge fades slowly, and that slow tail is what used to turn the tip of the
    // sharp next to a lit key grey.
    const QPolygonF body = scaledAbout(poly, 0.94, 0.94);
    const QPolygonF glow = scaledAbout(body, 1.06, 1.08);
    const QRect box = glow.boundingRect().toAlignedRect().adjusted(-2, -2, 2, 2)
                          .intersected(QRect(QPoint(0, 0), size()));
    if (box.isEmpty()) return;
    QImage layer(box.size(), QImage::Format_ARGB32_Premultiplied);
    layer.fill(Qt::transparent);
    {
        QPainter lp(&layer);
        lp.setRenderHint(QPainter::Antialiasing, true);
        lp.setPen(Qt::NoPen);
        lp.translate(-box.x(), -box.y());
        lp.setBrush(tone(m_keyColor, 55));
        lp.drawPolygon(glow);
        const QRectF r = body.boundingRect();
        QLinearGradient grad(QPointF(r.left(), r.top()), QPointF(r.left(), r.bottom()));
        grad.setColorAt(0.0, tone(m_keyColor.lighter(130), 110));
        grad.setColorAt(0.55, tone(m_keyColor, 145));
        grad.setColorAt(1.0, tone(m_keyColor.darker(120), 180));
        lp.setBrush(QBrush(grad));
        lp.drawPolygon(body);
    }
    // One raster mask does all three cuts at once: the key outline, every
    // black key that is not pressed, and the light parts of the artwork.
    QImage clip(box.size(), QImage::Format_ARGB32_Premultiplied);
    clip.fill(Qt::transparent);
    {
        QPainter mp(&clip);
        mp.setRenderHint(QPainter::Antialiasing, true);
        mp.setPen(Qt::NoPen);
        mp.setBrush(Qt::white);
        mp.translate(-box.x(), -box.y());
        mp.drawPolygon(poly);
    }
    const QImage &black = blackMask();
    const QImage &bright = brightMask();
    for (int y = 0; y < box.height(); ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(clip.scanLine(y));
        const QRgb *blackLine = reinterpret_cast<const QRgb *>(black.constScanLine(box.y() + y));
        const QRgb *brightLine = reinterpret_cast<const QRgb *>(bright.constScanLine(box.y() + y));
        for (int x = 0; x < box.width(); ++x) {
            int a = qAlpha(line[x]);
            if (!a) continue;
            a = a * (255 - qAlpha(blackLine[box.x() + x])) / 255;
            a = a * qAlpha(brightLine[box.x() + x]) / 255;
            line[x] = qRgba(a, a, a, a);
        }
    }
    {
        QPainter cp(&layer);
        cp.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        cp.drawImage(0, 0, clip);
        cp.end();
    }
    p.save();
    p.setClipping(false);
    p.drawImage(box.topLeft(), layer);
    p.restore();
}

void Renderer::renderScene(QPainter &p) const {
    p.setRenderHint(QPainter::Antialiasing, true);
    // Glow, gradient and edge are all derived from the colour picked in the
    // settings, so any hue keeps the same depth.
    auto tint = [](QColor c, int alpha) { c.setAlpha(alpha); return c; };
    const QColor bassColor = m_bassColor;

    // Keys with highlighting. Black keys go last so the edge of a soft white
    // key can never sit on top of a lit sharp that is pressed at the same time.
    QStringList order = m_activeNotes.values();
    std::sort(order.begin(), order.end(), [](const QString &a, const QString &b) {
        return !a.contains('#') && b.contains('#');
    });
    for (const QString &n : order) {
        if (!m_keyPoly.contains(n)) continue;
        const QPolygonF poly = scalePoly(m_keyPoly.value(n), width() / 1600.0, height() / 900.0);
        if (n.contains('#')) drawBlackKey(p, poly);
        else drawWhiteKey(p, poly);
    }

    // Bass buttons
    for (int id : m_activeBass) {
        if (id < 0 || id >= m_bassPolyById.size()) continue;
        const QPolygonF &src = m_bassPolyById[id];
        {
            QPolygonF poly = scalePoly(src, width() / 1600.0, height() / 900.0);
            if (poly.size() < 3) continue;
            // Draw glow
            QPolygonF glow;
            QRectF r = poly.boundingRect();
            QPointF c = r.center();
            for (const QPointF &q : poly)
                glow << QPointF(c.x() + (q.x() - c.x()) * 1.08, c.y() + (q.y() - c.y()) * 1.10);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(Qt::NoPen);
            p.setBrush(tint(bassColor, 55));
            p.drawPolygon(glow);
            // Shadow
            QPolygonF shadow;
            for (const QPointF &q : poly)
                shadow << QPointF(q.x(), q.y() + 1.5);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(15, 30, 50, 25));
            p.drawPolygon(shadow);
            // Solid tint: without it the pressed button is invisible on the model
            QRectF br = poly.boundingRect();
            p.setRenderHint(QPainter::Antialiasing);
            p.setClipRegion(QRegion(QPolygon(poly.toPolygon())));
            QLinearGradient grad(QPointF(br.left(), br.top()), QPointF(br.left(), br.bottom()));
            grad.setColorAt(0.0, tint(bassColor.lighter(125), 155));
            grad.setColorAt(1.0, tint(bassColor, 215));
            p.setBrush(QBrush(grad));
            p.setPen(QPen(tint(bassColor.lighter(150), 195), 1.2));
            p.drawPolygon(poly);
            p.setClipping(false);
        }
    }
}