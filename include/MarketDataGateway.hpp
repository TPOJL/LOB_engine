#pragma once

#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include "IMarketDataGateway.hpp"

namespace lob {

/**
 * @brief Gateway (Martin Fowler) encapsulating external LOBSTER file access and translation.
 * Translates raw CSV rows (including re-indexing Type 4 executions into incoming BUY/SELL orders)
 * into clean DomainEvent objects completely isolated from the matching engine.
 */
class MarketDataGateway : public IMarketDataGateway {
private:
    std::string m_filePath;
    std::ifstream m_stream;
    std::string m_lineBuffer;
    uint64_t m_syntheticOrderId = 1ULL << 62;

    static const char* skipSpaces(const char* p) noexcept {
        while (*p == ' ' || *p == '\t') ++p;
        return p;
    }

    static EventType mapLobsterEventType(int rawType, int direction) noexcept {
        if (direction != 1 && direction != -1) return EventType::NONE;

        switch (rawType) {
            case 1:
                // Passive limit order submission: 1 = BUY, -1 = SELL
                return (direction == 1) ? EventType::BUY : EventType::SELL;
            case 4:
                // Re-index spread-crossing execution back into the incoming aggressive order:
                // hitting a resting SELL (-1) means an incoming BUY arrived;
                // hitting a resting BUY (1) means an incoming SELL arrived.
                return (direction == -1) ? EventType::BUY : EventType::SELL;
            case 2:
                return EventType::MODIFY;
            case 3:
                return EventType::CANCEL;
            default:
                return EventType::NONE;
        }
    }

public:
    explicit MarketDataGateway(std::string filePath) : m_filePath(std::move(filePath)), m_stream(m_filePath) {
        if (!m_stream.is_open()) {
            throw std::runtime_error("Failed to open market data file: " + m_filePath);
        }
        m_lineBuffer.reserve(128);
    }

    [[nodiscard]] const std::string& filePath() const noexcept { return m_filePath; }

    /**
     * @brief Parses and validates a single LOBSTER CSV message line into a DomainEvent.
     * Rejects negative unsigned wrap-arounds, numeric overflows, invalid directions, and trailing garbage.
     */
    [[nodiscard]] static DomainEvent parseCsvLine(const std::string& line, uint64_t& syntheticOrderId) {
        if (line.empty()) return DomainEvent::nullEvent();

        const char* ptr = line.c_str();
        char* end = nullptr;

        errno = 0;
        double timeSeconds = std::strtod(ptr, &end);
        if (ptr == end || *end != ',' || errno == ERANGE || !std::isfinite(timeSeconds) || timeSeconds < 0.0 || timeSeconds > 1e9) {
            return DomainEvent::nullEvent();
        }

        ptr = end + 1;
        errno = 0;
        long rawTypeLong = std::strtol(ptr, &end, 10);
        if (ptr == end || *end != ',' || errno == ERANGE || rawTypeLong < 0 || rawTypeLong > 100) {
            return DomainEvent::nullEvent();
        }
        int rawType = static_cast<int>(rawTypeLong);

        ptr = skipSpaces(end + 1);
        if (*ptr == '-') return DomainEvent::nullEvent();
        errno = 0;
        uint64_t orderId = std::strtoull(ptr, &end, 10);
        if (ptr == end || *end != ',' || errno == ERANGE) return DomainEvent::nullEvent();

        ptr = skipSpaces(end + 1);
        if (*ptr == '-') return DomainEvent::nullEvent();
        errno = 0;
        unsigned long rawVolume = std::strtoul(ptr, &end, 10);
        if (ptr == end || *end != ',' || errno == ERANGE || rawVolume > std::numeric_limits<uint32_t>::max()) {
            return DomainEvent::nullEvent();
        }
        auto volume = static_cast<uint32_t>(rawVolume);

        ptr = end + 1;
        errno = 0;
        int64_t rawPrice = std::strtoll(ptr, &end, 10);
        if (ptr == end || *end != ',' || errno == ERANGE) return DomainEvent::nullEvent();

        ptr = end + 1;
        errno = 0;
        long dirLong = std::strtol(ptr, &end, 10);
        if (ptr == end || errno == ERANGE) return DomainEvent::nullEvent();
        while (*end == ' ' || *end == '\t' || *end == '\r') ++end;
        if (*end != '\0') return DomainEvent::nullEvent();
        if (dirLong != 1 && dirLong != -1) return DomainEvent::nullEvent();
        int direction = static_cast<int>(dirLong);

        EventType mappedType = mapLobsterEventType(rawType, direction);
        if (mappedType == EventType::NONE) return DomainEvent::nullEvent();

        if (rawPrice < 0) return DomainEvent::nullEvent();
        if ((mappedType == EventType::BUY || mappedType == EventType::SELL) && (volume == 0 || rawPrice == 0)) {
            return DomainEvent::nullEvent();
        }

        auto nanos = std::chrono::nanoseconds(static_cast<int64_t>(std::llround(timeSeconds * 1e9)));

        return DomainEvent{
            TimePoint(std::chrono::duration_cast<TimePoint::duration>(nanos)),
            (rawType == 4) ? (++syntheticOrderId) : orderId,
            Money(rawPrice / 100, "USD"),
            volume,
            mappedType
        };
    }

    [[nodiscard]] DomainEvent readNextEvent() override {
        while (std::getline(m_stream, m_lineBuffer)) {
            DomainEvent event = parseCsvLine(m_lineBuffer, m_syntheticOrderId);
            if (!event.isNull()) return event;
        }
        return DomainEvent::endOfStream();
    }
};

} // namespace lob
