#pragma once
#include <QWidget>
#include <QImage>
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
    void setActiveBass(const QSet<QString> &notes);
    void setSqueeze(float v);
    float squeeze() const;
    bool isReady() const;
    int primitiveCount() const;
    QImage grabFramebuffer() const;

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void renderScene(QPainter &p) const;

    QImage m_baseImg;
    QHash<QString, QPolygonF> m_keyPoly, m_blackKeyPoly;
    // Stradella labels repeat (the wheel covers 20 columns with 12 names), so
    // every label can own more than one button on the image.
    QHash<QString, QVector<QPolygonF>> m_bassPoly;
    QSet<QString> m_activeNotes, m_activeBass;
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