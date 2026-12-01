#include "midi_writer.h"
#include <QDataStream>
#include <QByteArray>
#include <QFile>
#include <QtEndian>

void writeVLQ(QDataStream &ds, quint32 value) {
    if (value == 0) {
        ds << (quint8)0;
        return;
    }
    QByteArray bytes;
    while (value > 0) {
        bytes.prepend(char(value & 0x7F));
        value >>= 7;
    }
    for (int i = 0; i < bytes.size() - 1; ++i) {
        bytes[i] |= 0x80;
    }
    ds.writeRawData(bytes.constData(), bytes.size());
}

bool writeMidiFile(const QString &path, const QVector<SongEvent> &song, int bpm) {
    QFile midiFile(path);
    if (!midiFile.open(QIODevice::WriteOnly)) return false;
    
    QDataStream ds(&midiFile);
    ds.setByteOrder(QDataStream::LittleEndian);
    
    // MIDI header - format 1, 2 tracks, 480 ticks/quarter
    ds.writeRawData("MThd", 4);
    quint32 headerSize = qToBigEndian((quint32)6);
    ds.writeRawData(reinterpret_cast<const char*>(&headerSize), 4);
    ds << (quint16)1 << (quint16)2 << (quint16)480;
    
    // Track 0: tempo track
    ds.writeRawData("MTrk", 4);
    QByteArray tempoTrack;
    QDataStream ts(&tempoTrack, QIODevice::WriteOnly);
    ts.setByteOrder(QDataStream::LittleEndian);
    ts << (quint8)0 << (quint8)0xFF << (quint8)0x58 << (quint8)4 << (quint8)4 << (quint8)2 << (quint8)24 << (quint8)8;
    int tempo = 60000000 / bpm;
    ts << (quint8)0 << (quint8)0xFF << (quint8)0x51 << (quint8)3
       << (quint8)(tempo >> 16) << (quint8)(tempo >> 8) << (quint8)tempo;
    ts << (quint8)0 << (quint8)0xFF << (quint8)0x2F << (quint8)0;
    quint32 tempoTrackSize = qToBigEndian((quint32)tempoTrack.size());
    ds.writeRawData(reinterpret_cast<const char*>(&tempoTrackSize), 4);
    ds.writeRawData(tempoTrack.constData(), tempoTrack.size());
    
    // Track 1: notes
    ds.writeRawData("MTrk", 4);
    QByteArray noteTrack;
    QDataStream ns(&noteTrack, QIODevice::WriteOnly);
    ns.setByteOrder(QDataStream::LittleEndian);
    ns << (quint8)0 << (quint8)0xC0 << (quint8)21; // accordion
    ns << (quint8)0 << (quint8)0xC1 << (quint8)21; // accordion bass
    
    for (int i = 0; i < song.size(); ++i) {
        const SongEvent &e = song[i];
        quint32 beatTicks = 480; // one quarter note
        
        // Melody notes on channel 0
        for (const QString &n : e.melody) {
            int midi = Theory::noteToMidi(n);
            if (midi >= 0) {
                writeVLQ(ns, 0);
                ns << (quint8)0x90 << (quint8)(midi & 0x7F) << (quint8)80;
            }
        }
        // Bass notes on channel 1
        for (const QString &b : e.bass) {
            int midi = Theory::noteToMidi(b);
            if (midi >= 0) {
                writeVLQ(ns, 0);
                ns << (quint8)0x91 << (quint8)(midi & 0x7F) << (quint8)90;
            }
        }
        // Note off after beat
        for (const QString &n : e.melody) {
            int midi = Theory::noteToMidi(n);
            if (midi >= 0) {
                writeVLQ(ns, 480);
                ns << (quint8)0x80 << (quint8)(midi & 0x7F) << (quint8)40;
            }
        }
        for (const QString &b : e.bass) {
            int midi = Theory::noteToMidi(b);
            if (midi >= 0) {
                writeVLQ(ns, 480);
                ns << (quint8)0x81 << (quint8)(midi & 0x7F) << (quint8)40;
            }
        }
    }
    
    // End of track
    writeVLQ(ns, 0);
    ns << (quint8)0xFF << (quint8)0x2F << (quint8)0;
    quint32 trackSize = qToBigEndian((quint32)noteTrack.size());
    ds.writeRawData(reinterpret_cast<const char*>(&trackSize), 4);
    ds.writeRawData(noteTrack.constData(), noteTrack.size());
    return true;
}
