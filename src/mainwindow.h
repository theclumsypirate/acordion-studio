#pragma once
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QPushButton>
#include <QLabel>
#include <QTimer>
#include <QSet>
#include "renderer.h"
#include "audio.h"
#include "theory.h"

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void keyPressEvent(QKeyEvent *e) override;
    void keyReleaseEvent(QKeyEvent *e) override;

private slots:
    void play();
    void stop();
    void exportVideo();
    void tick();
    void bassClicked(int id);

private:
    Renderer *m_renderer = nullptr;
    AudioEngine m_audio;
    QPlainTextEdit *m_melody = nullptr;
    QPlainTextEdit *m_bassLine = nullptr;
    QSpinBox *m_bpm = nullptr;
    QPushButton *m_play = nullptr;
    QPushButton *m_bellows = nullptr;
    QLabel *m_status = nullptr;
    QTimer m_timer;
    QVector<Theory::SongEvent> m_song;
    int m_step = 0;
    QSet<QString> m_held;
    QHash<int, QStringList> m_bassMap;
    QStringList m_bassLabels;
};