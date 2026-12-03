#pragma once
#include <QWidget>
#include <QColor>
#include <QImage>
#include <QPainterPath>
#include <QPolygonF>
#include <QSet>
#include <QString>
#include <QMatrix4x4>
#include <QVector3D>

class Renderer : public QWidget {
    Q_OBJECT
public:
    explicit Renderer(QWidget *parent = nullptr);
    ~Renderer();

    bool loadModel(const QString &path, QString *error = nullptr);
    void setActiveNotes(const QSet<QString> &notes);
    QString displayNameFor(const QString &note) const;
    QSet<QString> activeNotes() const;
    // Bass buttons are addressed by their index in key_map.json (row major:
    // 6 rows x 20 buttons).  Labels repeat inside a row, so an index is the
    // only way to light exactly the button that was pressed.
    void setActiveBassIds(const QSet<int> &ids);
    void setSqueeze(float v);
    float squeeze() const;
    // How much light falls on the instrument: 1.0 is the artwork as drawn, a
    // larger value lifts the shadows so the stage can be brightened from the
    // settings without touching the picture on disk.
    void setInstrumentLight(float v);
    float instrumentLight() const { return m_light; }
    // Colour of the highlight painted over a pressed key / bass button.
    void setKeyHighlight(const QColor &c);
    void setBassHighlight(const QColor &c);
    QColor keyHighlight() const { return m_keyColor; }
    QColor bassHighlight() const { return m_bassColor; }
    bool isReady() const;
    // The photo behind the instrument. The placement lives in the artwork's
    // own 1600x900 space: zoom 1 means the photo just covers that frame and
    // the centre is where the photo's middle sits, so the key polygons stay
    // valid at every window size.
    void setBackdrop(const QImage &image);
    void setBackdropPlacement(float zoom, const QPointF &center);
    void setBackdropEnabled(bool enabled);
    QImage backdrop() const { return m_backdrop; }
    // The instrument without its studio wall, for the editor's live preview.
    QImage artwork() const { return m_cutout.isNull() ? m_baseImg : m_cutout; }
    bool backdropEnabled() const { return m_backdropEnabled; }
    float backdropZoom() const { return m_backdropZoom; }
    QPointF backdropCenter() const { return m_backdropCenter; }
    // Fills a 1600x900 canvas with the backdrop as the widget would show it.
    void paintCanvas(QPainter &p, const QSizeF &canvas) const;
    int primitiveCount() const;
    QImage grabFramebuffer() const;

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    // What goes on the stage: the opaque picture by itself, the cut-out as soon
    // as a photo is behind it.
    const QImage &stageArt() const { return (m_backdropEnabled && !m_cutout.isNull()) ? m_cutout : m_baseImg; }
    void renderScene(QPainter &p) const;
    // A black key takes the shape of the drawn key: the lit area is the dark
    // pixels of the artwork inside the polygon, feathered, so no straight edge
    // of the polygon can show. A white key is a flat strip, filled a little
    // inside its outline so no edge of the polygon can show either, and it
    // stops at the black keys drawn in front of it.
    void drawBlackKey(QPainter &p, const QPolygonF &poly) const;
    void drawWhiteKey(QPainter &p, const QPolygonF &poly) const;
    // The artwork at the widget size, cached for the key masks above.
    const QImage &scaledArt() const;
    // The same picture with the stage light applied, which is what the stage
    // draws. The masks keep reading the untouched copy, so a brighter stage
    // does not change which pixels count as a white key.
    const QImage &scaledLitArt() const;
    // Raster masks, so the white layer can be cut by what is drawn rather than
    // by a polygon: a path subtraction leaves a sliver along a shared edge, and
    // the grey tip of a sharp lies outside its own outline.
    const QImage &blackMask() const; // every black key that is not pressed, grown 1 px
    const QImage &brightMask() const; // the light parts of the artwork

    QImage m_baseImg;
    // The same artwork with the grey wall removed. It is only drawn when a
    // backdrop is set, so the plain stage keeps the opaque picture (and the
    // page behind it can never show through).
    QImage m_cutout;
    // Only drawn while `backdropEnabled` is on, which happens as soon as a
    // photo is set and turns off again when it is removed.
    QImage m_backdrop;
    bool m_backdropEnabled = false;
    float m_backdropZoom = 1.f;
    QPointF m_backdropCenter{800, 450};
    QHash<QString, QPolygonF> m_keyPoly, m_blackKeyPoly;
    // One polygon per bass button, in key_map.json order (row major).
    QVector<QPolygonF> m_bassPolyById;
    mutable QImage m_artScaled;
    mutable QSize m_artScaledSize{-1, -1};
    mutable QImage m_artLit;
    mutable QSize m_artLitSize{-1, -1};
    mutable float m_artLitLight = 1.f;
    float m_light = 1.f;
    mutable QImage m_blackMask;
    mutable QSize m_blackMaskSize{-1, -1};
    mutable QSet<QString> m_blackMaskPressed;
    mutable QImage m_brightMask;
    mutable QSize m_brightMaskSize{-1, -1};
    QSet<QString> m_activeNotes;
    QSet<int> m_activeBass;
    QColor m_keyColor{90, 180, 255};    // light blue, piano keys
    QColor m_bassColor{255, 176, 72};   // warm amber, bass buttons
    float m_squeeze = 1.0f;
    QMatrix4x4 m_view, m_projection;
    QVector3D m_center;
    float m_scale = 1.f;
    float m_yaw = 0.f, m_pitch = 0.f, m_dist = 3.8f;
    QPoint m_lastPos;
    bool m_ready = false;
};

// Free helper functions for polygon/Synthesia-style overlay processing
QPolygonF scalePoly(const QPolygonF &src, double sx, double sy);
QPolygonF tightPoly(const QPolygonF &poly);
QPolygonF glowPoly(const QPolygonF &poly);
QPolygonF shadowPoly(const QPolygonF &tight);
QImage highlightPoly(const QImage &base, const QPolygonF &poly);
QImage highlightBass(const QImage &base, const QPolygonF &poly);