#pragma once
#include <QDialog>
#include <QImage>
#include <QPointF>

class CropCanvas;

// Editor for the photo that sits behind the instrument. The frame always
// keeps the stage's 16:9 shape, so whatever is saved here is exactly what the
// perform page shows: the user drags the photo under the frame and scrolls to
// zoom, with the accordion drawn on top so the crop is picked against the
// real composition.
class BackgroundEditor : public QDialog {
    Q_OBJECT
public:
    BackgroundEditor(const QImage &photo, float zoom, const QPointF &center,
                     const QImage &artwork, QWidget *parent = nullptr);

    // Placement of the photo in the artwork's 1600x900 space.
    float zoom() const;
    QPointF center() const;

private:
    CropCanvas *m_canvas = nullptr;
};
