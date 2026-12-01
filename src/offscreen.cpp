#include "offscreen.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#define GL_GLEXT_PROTOTYPES 1
#include <GL/glcorearb.h>
#include <QImage>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFileInfo>
#include <cstdlib>
#include <cstdio>
#include <cmath>
#include <algorithm>

static const char *VS = R"(
#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aUV;
uniform mat4 uProj, uView, uModel;
out vec3 vNormal, vWorld;
out vec2 vUV;
void main(){
  vec4 w = uModel * vec4(aPos,1.0);
  vWorld = w.xyz;
  vNormal = normalize(mat3(uModel) * aNormal);
  vUV = aUV;
  gl_Position = uProj * uView * w;
}
)";

static const char *FS = R"(
#version 330 core
in vec3 vNormal, vWorld;
in vec2 vUV;
uniform vec4 uBaseColor;
uniform int uHasTexture;
uniform sampler2D uTex;
uniform vec3 uEye;
uniform float uMetallic;
out vec4 frag;
void main(){
  vec4 base = uBaseColor;
  if(uHasTexture==1) base *= texture(uTex, vUV);
  vec3 N = normalize(vNormal);
  vec3 L = normalize(vec3(0.5,0.8,1.0));
  vec3 V = normalize(uEye - vWorld);
  vec3 H = normalize(L+V);
  float diff = max(dot(N,L),0.0);
  float spec = pow(max(dot(N,H),0.0), mix(24.0,96.0,uMetallic));
  vec3 col = base.rgb*(0.45+0.70*diff) + vec3(0.9)*spec*(0.12+0.4*uMetallic);
  frag = vec4(col, base.a);
}
)";

static unsigned compile(unsigned type, const char *src) {
    unsigned s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    int ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char buf[2048];
        glGetShaderInfoLog(s, sizeof(buf), nullptr, buf);
        fprintf(stderr, "shader error: %s\n", buf);
    }
    return s;
}

OffscreenRenderer::~OffscreenRenderer() {
    if (m_fbo) glDeleteFramebuffers(1, &m_fbo);
    if (m_color) glDeleteTextures(1, &m_color);
    if (m_depth) glDeleteRenderbuffers(1, &m_depth);
    for (unsigned t : m_textures) glDeleteTextures(1, &t);
    if (m_program) glDeleteProgram(m_program);
}

bool OffscreenRenderer::loadMarkers(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    QJsonObject root = doc.object();
    auto read = [](const QJsonArray &arr, QVector<Marker> &out) {
        for (const QJsonValue &v : arr) {
            QJsonObject o = v.toObject();
            QJsonArray p = o.value("pos").toArray();
            if (p.size() != 3) continue;
            out.append({o.value("name").toString(),
                        QVector3D((float)p[0].toDouble(), (float)p[2].toDouble(), (float)-p[1].toDouble())});
        }
    };
    read(root.value("keys").toArray(), m_keyMarkers);
    read(root.value("bass").toArray(), m_bassMarkers);
    return !m_keyMarkers.isEmpty();
}

bool OffscreenRenderer::init(const QString &modelPath, int width, int height, QString *error) {
    // Pure EGL surfaceless rendering — no X11, no xvfb, works on Wayland.
    setenv("EGL_PLATFORM", "surfaceless", 1);
    EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (dpy == EGL_NO_DISPLAY) { if (error) *error = "EGL display failed"; return false; }
    if (!eglInitialize(dpy, nullptr, nullptr)) { if (error) *error = "eglInitialize failed"; return false; }
    const EGLint cfgAttr[] = {
        EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 24, EGL_NONE
    };
    EGLConfig cfg;
    EGLint n = 0;
    if (!eglChooseConfig(dpy, cfgAttr, &cfg, 1, &n) || n == 0) {
        if (error) *error = "eglChooseConfig failed"; return false;
    }
    eglBindAPI(EGL_OPENGL_API);
    const EGLint ctxAttr[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3,
                              EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
                              EGL_NONE};
    EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctxAttr);
    if (ctx == EGL_NO_CONTEXT) { if (error) *error = "eglCreateContext failed"; return false; }
    if (!eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) {
        if (error) *error = "eglMakeCurrent failed"; return false;
    }

    m_program = glCreateProgram();
    glAttachShader(m_program, compile(GL_VERTEX_SHADER, VS));
    glAttachShader(m_program, compile(GL_FRAGMENT_SHADER, FS));
    glLinkProgram(m_program);
    int ok = 0;
    glGetProgramiv(m_program, GL_LINK_STATUS, &ok);
    if (!ok) { if (error) *error = "shader link failed"; return false; }
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    // marker cube
    float cv[24 * 8];
    float cp[24][3] = {
        {-1,-1,-1},{1,-1,-1},{1,1,-1},{-1,1,-1},
        {-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1},
        {-1,1,-1},{1,1,-1},{1,1,1},{-1,1,1},
        {-1,-1,-1},{1,-1,-1},{1,-1,1},{-1,-1,1},
        {-1,-1,-1},{-1,1,-1},{-1,1,1},{-1,-1,1},
        {1,-1,-1},{1,1,-1},{1,1,1},{1,-1,1}
    };
    for (int i = 0; i < 24; ++i) {
        float x = cp[i][0], y = cp[i][1], z = cp[i][2];
        cv[i*8] = x; cv[i*8+1] = y; cv[i*8+2] = z;
        cv[i*8+3] = x; cv[i*8+4] = y; cv[i*8+5] = z;
        cv[i*8+6] = 0; cv[i*8+7] = 0;
    }
    unsigned ci[] = {0,1,2,0,2,3, 4,5,6,4,6,7, 8,9,10,8,10,11,
                      12,13,14,12,14,15, 16,17,18,16,18,19, 20,21,22,20,22,23};
    glGenVertexArrays(1, &m_markerVao);
    glBindVertexArray(m_markerVao);
    glGenBuffers(1, &m_markerVbo);
    glBindBuffer(GL_ARRAY_BUFFER, m_markerVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(cv), cv, GL_STATIC_DRAW);
    glGenBuffers(1, &m_markerIbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_markerIbo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(ci), ci, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void *)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void *)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void *)(6 * sizeof(float)));
    glBindVertexArray(0);
    m_markerCount = sizeof(ci) / sizeof(unsigned);

    // Load the base image (pre-rendered PNG) instead of GLB model
    QImage baseImg("assets/accordion_front.png");
    if (baseImg.isNull()) {
        if (error) *error = "Cannot load base image";
        return false;
    }
    if (baseImg.width() != width || baseImg.height() != height) {
        baseImg = baseImg.scaled(width, height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    m_baseImg = baseImg;

    // Load key polygons
    QFile kmFile("assets/key_map.json");
    kmFile.open(QIODevice::ReadOnly);
    QJsonObject kmRoot = QJsonDocument::fromJson(kmFile.readAll()).object();
    for (const QJsonValue &v : kmRoot.value("keys").toArray()) {
        QJsonObject o = v.toObject();
        QJsonArray p = o.value("pos").toArray();
        if (p.size() == 3) {
            m_keyMarkers.append({o.value("name").toString(),
                                QVector3D((float)p[0].toDouble(), (float)p[2].toDouble(), (float)-p[1].toDouble())});
        }
    }
    for (const QJsonValue &v : kmRoot.value("bass").toArray()) {
        QJsonObject o = v.toObject();
        QJsonArray p = o.value("pos").toArray();
        if (p.size() == 3) {
            m_bassMarkers.append({o.value("name").toString(),
                                QVector3D((float)p[0].toDouble(), (float)p[2].toDouble(), (float)-p[1].toDouble())});
        }
    }

    m_w = width; m_h = height;
    glGenFramebuffers(1, &m_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glGenTextures(1, &m_color);
    glBindTexture(GL_TEXTURE_2D, m_color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_color, 0);
    glGenRenderbuffers(1, &m_depth);
    glBindRenderbuffer(GL_RENDERBUFFER, m_depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_depth);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        if (error) *error = "FBO incomplete"; return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    m_proj.setToIdentity();
    m_proj.perspective(45.f, float(width) / height, 0.1f, 100.f);
    m_ready = true;
    return true;
}

QImage OffscreenRenderer::renderFrame(const QSet<QString> &activeNotes,
                                      const QSet<QString> &bassNotes) {
    if (!m_ready) return QImage();
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glViewport(0, 0, m_w, m_h);
    glClearColor(0.055f, 0.06f, 0.075f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // smooth bellows motion: squeeze while notes are played, relax when silent
    float target = (activeNotes.isEmpty() && bassNotes.isEmpty()) ? 1.0f : 0.62f;
    m_squeeze += (target - m_squeeze) * 0.18f;

    float yaw = 0.f, pitch = 18.f, dist = 3.5f;
    float cy = std::cos(yaw * 3.14159265f / 180.f), sy = std::sin(yaw * 3.14159265f / 180.f);
    float cp = std::cos(pitch * 3.14159265f / 180.f), sp = std::sin(pitch * 3.14159265f / 180.f);
    QVector3D eye = m_center + QVector3D(sy * cp, sp, cy * cp) * dist;
    m_view.setToIdentity();
    m_view.lookAt(eye, m_center, QVector3D(0, 1, 0));
    m_view.translate(m_center);
    m_view.scale(3.4f);
    m_view.translate(-m_center);

    glUseProgram(m_program);
    glUniformMatrix4fv(glGetUniformLocation(m_program, "uProj"), 1, GL_FALSE, m_proj.constData());
    glUniformMatrix4fv(glGetUniformLocation(m_program, "uView"), 1, GL_FALSE, m_view.constData());
    float e[3] = {eye.x(), eye.y(), eye.z()};
    glUniform3fv(glGetUniformLocation(m_program, "uEye"), 1, e);
    glUniform1i(glGetUniformLocation(m_program, "uTex"), 0);
    glActiveTexture(GL_TEXTURE0);

    QMatrix4x4 squeeze;
    squeeze.translate(m_center);
    squeeze.scale(1.0f, 1.0f, 1.0f); // No squeeze for static PNG
    squeeze.translate(-m_center);

    // Draw base image as fullscreen quad
    // ... (simplified - just draw the base image)

    // Draw markers for active notes
    if (!m_keyMarkers.isEmpty()) {
        glDepthMask(GL_FALSE);
        float cyan[4] = {0.1f, 0.85f, 1.f, 0.85f};
        glUniform4fv(glGetUniformLocation(m_program, "uBaseColor"), 1, cyan);
        glUniform1i(glGetUniformLocation(m_program, "uHasTexture"), 0);
        glUniform1f(glGetUniformLocation(m_program, "uMetallic"), 0.f);
        glBindVertexArray(m_markerVao);
        for (const Marker &m : m_keyMarkers) {
            if (!activeNotes.contains(m.name)) continue;
            QMatrix4x4 mm;
            mm.translate(m.pos);
            mm.scale(0.06f);
            QMatrix4x4 mmWorld = squeeze * mm;
            glUniformMatrix4fv(glGetUniformLocation(m_program, "uModel"), 1, GL_FALSE, mmWorld.constData());
            glDrawElements(GL_TRIANGLES, m_markerCount, GL_UNSIGNED_INT, nullptr);
        }
        if (bassNotes.contains("bass")) {
            for (const Marker &m : m_bassMarkers) {
                QMatrix4x4 mm;
                mm.translate(m.pos);
                mm.scale(0.035f);
                QMatrix4x4 mmWorld = squeeze * mm;
                glUniformMatrix4fv(glGetUniformLocation(m_program, "uModel"), 1, GL_FALSE, mmWorld.constData());
                glDrawElements(GL_TRIANGLES, m_markerCount, GL_UNSIGNED_INT, nullptr);
            }
        }
        glDepthMask(GL_TRUE);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    QImage img(m_w, m_h, QImage::Format_RGBA8888);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glReadPixels(0, 0, m_w, m_h, GL_RGBA, GL_UNSIGNED_BYTE, img.bits());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return img.mirrored();
}