#include <iostream>
#include <memory>
#include <string>
#include "include/BookSnapshotMapper.hpp"
#include "include/MarketDataGateway.hpp"
#include "include/MarketSimulationService.hpp"
#include "include/PluginRegistry.hpp"
#include "include/SelfTestService.hpp"
#include "include/SimplePlugin.hpp"

int main() {
    std::ios::sync_with_stdio(false);

    const bool runTests = true;
    if (runTests) {
        lob::SelfTestService::runAll();
    }

    std::cout << "\n=== LOBSTER MarketSimulationService (Service Layer) ===" << std::endl;
    // const std::string lobsterPath = "../AAPL_data/AAPL_message.csv";
    const std::string lobsterPath = "../MSFT_data/MSFT_message.csv";
    const std::string activePluginName = "simple";

    try {
        lob::PluginRegistry& registry = lob::PluginRegistry::instance();
        registry.registerPlugin("simple", []() {
            return std::unique_ptr<lob::IAnalyzerPlugin>(new lob::SimplePlugin());
        });

        lob::MarketDataGateway gateway(lobsterPath);
        lob::BookSnapshotMapper snapshotMapper;
        lob::MarketSimulationService simulationService(snapshotMapper, 100, 1);

        std::cout << "Reading from: " << gateway.filePath() << std::endl;
        auto snapshots = simulationService.runSimulation(gateway, 10, 10);

        auto analyzer = registry.create(activePluginName);
        auto analysisResult = simulationService.runAnalysis(snapshots, *analyzer);

        std::cout << "\n=== Analyzer Plugin Result ===" << std::endl;
        std::cout << analysisResult << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "Simulation error: " << e.what() << std::endl;
    }

    return 0;
}
