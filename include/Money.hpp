#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <ostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace lob {

/**
 * @brief Exception thrown when attempting operations between mismatched currencies.
 */
class CurrencyMismatchException : public std::invalid_argument {
public:
    CurrencyMismatchException(const std::string& curr1, const std::string& curr2)
        : std::invalid_argument("Currency mismatch: cannot operate on " + curr1 + " and " + curr2) {}
};

/**
 * @brief Money Value Object implementation based on Martin Fowler's pattern.
 * Stores fixed-point integer cents and a compact 8-byte currency buffer (16 bytes total,
 * trivially copyable, zero heap allocations, with signed 64-bit overflow guards).
 */
class Money {
private:
    int64_t m_amount = 0;
    char m_currency[8] = {};

    void setCurrency(const char* curr) noexcept {
        std::memset(m_currency, 0, sizeof(m_currency));
        if (!curr) return;
        for (size_t i = 0; i < sizeof(m_currency) - 1 && curr[i] != '\0'; ++i) {
            m_currency[i] = curr[i];
        }
    }

    bool sameCurrency(const Money& other) const noexcept {
        return std::memcmp(m_currency, other.m_currency, sizeof(m_currency)) == 0;
    }

    void checkCurrency(const Money& other) const {
        if (!sameCurrency(other)) {
            throw CurrencyMismatchException(m_currency, other.m_currency);
        }
    }

    static int64_t roundToInt64(double value) {
        if (!std::isfinite(value)) {
            throw std::invalid_argument("Money floating-point input must be finite");
        }
        double rounded = std::round(value);
        const double minBound = -9223372036854775808.0; // exact -2^63
        const double maxBound = 9223372036854775808.0;  // exact +2^63 (exclusive)
        if (rounded < minBound || rounded >= maxBound) {
            throw std::overflow_error("Money floating-point conversion overflow");
        }
        return static_cast<int64_t>(rounded);
    }

public:
    Money() noexcept : m_amount(0) { setCurrency("PLN"); }

    Money(int64_t amount, const char* currency) noexcept : m_amount(amount) {
        setCurrency(currency);
    }

    Money(int64_t amount, const std::string& currency) noexcept : Money(amount, currency.c_str()) {}

    [[nodiscard]] static Money fromDecimal(double amountMajor, const char* currency = "PLN") {
        if (!std::isfinite(amountMajor)) {
            throw std::invalid_argument("Money::fromDecimal amount must be finite");
        }
        return Money(roundToInt64(amountMajor * 100.0), currency);
    }

    [[nodiscard]] static Money fromDecimal(double amountMajor, const std::string& currency) {
        return fromDecimal(amountMajor, currency.c_str());
    }

    [[nodiscard]] int64_t amount() const noexcept { return m_amount; }
    [[nodiscard]] const char* currency() const noexcept { return m_currency; }

    [[nodiscard]] Money add(const Money& other) const {
        checkCurrency(other);
        if ((other.m_amount > 0 && m_amount > std::numeric_limits<int64_t>::max() - other.m_amount) ||
            (other.m_amount < 0 && m_amount < std::numeric_limits<int64_t>::min() - other.m_amount)) {
            throw std::overflow_error("Money::add signed 64-bit overflow");
        }
        return Money(m_amount + other.m_amount, m_currency);
    }

    [[nodiscard]] Money subtract(const Money& other) const {
        checkCurrency(other);
        if ((other.m_amount < 0 && m_amount > std::numeric_limits<int64_t>::max() + other.m_amount) ||
            (other.m_amount > 0 && m_amount < std::numeric_limits<int64_t>::min() + other.m_amount)) {
            throw std::overflow_error("Money::subtract signed 64-bit overflow");
        }
        return Money(m_amount - other.m_amount, m_currency);
    }

    [[nodiscard]] Money multiply(double factor) const {
        if (!std::isfinite(factor)) {
            throw std::invalid_argument("Money::multiply factor must be finite");
        }
        return Money(roundToInt64(static_cast<double>(m_amount) * factor), m_currency);
    }

    [[nodiscard]] std::vector<Money> allocate(const std::vector<int>& ratios) const {
        if (ratios.empty()) {
            throw std::invalid_argument("Ratios vector cannot be empty");
        }

        int64_t totalRatio = 0;
        for (int r : ratios) {
            if (r < 0) {
                throw std::invalid_argument("Ratio cannot be negative");
            }
            totalRatio += r;
        }

        if (totalRatio == 0) {
            throw std::invalid_argument("Sum of ratios must be greater than zero");
        }

        int64_t q = m_amount / totalRatio;
        int64_t rem = m_amount % totalRatio;
        int64_t remainder = m_amount;

        std::vector<Money> results;
        results.reserve(ratios.size());

        for (int r : ratios) {
            if (r > 0 && rem != 0) {
                int64_t maxRem = std::numeric_limits<int64_t>::max() / r;
                if (rem > maxRem || rem < -maxRem) {
                    throw std::overflow_error("Money::allocate intermediate ratio overflow");
                }
            }
            int64_t share = q * r + (rem * r) / totalRatio;
            results.emplace_back(share, m_currency);
            remainder -= share;
        }

        int64_t step = (remainder >= 0) ? 1 : -1;
        for (size_t i = 0; remainder != 0 && i < results.size(); ++i) {
            results[i].m_amount += step;
            remainder -= step;
        }

        return results;
    }

    [[nodiscard]] int compareTo(const Money& other) const {
        checkCurrency(other);
        if (m_amount < other.m_amount) return -1;
        if (m_amount > other.m_amount) return 1;
        return 0;
    }

    [[nodiscard]] bool greaterThan(const Money& other) const { return compareTo(other) > 0; }

    bool operator==(const Money& other) const noexcept {
        return m_amount == other.m_amount && sameCurrency(other);
    }

    bool operator!=(const Money& other) const noexcept { return !(*this == other); }
    bool operator<(const Money& other) const { return compareTo(other) < 0; }
    bool operator<=(const Money& other) const { return compareTo(other) <= 0; }
    bool operator>(const Money& other) const { return compareTo(other) > 0; }
    bool operator>=(const Money& other) const { return compareTo(other) >= 0; }

    friend std::ostream& operator<<(std::ostream& os, const Money& m) {
        uint64_t absAmount = (m.m_amount < 0)
            ? (static_cast<uint64_t>(-(m.m_amount + 1)) + 1ULL)
            : static_cast<uint64_t>(m.m_amount);
        uint64_t major = absAmount / 100ULL;
        uint64_t cents = absAmount % 100ULL;

        if (m.m_amount < 0) os << '-';
        os << major << '.' << (cents < 10ULL ? "0" : "") << cents << " " << m.m_currency;
        return os;
    }
};

} // namespace lob
