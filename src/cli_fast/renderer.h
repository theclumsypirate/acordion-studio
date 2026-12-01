#pragma once
#include <QImage>
#include <QPolygonF>
#include <QVector>

QPolygonF scalePoly(const QPolygonF &src, double sx, double sy);
QPolygonF tightPoly(const QPolygonF &poly);
QPolygonF glowPoly(const QPolygonF &poly);
QPolygonF shadowPoly(const QPolygonF &tight);
QImage highlightPoly(const QImage &base, const QPolygonF &poly,
                     const QVector<QPolygonF> &blackPolys = QVector<QPolygonF>());
QImage highlightBass(const QImage &base, const QPolygonF &poly);