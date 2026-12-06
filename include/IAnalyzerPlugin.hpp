#pragma once

#include <vector>
#include "AnalysisResultDTO.hpp"
#include "BookSnapshotDTO.hpp"

namespace lob {

/**
 * @brief Separated Interface & Plugin contract (Martin Fowler) for analytical modules.
 * Completely decoupled from LimitOrderBook and concrete plugin implementations.
 */
class IAnalyzerPlugin {
public:
    virtual ~IAnalyzerPlugin() = default;

    [[nodiscard]] virtual const char* name() const noexcept = 0;
    [[nodiscard]] virtual AnalysisResultDTO analyze(const std::vector<BookSnapshotDTO>& snapshots) const = 0;
};

} // namespace lob
