#pragma once

#include <cstddef>
#include <string>
#include <utility>
#include <vector>
#include "IAnalyzerPlugin.hpp"

namespace lob {

/**
 * @brief Layer Supertype (Martin Fowler) providing shared metadata and sample-size validation
 * for all concrete analyzer plugins.
 */
class AnalyzerPluginBase : public IAnalyzerPlugin {
private:
    std::string m_name;
    size_t m_minSamples;

protected:
    explicit AnalyzerPluginBase(std::string pluginName, size_t minSamples = 2) : m_name(std::move(pluginName)), m_minSamples(minSamples) {}

    [[nodiscard]] virtual AnalysisResultDTO computeMetrics(const std::vector<BookSnapshotDTO>& snapshots) const = 0;

public:
    [[nodiscard]] const char* name() const noexcept override { return m_name.c_str(); }

    [[nodiscard]] AnalysisResultDTO analyze(const std::vector<BookSnapshotDTO>& snapshots) const override final {
        AnalysisResultDTO result;
        result.pluginName = m_name;
        result.sampleCount = snapshots.size();

        if (snapshots.size() < m_minSamples) {
            result.valid = false;
            return result;
        }

        result = computeMetrics(snapshots);
        result.pluginName = m_name;
        if (result.sampleCount == 0) {
            result.sampleCount = snapshots.size();
        }
        return result;
    }
};

} // namespace lob
