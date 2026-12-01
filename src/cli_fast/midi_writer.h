#pragma once

#include "theory.h"
#include <QVector>
#include <QString>

struct SongEvent {
    QStringList melody;
    QStringList bass;
};

void writeVLQ(QDataStream &ds, quint32 value);
bool writeMidiFile(const QString &path, const QVector<SongEvent> &song, int bpm);
