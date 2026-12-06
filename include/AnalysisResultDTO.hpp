#pragma once

#include <cstddef>
#include <iomanip>
#include <ostream>
#include <string>

namespace lob {

/**
 * @brief Data Transfer Object (Martin Fowler) carrying statistical metrics produced by an analyzer plugin.
 */
struct AnalysisResultDTO {
    std::string pluginName;
    size_t sampleCount = 0;
    double meanMidPrice = 0.0;
    double meanImbalanceX = 0.0;
    double meanFutureReturnY = 0.0;
    double pearsonCorrelation = 0.0;
    bool valid = false;

    friend std::ostream& operator<<(std::ostream& os, const AnalysisResultDTO& res) {
        std::ios::fmtflags savedFlags = os.flags();
        std::streamsize savedPrecision = os.precision();

        os << std::fixed << std::setprecision(6)
           << "[Plugin=" << res.pluginName
           << " | valid=" << (res.valid ? "true" : "false")
           << " | samples=" << res.sampleCount
           << " | meanMidPrice=" << std::setprecision(4) << res.meanMidPrice
           << " | meanImbalanceX=" << res.meanImbalanceX
           << " | meanFutureReturnY=" << std::setprecision(6) << res.meanFutureReturnY
           << " | corr(X,Y)=" << std::setprecision(4) << res.pearsonCorrelation << "]";

        os.flags(savedFlags);
        os.precision(savedPrecision);
        return os;
    }
};

} // namespace lob
