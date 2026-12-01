#pragma once
#include <QWidget>
#include <QColor>
#include <QImage>
#include <QRegion>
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
    // Colour of the highlight painted over a pressed key / bass button.
    void setKeyHighlight(const QColor &c);
    void setBassHighlight(const QColor &c);
    QColor keyHighlight() const { return m_keyColor; }
    QColor bassHighlight() const { return m_bassColor; }
    bool isReady() const;
    int primitiveCount() const;
    QImage grabFramebuffer() const;

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void renderScene(QPainter &p) const;
    // Union of every black key polygon at the current widget size; a white key
    // highlight subtracts it so the black keys in front stay black.
    QRegion blackKeysRegion() const;

    QImage m_baseImg;
    QHash<QString, QPolygonF> m_keyPoly, m_blackKeyPoly;
    // One polygon per bass button, in key_map.json order (row major).
    QVector<QPolygonF> m_bassPolyById;
    mutable QRegion m_blackRegion;
    mutable QSize m_blackRegionSize{-1, -1};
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