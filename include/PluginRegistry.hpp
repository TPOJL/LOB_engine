#pragma once

#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include "IAnalyzerPlugin.hpp"

namespace lob {

/**
 * @brief Registry & Plugin Factory (Martin Fowler) enabling runtime lookup and instantiation
 * of IAnalyzerPlugin implementations by configuration name without coupling callers to concrete classes.
 */
class PluginRegistry {
public:
    using Factory = std::function<std::unique_ptr<IAnalyzerPlugin>()>;

private:
    std::unordered_map<std::string, Factory> m_factories;

public:
    PluginRegistry() = default;

    static PluginRegistry& instance() {
        static PluginRegistry globalRegistry;
        return globalRegistry;
    }

    void registerPlugin(const std::string& pluginName, Factory factory) {
        if (pluginName.empty()) {
            throw std::invalid_argument("Plugin name cannot be empty");
        }
        if (!factory) {
            throw std::invalid_argument("Plugin factory cannot be null");
        }
        m_factories[pluginName] = std::move(factory);
    }

    [[nodiscard]] bool hasPlugin(const std::string& pluginName) const {
        return m_factories.find(pluginName) != m_factories.end();
    }

    [[nodiscard]] std::unique_ptr<IAnalyzerPlugin> create(const std::string& pluginName) const {
        auto it = m_factories.find(pluginName);
        if (it == m_factories.end()) {
            throw std::out_of_range("Unknown analyzer plugin: " + pluginName);
        }
        return it->second();
    }

    void clear() noexcept { m_factories.clear(); }
};

} // namespace lob
