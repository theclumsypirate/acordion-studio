#pragma once
#include <QImage>
#include <QVector>
#include <QSet>
#include <QString>
#include <QVector3D>
#include <QMatrix4x4>
#include <memory>
#include <vector>

class OffscreenRenderer {
public:
    ~OffscreenRenderer();
    bool init(const QString &modelPath, int width, int height, QString *error = nullptr);
    bool loadMarkers(const QString &path);
    void setShowMarkers(bool on) { m_showMarkers = on; }
    void setSqueeze(float v) { m_squeeze = qBound(0.35f, v, 1.6f); }
    void setCamera(float yaw, float pitch, float dist) {
        m_yaw = yaw; m_pitch = pitch; m_dist = dist;
    }
    QImage renderFrame(const QSet<QString> &activeNotes,
                       const QSet<QString> &bassNotes = QSet<QString>());

private:
    struct GLPrimitive {
        unsigned vao = 0, vbo = 0, ibo = 0, count = 0;
    };
    // GLBModel removed - using static PNG approach
    std::vector<unsigned> m_textures;
    unsigned m_program = 0;
    unsigned m_markerVao = 0, m_markerVbo = 0, m_markerIbo = 0, m_markerCount = 0;
    struct Marker { QString name; QVector3D pos; };
    QVector<Marker> m_keyMarkers, m_bassMarkers;
    float m_squeeze = 1.0f;
    float m_yaw = 0.f, m_pitch = 0.f, m_dist = 3.8f;
    unsigned m_fbo = 0, m_color = 0, m_depth = 0;
    int m_w = 0, m_h = 0;
    QMatrix4x4 m_view, m_proj;
    QVector3D m_center;
    float m_scale = 1.f;
    bool m_ready = false;
    bool m_showMarkers = true;
    QImage m_baseImg;
};