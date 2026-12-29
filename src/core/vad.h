#pragma once
#include <QJsonObject>
#include <QVector>

namespace aha
{
struct VadPostProcessing {
    int minimum = 8, window = 5;
    double threshold = .5;
    int padding = 5, maximum = 2000, silence = 20;
    QJsonObject json() const;
    static VadPostProcessing fromJson(const QJsonObject &object);
    static QString validate(const QJsonObject &object);
};

struct VadSegment {
    int start, confirmed, end;
};
struct VadPreview {
    QVector<double> smoothed;
    QVector<bool> speech;
    QVector<VadSegment> segments;
};
const QVector<double> &exampleProbabilities();
VadPreview simulateVad(const VadPostProcessing &config, const QVector<double> &probabilities);
} // namespace aha
