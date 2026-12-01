#include "renderer.h"
#include <QPainter>
#include <QPen>
#include <QColor>
#include <QLinearGradient>
#include <QPolygonF>
#include <QPointF>
#include <QRectF>
#include <cmath>

// Gaussian blur approximating PIL's ImageFilter.GaussianBlur(radius).
static QImage blurImage(const QImage &src, double radius) {
    if (radius <= 0) return src;
    // Grayscale8: blur the byte values directly
    if (src.format() == QImage::Format_Grayscale8) {
        int k = qMax(1, int(ceil(radius * 3.0)));
        if (k % 2 == 0) k += 1;
        QVector<double> w(k);
        double sum = 0;
        for (int i = 0; i < k; ++i) {
            double x = i - k / 2;
            w[i] = exp(-(x * x) / (2 * radius * radius));
            sum += w[i];
        }
        for (int i = 0; i < k; ++i) w[i] /= sum;
        QImage tmp(src.size(), QImage::Format_Grayscale8);
        QImage out(src.size(), QImage::Format_Grayscale8);
        for (int y = 0; y < src.height(); ++y) {
            const uchar *row = src.constScanLine(y);
            uchar *orow = tmp.scanLine(y);
            for (int x = 0; x < src.width(); ++x) {
                double s = 0;
                for (int i = 0; i < k; ++i) {
                    int xx = qBound(0, x + i - k/2, src.width() - 1);
                    s += row[xx] * w[i];
                }
                orow[x] = (uchar)qBound(0, (int)s, 255);
            }
        }
        for (int x = 0; x < src.width(); ++x) {
            for (int y = 0; y < src.height(); ++y) {
                double s = 0;
                for (int i = 0; i < k; ++i) {
                    int yy = qBound(0, y + i - k/2, src.height() - 1);
                    s += tmp.constScanLine(yy)[x] * w[i];
                }
                out.scanLine(y)[x] = (uchar)qBound(0, (int)s, 255);
            }
        }
        return out;
    }
    // Build a separable Gaussian kernel
    int k = qMax(1, int(ceil(radius * 3.0)));
    if (k % 2 == 0) k += 1;
    QVector<double> w(k);
    double sum = 0;
    for (int i = 0; i < k; ++i) {
        double x = i - k / 2;
        w[i] = exp(-(x * x) / (2 * radius * radius));
        sum += w[i];
    }
    for (int i = 0; i < k; ++i) w[i] /= sum;

    QImage tmp(src.size(), QImage::Format_ARGB32_Premultiplied);
    QImage out(src.size(), QImage::Format_ARGB32_Premultiplied);
    const QImage in = src.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    // horizontal
    for (int y = 0; y < in.height(); ++y) {
        const QRgb *row = (const QRgb *)in.constScanLine(y);
        QRgb *orow = (QRgb *)tmp.scanLine(y);
        for (int x = 0; x < in.width(); ++x) {
            double a=0,r=0,g=0,b=0;
            for (int i = 0; i < k; ++i) {
                int xx = qBound(0, x + i - k/2, in.width() - 1);
                QRgb px = row[xx];
                a += qAlpha(px) * w[i]; r += qRed(px) * w[i];
                g += qGreen(px) * w[i]; b += qBlue(px) * w[i];
            }
            orow[x] = qRgba((int)r,(int)g,(int)b,(int)a);
        }
    }
    // vertical
    for (int x = 0; x < in.width(); ++x) {
        for (int y = 0; y < in.height(); ++y) {
            double a=0,r=0,g=0,b=0;
            for (int i = 0; i < k; ++i) {
                int yy = qBound(0, y + i - k/2, in.height() - 1);
                QRgb px = ((const QRgb *)tmp.constScanLine(yy))[x];
                a += qAlpha(px) * w[i]; r += qRed(px) * w[i];
                g += qGreen(px) * w[i]; b += qBlue(px) * w[i];
            }
            ((QRgb *)out.scanLine(y))[x] = qRgba((int)r,(int)g,(int)b,(int)a);
        }
    }
    return out;
}

// MaxFilter(size) dilation for grayscale masks (PIL ImageFilter.MaxFilter).
static QImage dilateImage(const QImage &src, int size) {
    if (size <= 1) return src;
    QImage out(src.size(), QImage::Format_Grayscale8);
    int h = size / 2;
    for (int y = 0; y < src.height(); ++y) {
        uchar *orow = out.scanLine(y);
        for (int x = 0; x < src.width(); ++x) {
            uchar mx = 0;
            for (int dy = -h; dy <= h; ++dy) {
                int yy = qBound(0, y + dy, src.height() - 1);
                const uchar *row = src.constScanLine(yy);
                for (int dx = -h; dx <= h; ++dx) {
                    int xx = qBound(0, x + dx, src.width() - 1);
                    mx = qMax(mx, row[xx]);
                }
            }
            orow[x] = mx;
        }
    }
    return out;
}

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

QPolygonF shadowPoly(const QPolygonF &tight) {
    QPolygonF shadow;
    for (const QPointF &q : tight) shadow << QPointF(q.x(), q.y() + 2);
    return shadow;
}

// Optimized replica of tools/make_ode_to_joy.py highlight().
// All work is done in a small crop around the polygon for speed.
QImage highlightPoly(const QImage &base, const QPolygonF &poly,
                     const QVector<QPolygonF> &blackPolys) {
    if (poly.size() < 3) return base;
    QImage result = base.convertToFormat(QImage::Format_ARGB32_Premultiplied);

    QPointF c;
    for (const QPointF &q : poly) c += q;
    c /= poly.size();
    double y0 = poly.boundingRect().top(), y1 = poly.boundingRect().bottom();

    // crop region with padding for glow/blur
    QRectF bb = poly.boundingRect().adjusted(-14, -14, 14, 14);
    QRect crop = bb.toAlignedRect().intersected(result.rect());
    if (crop.isEmpty()) return base;
    int cw = crop.width(), ch = crop.height();
    QPoint off = crop.topLeft();

    // translate polygon into crop coordinates
    auto toCrop = [&](const QPolygonF &p) {
        QPolygonF out;
        for (const QPointF &q : p) out << QPointF(q.x() - off.x(), q.y() - off.y());
        return out;
    };
    QPolygonF pc = toCrop(poly);
    QPointF cc = c - QPointF(off.x(), off.y());

    // soft glow
    QImage glow(cw, ch, QImage::Format_ARGB32_Premultiplied);
    glow.fill(Qt::transparent);
    QPainter gp(&glow);
    gp.setRenderHint(QPainter::Antialiasing, true);
    gp.setPen(Qt::NoPen);
    gp.setBrush(QColor(170, 210, 255, 20));
    QPolygonF gp2;
    for (const QPointF &q : pc)
        gp2 << QPointF(cc.x() + (q.x() - cc.x()) * 1.05, cc.y() + (q.y() - cc.y()) * 1.07);
    gp.drawPolygon(gp2);
    gp.end();
    glow = blurImage(glow, 3.0);
    { QPainter p(&result); p.drawImage(crop.topLeft(), glow); }

    // contact shadow
    QImage shadow(cw, ch, QImage::Format_ARGB32_Premultiplied);
    shadow.fill(Qt::transparent);
    QPainter sp(&shadow);
    sp.setRenderHint(QPainter::Antialiasing, true);
    sp.setPen(Qt::NoPen);
    sp.setBrush(QColor(15, 30, 50, 30));
    QPolygonF shp;
    for (const QPointF &q : pc) shp << QPointF(q.x(), q.y() + 2);
    sp.drawPolygon(shp);
    sp.end();
    shadow = blurImage(shadow, 1.5);
    { QPainter p(&result); p.drawImage(crop.topLeft(), shadow); }

    // mask (0.96/0.98), blurred
    QImage mask(cw, ch, QImage::Format_Grayscale8);
    mask.fill(0);
    QPainter mp(&mask);
    mp.setRenderHint(QPainter::Antialiasing, true);
    mp.setPen(Qt::NoPen);
    mp.setBrush(Qt::white);
    QPolygonF maskPoly;
    for (const QPointF &q : pc)
        maskPoly << QPointF(cc.x() + (q.x() - cc.x()) * 0.96, cc.y() + (q.y() - cc.y()) * 0.98);
    mp.drawPolygon(maskPoly);
    mp.end();
    mask = blurImage(mask, 0.8);

    // subtract black keys that actually intersect this key (crop only)
    for (const QPolygonF &bp : blackPolys) {
        if (bp.size() < 3) continue;
        QRectF br = bp.boundingRect();
        if (!br.intersects(bb)) continue;
        QPolygonF bc = toCrop(bp);
        QImage bm(cw, ch, QImage::Format_Grayscale8);
        bm.fill(0);
        QPainter bmp(&bm);
        bmp.setRenderHint(QPainter::Antialiasing, true);
        bmp.setPen(Qt::NoPen);
        bmp.setBrush(Qt::white);
        bmp.drawPolygon(bc);
        bmp.end();
        bm = blurImage(bm, 1.0);
        bm = dilateImage(bm, 3);
        for (int y = 0; y < ch; ++y) {
            uchar *mr = mask.scanLine(y);
            uchar *brw = bm.scanLine(y);
            for (int x = 0; x < cw; ++x) {
                int v = int(mr[x]) - int(brw[x]);
                mr[x] = (uchar)qBound(0, v, 255);
            }
        }
    }

    // vertical gradient with mask alpha (premultiplied)
    QImage gl(cw, ch, QImage::Format_ARGB32_Premultiplied);
    gl.fill(Qt::transparent);
    for (int y = 0; y < ch; ++y) {
        double ty = y + off.y();
        double t = qBound(0.0, (ty - y0) / std::max(1.0, y1 - y0), 1.0);
        double v = 0.45 + 0.55 * t;
        int R = int(180 + 55 * v), G = int(210 + 40 * v), B = 255;
        uchar *gr = gl.scanLine(y);
        const uchar *mr = mask.constScanLine(y);
        for (int x = 0; x < cw; ++x) {
            int a = mr[x];
            if (a <= 0) continue;
            gr[x*4+0] = (uchar)((R * a) / 255);
            gr[x*4+1] = (uchar)((G * a) / 255);
            gr[x*4+2] = (uchar)((B * a) / 255);
            gr[x*4+3] = (uchar)a;
        }
    }
    { QPainter p(&result); p.drawImage(crop.topLeft(), gl); }

    // far-edge catch
    QImage edge(cw, ch, QImage::Format_ARGB32_Premultiplied);
    edge.fill(Qt::transparent);
    QPainter ep(&edge);
    ep.setRenderHint(QPainter::Antialiasing, true);
    ep.setPen(QPen(QColor(240, 248, 255, 45), 1.0));
    ep.drawLine(pc[0], pc[1]);
    ep.end();
    edge = blurImage(edge, 0.5);
    { QPainter p(&result); p.drawImage(crop.topLeft(), edge); }

    return result;
}

QImage highlightBass(const QImage &base, const QPolygonF &poly) {
    if (poly.isEmpty()) return base;
    QImage result = base.copy();
    QPainter p(&result);
    p.setRenderHint(QPainter::Antialiasing, true);

    QPolygonF tight = tightPoly(poly);
    QPointF c = poly.boundingRect().center();

    // Glow (color from tools/make_ode_to_joy.py)
    QPolygonF glow;
    for (const QPointF &q : poly)
        glow << QPointF(c.x() + (q.x() - c.x()) * 1.05, c.y() + (q.y() - c.y()) * 1.07);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(170, 210, 255, 20));
    p.drawPolygon(glow);

    // Shadow
    QPolygonF shadow;
    for (const QPointF &q : tight)
        shadow << QPointF(q.x(), q.y() + 2);
    p.setBrush(QColor(15, 30, 50, 30));
    p.drawPolygon(shadow);

    // Mask for bass button area
    QImage mask(result.size(), QImage::Format_Alpha8);
    mask.fill(0);
    QPainter mp(&mask);
    mp.setRenderHint(QPainter::Antialiasing);
    mp.setBrush(Qt::white);
    mp.setPen(Qt::NoPen);
    mp.drawPolygon(tight);  // draw at original position (match Python)
    mp.end();

    // Gradient tint
    QImage tint(result.size(), QImage::Format_ARGB32_Premultiplied);
    tint.fill(0);
    int y0 = tight.boundingRect().top(), y1 = tight.boundingRect().bottom();
    for (int y = y0; y <= y1 && y < result.height(); ++y) {
        float t = (y - y0) / std::max(1.0, static_cast<double>(y1 - y0));
        float v = 0.45 + 0.55 * std::min((float)t, 1.0f);
        int r = int(180 + 55 * std::min(v, 1.0f));
        int g = int(210 + 40 * std::min(v, 1.0f));
        int b = 255;
        // Python putalpha(mask) makes the interior alpha ~255 (nearly opaque)
        int a = 235 + int(20 * std::min(v, 1.0f));
        for (int x = 0; x < result.width(); ++x) {
            if (mask.pixelColor(x, y).alpha() > 0) {
                tint.setPixelColor(x, y, QColor(r, g, b, a));
            }
        }
    }
    p.setClipRegion(QRegion(QPolygon(tight.toPolygon())));
    p.drawImage(0, 0, tint);

    // Edge highlight
    p.setClipping(false);
    p.setPen(QPen(QColor(240, 248, 255, 45), 1.0));
    p.drawLine(tight[0], tight[1]);

    return result;
}