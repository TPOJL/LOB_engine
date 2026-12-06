#pragma once

#include <cmath>
#include <cstddef>
#include <vector>
#include "AnalyzerPluginBase.hpp"

namespace lob {

/**
 * @brief Concrete Plugin (Martin Fowler) computing summary microstructure statistics
 * and Pearson correlation between top-of-book imbalanceX and futureReturnY.
 */
class SimplePlugin : public AnalyzerPluginBase {
protected:
    [[nodiscard]] AnalysisResultDTO computeMetrics(const std::vector<BookSnapshotDTO>& snapshots) const override {
        AnalysisResultDTO res;

        size_t finiteCount = 0;
        double sumMid = 0.0;
        double sumX = 0.0;
        double sumY = 0.0;

        for (const auto& s : snapshots) {
            if (!std::isfinite(s.midPrice) || !std::isfinite(s.imbalanceX) || !std::isfinite(s.futureReturnY)) {
                continue;
            }
            sumMid += s.midPrice;
            sumX += s.imbalanceX;
            sumY += s.futureReturnY;
            ++finiteCount;
        }

        if (finiteCount < 2) {
            res.sampleCount = finiteCount;
            res.valid = false;
            return res;
        }

        res.sampleCount = finiteCount;
        double n = static_cast<double>(finiteCount);
        res.meanMidPrice = sumMid / n;
        res.meanImbalanceX = sumX / n;
        res.meanFutureReturnY = sumY / n;

        double covXY = 0.0;
        double varX = 0.0;
        double varY = 0.0;

        for (const auto& s : snapshots) {
            if (!std::isfinite(s.midPrice) || !std::isfinite(s.imbalanceX) || !std::isfinite(s.futureReturnY)) {
                continue;
            }
            double dx = s.imbalanceX - res.meanImbalanceX;
            double dy = s.futureReturnY - res.meanFutureReturnY;
            covXY += dx * dy;
            varX += dx * dx;
            varY += dy * dy;
        }

        if (varX > 0.0 && varY > 0.0) {
            double denom = std::sqrt(varX * varY);
            if (denom > 0.0 && std::isfinite(denom)) {
                double corr = covXY / denom;
                if (corr > 1.0) corr = 1.0;
                if (corr < -1.0) corr = -1.0;
                res.pearsonCorrelation = corr;
            }
        }

        res.valid = true;
        return res;
    }

public:
    SimplePlugin() : AnalyzerPluginBase("simple", 2) {}
};

} // namespace lob
