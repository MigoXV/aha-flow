#include "core/vad.h"
#include <algorithm>
#include <cmath>
namespace aha
{
QJsonObject VadPostProcessing::json() const
{
    return {{"min_speech_frame", minimum}, {"smooth_window_size", window}, {"speech_threshold", threshold},
            {"pad_start_frame", padding},  {"max_speech_frame", maximum},  {"min_silence_frame", silence}};
}

VadPostProcessing VadPostProcessing::fromJson(const QJsonObject &obj)
{
    VadPostProcessing v;
    v.minimum = obj["min_speech_frame"].toInt(v.minimum);
    v.window = obj["smooth_window_size"].toInt(v.window);
    v.threshold = obj["speech_threshold"].toDouble(v.threshold);
    v.padding = obj["pad_start_frame"].toInt(v.padding);
    v.maximum = obj["max_speech_frame"].toInt(v.maximum);
    v.silence = obj["min_silence_frame"].toInt(v.silence);
    return v;
}

QString VadPostProcessing::validate(const QJsonObject &o)
{
    const auto fields = VadPostProcessing{}.json();
    for (auto it = o.begin(); it != o.end(); ++it) {
        if (!fields.contains(it.key()))
            return "存在未知的断句参数";
        if (it.value().isNull())
            continue;
        if (it.key() == "speech_threshold") {
            const double p = it.value().toDouble(-1);
            if (!std::isfinite(p) || p < 0 || p > 1)
                return "语音阈值应在 0 到 1 之间";
        } else if (it.value().toInt() < 1 || it.value().toInt() > 2000)
            return "断句时长应为 1 至 2000 帧";
    }
    const auto cfg = fromJson(o);
    if (cfg.minimum > cfg.maximum)
        return "最短语音不能超过最长语音";
    return {};
}

const QVector<double> &exampleProbabilities()
{
    // Three seconds of synthetic probabilities, sampled every 10 ms. No microphone data.
    static const QVector<double> example{
        0.1,   0.1,   0.1,   0.1,   0.305, 0.217, 0.181, 0.123, 0.19,  0.148, 0.17,  0.025, 0.157, 0.221, 0.171, 0.218,
        0.21,  0.2,   0.1,   0.1,   0.1,   0.1,   0.9,   0.9,   0.9,   0.9,   0.9,   0.1,   0.1,   0.1,   0.1,   0.087,
        0.082, 0.074, 0.223, 0.126, 0.192, 0.025, 0.025, 0.025, 0.169, 0.149, 0.175, 0.337, 0.186, 0.138, 0.209, 0.109,
        0.167, 0.188, 0.154, 0.121, 0.025, 0.1,   0.1,   0.1,   0.1,   0.9,   0.9,   0.9,   0.9,   0.849, 0.822, 0.765,
        0.962, 0.767, 0.882, 0.942, 0.944, 0.915, 0.846, 0.599, 0.555, 0.549, 0.706, 0.744, 0.668, 0.726, 0.919, 0.957,
        0.975, 0.848, 0.975, 0.822, 0.691, 0.698, 0.817, 0.858, 0.908, 0.863, 0.945, 0.862, 0.866, 0.925, 0.922, 0.863,
        0.927, 0.937, 0.644, 0.64,  0.713, 0.742, 0.857, 0.833, 0.91,  0.874, 0.9,   0.9,   0.9,   0.9,   0.1,   0.1,
        0.1,   0.1,   0.169, 0.232, 0.025, 0.159, 0.1,   0.1,   0.1,   0.1,   0.9,   0.9,   0.9,   0.9,   0.736, 0.857,
        0.964, 0.867, 0.928, 0.805, 0.948, 0.975, 0.945, 0.966, 0.817, 0.745, 0.817, 0.748, 0.896, 0.851, 0.956, 0.934,
        0.775, 0.935, 0.975, 0.89,  0.975, 0.798, 0.64,  0.64,  0.686, 0.929, 0.895, 0.919, 0.975, 0.947, 0.862, 0.975,
        0.975, 0.831, 0.884, 0.64,  0.725, 0.709, 0.736, 0.934, 0.975, 0.904, 0.9,   0.9,   0.9,   0.9,   0.1,   0.1,
        0.1,   0.1,   0.107, 0.203, 0.148, 0.199, 0.136, 0.096, 0.068, 0.07,  0.109, 0.142, 0.272, 0.247, 0.222, 0.321,
        0.098, 0.19,  0.053, 0.164, 0.025, 0.09,  0.122, 0.075, 0.1,   0.1,   0.1,   0.1,   0.9,   0.9,   0.9,   0.9,
        0.792, 0.822, 0.85,  0.791, 0.783, 0.938, 0.921, 0.873, 0.975, 0.957, 0.722, 0.654, 0.782, 0.824, 0.843, 0.78,
        0.761, 0.8,   0.879, 0.975, 0.975, 0.847, 0.895, 0.723, 0.692, 0.64,  0.866, 0.845, 0.781, 0.865, 0.836, 0.822,
        0.946, 0.972, 0.858, 0.915, 0.74,  0.835, 0.64,  0.807, 0.883, 0.896, 0.847, 0.9,   0.9,   0.9,   0.9,   0.1,
        0.1,   0.1,   0.1,   0.203, 0.255, 0.092, 0.094, 0.21,  0.182, 0.033, 0.025, 0.082, 0.028, 0.319, 0.236, 0.303,
        0.241, 0.113, 0.077, 0.065, 0.18,  0.215, 0.025, 0.081, 0.132, 0.053, 0.092, 0.184, 0.24,  0.224, 0.088, 0.169,
        0.025, 0.03,  0.079, 0.149, 0.034, 0.102, 0.084, 0.117, 0.1,   0.1,   0.1,   0.1};
    return example;
}

VadPreview simulateVad(const VadPostProcessing &v, const QVector<double> &input)
{
    VadPreview result;
    if (!VadPostProcessing::validate(v.json()).isEmpty())
        return result;
    enum Phase { Quiet, PossibleSpeech, Speech, PossibleSilence };
    Phase phase = Quiet;
    int count = 0, quiet = 0, lastEnd = -1, start = -1, confirmed = -1;
    bool split = false;
    double sum = 0;
    // Zero-based frame indices. FireRed reports the frame that confirmed the end.
    const auto finish = [&](int at) {
        result.segments.append(VadSegment{start, confirmed, at});
        lastEnd = at;
        start = -1;
        count = 0;
    };
    for (int i = 0; i < input.size(); ++i) {
        sum += input[i];
        if (i >= v.window)
            sum -= input[i - v.window];
        const double probability = sum / std::min(v.window, i + 1);
        const bool speech = probability >= v.threshold;
        result.smoothed.append(probability);
        result.speech.append(speech);
        if (split) {
            start = confirmed = i;
            split = false;
        }
        if (phase == Quiet) {
            if (speech) {
                phase = PossibleSpeech;
                count = 1;
            }
        } else if (phase == PossibleSpeech) {
            if (!speech) {
                phase = Quiet;
                count = 0;
            } else if (++count >= v.minimum) {
                phase = Speech;
                quiet = 0;
                confirmed = i;
                start = std::max(i - count + 1 - std::max(v.padding, v.window), lastEnd + 1);
            }
        } else {
            ++count;
            if (speech) {
                phase = Speech;
                quiet = 0;
                if (count >= v.maximum) {
                    finish(i);
                    split = true;
                }
            } else if (phase == Speech) {
                phase = PossibleSilence;
                quiet = 1;
            } else if (++quiet >= v.silence) {
                phase = Quiet;
                finish(i);
            }
        }
    }
    if (start >= 0)
        finish(input.size());
    return result;
}
} // namespace aha
