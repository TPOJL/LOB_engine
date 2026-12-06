#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include "BookSnapshotMapper.hpp"
#include "IMarketDataGateway.hpp"
#include "MarketDataGateway.hpp"
#include "MarketSimulationService.hpp"
#include "Money.hpp"
#include "PluginRegistry.hpp"
#include "SimplePlugin.hpp"

namespace lob {

/**
 * @brief Diagnostic Service Layer encapsulating comprehensive self-tests for all engine components.
 * Uses always-active require() checks (safe under -O3 -DNDEBUG) and in-memory stubs/parsers.
 */
class SelfTestService {
private:
    static void require(bool condition, const char* message) {
        if (!condition) {
            throw std::runtime_error(std::string("SelfTest failed: ") + message);
        }
    }

    static bool approxEqual(double a, double b, double eps = 1e-9) noexcept {
        return std::abs(a - b) < eps;
    }

    /**
     * @brief Verifies core structural invariants of the order book after state transitions.
     */
    static void verifyBookInvariants(const LimitOrderBook& book) {
        size_t countedOrders = 0;

        for (const auto& entry : book.bids()) {
            const Money& levelPrice = entry.first;
            const LimitOrderBook::PriceLevel& level = entry.second;
            require(!level.orders.empty(), "Invariant violation: empty bid price level");

            uint64_t sumVol = 0;
            for (const auto& order : level.orders) {
                require(order.type == EventType::BUY, "Invariant violation: non-BUY order in bid book");
                require(order.volume > 0, "Invariant violation: zero-volume resting bid order");
                require(order.price == levelPrice, "Invariant violation: bid order price mismatches level key");
                sumVol += order.volume;
                ++countedOrders;
            }
            require(level.totalVolume == sumVol, "Invariant violation: bid totalVolume drift");
        }

        for (const auto& entry : book.asks()) {
            const Money& levelPrice = entry.first;
            const LimitOrderBook::PriceLevel& level = entry.second;
            require(!level.orders.empty(), "Invariant violation: empty ask price level");

            uint64_t sumVol = 0;
            for (const auto& order : level.orders) {
                require(order.type == EventType::SELL, "Invariant violation: non-SELL order in ask book");
                require(order.volume > 0, "Invariant violation: zero-volume resting ask order");
                require(order.price == levelPrice, "Invariant violation: ask order price mismatches level key");
                sumVol += order.volume;
                ++countedOrders;
            }
            require(level.totalVolume == sumVol, "Invariant violation: ask totalVolume drift");
        }

        if (book.hasBothSides()) {
            require(
                book.asks().begin()->first.greaterThan(book.bids().begin()->first),
                "Invariant violation: crossed order book (bestBid >= bestAsk)"
            );
        }

        require(book.activeOrdersCount() == countedOrders, "Invariant violation: m_orderIndex count mismatch");
    }

    static void runMoneyTests() {
        std::cout << "=== 1. Money Value Object Tests ===" << std::endl;

        Money defaultMoney;
        require(defaultMoney.amount() == 0 && std::strcmp(defaultMoney.currency(), "PLN") == 0, "Default Money failed");

        Money nullCurr(10, static_cast<const char*>(nullptr));
        require(std::strcmp(nullCurr.currency(), "") == 0, "Null currency guard failed");

        Money longCurr(10, "LONG_CURRENCY_CODE");
        require(std::strcmp(longCurr.currency(), "LONG_CU") == 0, "Currency truncation guard failed");

        Money m1 = Money::fromDecimal(10.50, "PLN");
        Money m2 = Money::fromDecimal(2.25, std::string("PLN"));
        Money zero(0, "PLN");

        require(m1.add(m2) == Money::fromDecimal(12.75, "PLN"), "Money::add failed");
        require(m1.add(zero) == m1, "Money::add with zero failed");
        require(m1.subtract(m2) == Money::fromDecimal(8.25, "PLN"), "Money::subtract failed");
        require(m2.subtract(m1) == Money::fromDecimal(-8.25, "PLN"), "Money negative subtract failed");
        require(m1.multiply(1.5) == Money::fromDecimal(15.75, "PLN"), "Money::multiply failed");
        require(Money(100, "USD").multiply(0.335) == Money(34, "USD"), "Money::multiply rounding failed");
        require(m1.greaterThan(m2) && !m2.greaterThan(m1), "Money::greaterThan failed");
        require(m1.compareTo(m2) == 1 && m2.compareTo(m1) == -1 && m1.compareTo(m1) == 0, "Money::compareTo failed");
        require(m2 < m1 && m2 <= m1 && m1 <= m1 && m1 > m2 && m1 >= m2 && m1 >= m1 && m1 != m2, "Money comparison operators failed");

        // INT64_MIN formatting without std::abs UB
        Money minIntMoney(std::numeric_limits<int64_t>::min(), "USD");
        std::ostringstream oss;
        oss << minIntMoney;
        require(oss.str() == "-92233720368547758.08 USD", "INT64_MIN operator<< formatting failed");

        // Exact allocation: positive, uneven 3-way, negative, zero-weight, large notional, and INT64_MIN
        auto parts2 = Money(5, "PLN").allocate({7, 3});
        require(parts2.size() == 2 && parts2[0] == Money(4, "PLN") && parts2[1] == Money(1, "PLN"), "allocate({7,3}) failed");

        auto parts3 = Money(100, "USD").allocate({1, 1, 1});
        require(parts3[0] == Money(34, "USD") && parts3[1] == Money(33, "USD") && parts3[2] == Money(33, "USD"), "allocate({1,1,1}) failed");

        auto negParts = Money(-100, "USD").allocate({1, 1, 1});
        require(negParts[0] == Money(-34, "USD") && negParts[1] == Money(-33, "USD") && negParts[2] == Money(-33, "USD"), "Negative allocate failed");

        auto zeroWeight = Money(50, "USD").allocate({0, 5, 0});
        require(zeroWeight[0] == Money(0, "USD") && zeroWeight[1] == Money(50, "USD") && zeroWeight[2] == Money(0, "USD"), "Zero-weight allocate failed");

        // Large notional * large ratio (would overflow naive m_amount * r)
        Money largeNotional(10000000000000000LL, "USD"); // $100T in cents (10^16)
        auto largeParts = largeNotional.allocate({700000, 300000});
        require(largeParts[0] == Money(7000000000000000LL, "USD") && largeParts[1] == Money(3000000000000000LL, "USD"), "Large notional allocate overflowed");

        auto minParts = minIntMoney.allocate({1, 1, 1});
        require(minParts[0].add(minParts[1]).add(minParts[2]) == minIntMoney, "INT64_MIN allocate sum preservation failed");

        // Exception guards: currency mismatch, invalid arguments, NaN/Inf, and 64-bit overflows
        Money usd(100, "USD");
        auto expectMismatch = [](const std::function<void()>& fn, const char* msg) {
            bool caught = false;
            try { fn(); } catch (const CurrencyMismatchException&) { caught = true; }
            require(caught, msg);
        };
        expectMismatch([&]() { (void)m1.add(usd); }, "add currency mismatch not thrown");
        expectMismatch([&]() { (void)m1.subtract(usd); }, "subtract currency mismatch not thrown");
        expectMismatch([&]() { (void)m1.compareTo(usd); }, "compareTo currency mismatch not thrown");
        expectMismatch([&]() { (void)m1.greaterThan(usd); }, "greaterThan currency mismatch not thrown");
        expectMismatch([&]() { (void)(m1 < usd); }, "operator< currency mismatch not thrown");

        auto expectInvalidArg = [](const std::function<void()>& fn, const char* msg) {
            bool caught = false;
            try { fn(); } catch (const std::invalid_argument&) { caught = true; }
            require(caught, msg);
        };
        expectInvalidArg([&]() { (void)m1.allocate({}); }, "Empty ratios should throw");
        expectInvalidArg([&]() { (void)m1.allocate({5, -1}); }, "Negative ratio should throw");
        expectInvalidArg([&]() { (void)m1.allocate({0, 0}); }, "All-zero ratios should throw");
        expectInvalidArg([&]() { (void)Money::fromDecimal(std::numeric_limits<double>::quiet_NaN(), "USD"); }, "NaN fromDecimal should throw");
        expectInvalidArg([&]() { (void)Money::fromDecimal(std::numeric_limits<double>::infinity(), "USD"); }, "Inf fromDecimal should throw");
        expectInvalidArg([&]() { (void)m1.multiply(std::numeric_limits<double>::quiet_NaN()); }, "NaN multiply should throw");

        auto expectOverflow = [](const std::function<void()>& fn, const char* msg) {
            bool caught = false;
            try { fn(); } catch (const std::overflow_error&) { caught = true; }
            require(caught, msg);
        };
        Money maxMoney(std::numeric_limits<int64_t>::max(), "USD");
        Money minMoney(std::numeric_limits<int64_t>::min(), "USD");
        expectOverflow([&]() { (void)maxMoney.add(Money(1, "USD")); }, "INT64_MAX + 1 should throw overflow_error");
        expectOverflow([&]() { (void)minMoney.add(Money(-1, "USD")); }, "INT64_MIN + (-1) should throw overflow_error");
        expectOverflow([&]() { (void)minMoney.subtract(Money(1, "USD")); }, "INT64_MIN - 1 should throw overflow_error");
        expectOverflow([&]() { (void)maxMoney.subtract(Money(-1, "USD")); }, "INT64_MAX - (-1) should throw overflow_error");
        expectOverflow([&]() { (void)Money::fromDecimal(1e30, "USD"); }, "1e30 fromDecimal should throw overflow_error");
        expectOverflow([&]() { (void)Money(1000000, "USD").multiply(1e20); }, "Huge multiply should throw overflow_error");

        std::cout << "Money arithmetic, exact allocation, overflow & NaN/INT64_MIN guards: PASSED" << std::endl;
    }

    static void runDomainEventAndGatewayTests() {
        std::cout << "\n=== 2. DomainEvent & MarketDataGateway Tests ===" << std::endl;

        DomainEvent nullEv = DomainEvent::nullEvent();
        DomainEvent eofEv = DomainEvent::endOfStream();
        require(nullEv.isNull() && !nullEv.isEndOfStream(), "DomainEvent::nullEvent failed");
        require(eofEv.isEndOfStream() && !eofEv.isNull(), "DomainEvent::endOfStream failed");
        require(std::strcmp(eventTypeToString(EventType::BUY), "BUY") == 0, "eventTypeToString(BUY) failed");
        require(std::strcmp(eventTypeToString(EventType::END_OF_STREAM), "END_OF_STREAM") == 0, "eventTypeToString(EOS) failed");

        bool caughtFileErr = false;
        try {
            MarketDataGateway missing("non_existent_lobster_file_99999.csv");
            (void)missing;
        } catch (const std::runtime_error&) {
            caughtFileErr = true;
        }
        require(caughtFileErr, "MarketDataGateway should throw on missing file");

        // Valid LOBSTER CSV parsing, Windows CRLF support & Type 4 re-indexing
        uint64_t synthId = 1000;
        DomainEvent buyEv = MarketDataGateway::parseCsvLine("34200.004241,1,16113575,18,5853300,1", synthId);
        require(buyEv.type == EventType::BUY && buyEv.orderId == 16113575 && buyEv.volume == 18 && buyEv.price == Money(58533, "USD"), "CSV Type 1 BUY failed");

        DomainEvent crlfEv = MarketDataGateway::parseCsvLine("34200.004241,1,16113576,20,5853400,1\r", synthId);
        require(crlfEv.type == EventType::BUY && crlfEv.orderId == 16113576 && crlfEv.volume == 20, "CSV Windows CRLF line ending failed");

        DomainEvent sellEv = MarketDataGateway::parseCsvLine("34200.025551,1,16120456,25,5859100,-1", synthId);
        require(sellEv.type == EventType::SELL && sellEv.orderId == 16120456 && sellEv.volume == 25 && sellEv.price == Money(58591, "USD"), "CSV Type 1 SELL failed");

        DomainEvent modEv = MarketDataGateway::parseCsvLine("34200.100000,2,16113575,5,5853300,1", synthId);
        require(modEv.type == EventType::MODIFY && modEv.orderId == 16113575 && modEv.volume == 5, "CSV Type 2 MODIFY failed");

        DomainEvent cancelEv = MarketDataGateway::parseCsvLine("34200.201743,3,16120456,25,5859100,-1", synthId);
        require(cancelEv.type == EventType::CANCEL && cancelEv.orderId == 16120456, "CSV Type 3 CANCEL failed");

        DomainEvent aggrBuy = MarketDataGateway::parseCsvLine("34200.275016,4,5740544,40,5857400,-1", synthId);
        require(aggrBuy.type == EventType::BUY && aggrBuy.orderId == 1001 && aggrBuy.volume == 40 && aggrBuy.price == Money(58574, "USD"), "CSV Type 4 aggressive BUY failed");

        DomainEvent aggrSell = MarketDataGateway::parseCsvLine("34200.275057,4,3647217,10,5857300,1", synthId);
        require(aggrSell.type == EventType::SELL && aggrSell.orderId == 1002 && aggrSell.volume == 10 && aggrSell.price == Money(58573, "USD"), "CSV Type 4 aggressive SELL failed");

        // Malformed / boundary / adversarial CSV rows
        require(MarketDataGateway::parseCsvLine("34200.300000,5,0,10,5857400,-1", synthId).isNull(), "CSV Type 5 hidden exec should be ignored");
        require(MarketDataGateway::parseCsvLine("34200.400000,7,0,0,0,0", synthId).isNull(), "CSV Type 7 halt should be ignored");
        require(MarketDataGateway::parseCsvLine("", synthId).isNull(), "Empty CSV line should be ignored");
        require(MarketDataGateway::parseCsvLine("bad,csv,row", synthId).isNull(), "Malformed CSV line should be ignored");
        require(MarketDataGateway::parseCsvLine("34200.0,1,123,-10,5850000,1", synthId).isNull(), "Negative volume must not wrap via strtoul");
        require(MarketDataGateway::parseCsvLine("34200.0,1,-5,10,5850000,1", synthId).isNull(), "Negative orderId must not wrap via strtoull");
        require(MarketDataGateway::parseCsvLine("34200.0,1,123,5000000000,5850000,1", synthId).isNull(), "Volume > UINT32_MAX must be rejected");
        require(MarketDataGateway::parseCsvLine("34200.0,1,123,10,5850000,0", synthId).isNull(), "Invalid direction=0 must be rejected");
        require(MarketDataGateway::parseCsvLine("34200.0,1,123,10,5850000,2", synthId).isNull(), "Invalid direction=2 must be rejected");
        require(MarketDataGateway::parseCsvLine("34200.0,1,123,10,5850000,1EXTRA", synthId).isNull(), "Trailing garbage after direction must be rejected");
        require(MarketDataGateway::parseCsvLine("-1.0,1,123,10,5850000,1", synthId).isNull(), "Negative timestamp must be rejected");
        require(MarketDataGateway::parseCsvLine("34200.0,1,123,10,-5850000,1", synthId).isNull(), "Negative price must be rejected");
        require(MarketDataGateway::parseCsvLine("34200.0,1,123,0,5850000,1", synthId).isNull(), "Zero-volume Type 1 order must be rejected");

        StubMarketDataGateway stub({buyEv, sellEv});
        require(stub.readNextEvent().orderId == 16113575, "Stub 1st event mismatch");
        require(stub.readNextEvent().orderId == 16120456, "Stub 2nd event mismatch");
        require(stub.readNextEvent().isEndOfStream(), "Stub EOS expected");
        require(stub.readNextEvent().isEndOfStream(), "Stub repeated EOS expected");

        std::cout << "DomainEvent Special Cases, CSV boundary validation & Type 4 re-indexing: PASSED" << std::endl;
    }

    static void runMatchingEngineTests() {
        std::cout << "\n=== 3. LimitOrderBook Matching Engine & Invariants Tests ===" << std::endl;
        TimePoint t0{};

        // 3.1 Strict FIFO time priority & fill callback contract (only full fills notified)
        {
            LimitOrderBook book;
            std::vector<uint64_t> filledIds;
            book.setOnOrderFilled([&](const DomainEvent& ev) { filledIds.push_back(ev.orderId); });

            book.applyEvent(DomainEvent{t0, 1, Money(10000, "USD"), 10, EventType::BUY});
            book.applyEvent(DomainEvent{t0, 2, Money(10000, "USD"), 20, EventType::BUY});
            book.applyEvent(DomainEvent{t0, 3, Money(10000, "USD"), 30, EventType::BUY});
            book.applyEvent(DomainEvent{t0, 4, Money(10000, "USD"), 25, EventType::SELL});
            verifyBookInvariants(book);

            require(filledIds.size() == 2 && filledIds[0] == 1 && filledIds[1] == 4, "Fill callback should fire ONLY for fully filled orders (#1, #4)");
            require(book.bids().size() == 1 && book.bids().begin()->second.totalVolume == 35, "Remaining bid volume should be 35");
            const auto& queue = book.bids().begin()->second.orders;
            require(queue.size() == 2, "Expected 2 resting orders after FIFO fill");
            require(queue.front().orderId == 2 && queue.front().volume == 5, "Order #2 must be front with volume 5");
            require(queue.back().orderId == 3 && queue.back().volume == 30, "Order #3 must be untouched with volume 30");
        }

        // 3.2 Multi-level BUY sweep + limit price protection
        {
            LimitOrderBook book;
            book.applyEvent(DomainEvent{t0, 1, Money(10100, "USD"), 10, EventType::SELL});
            book.applyEvent(DomainEvent{t0, 2, Money(10200, "USD"), 15, EventType::SELL});
            book.applyEvent(DomainEvent{t0, 3, Money(10500, "USD"), 20, EventType::SELL});
            book.applyEvent(DomainEvent{t0, 10, Money(10200, "USD"), 40, EventType::BUY});
            verifyBookInvariants(book);

            require(book.bids().size() == 1 && book.bids().begin()->first == Money(10200, "USD") && book.bids().begin()->second.totalVolume == 15, "BUY sweep remainder must rest at 102.00 (vol 15)");
            require(book.asks().size() == 1 && book.asks().begin()->first == Money(10500, "USD") && book.asks().begin()->second.totalVolume == 20, "BUY sweep must respect limit price and leave 105.00 untouched");
        }

        // 3.3 Multi-level SELL sweep + limit price protection
        {
            LimitOrderBook book;
            book.applyEvent(DomainEvent{t0, 1, Money(9900, "USD"), 10, EventType::BUY});
            book.applyEvent(DomainEvent{t0, 2, Money(9800, "USD"), 15, EventType::BUY});
            book.applyEvent(DomainEvent{t0, 3, Money(9500, "USD"), 20, EventType::BUY});
            book.applyEvent(DomainEvent{t0, 20, Money(9800, "USD"), 40, EventType::SELL});
            verifyBookInvariants(book);

            require(book.asks().size() == 1 && book.asks().begin()->first == Money(9800, "USD") && book.asks().begin()->second.totalVolume == 15, "SELL sweep remainder must rest at 98.00 (vol 15)");
            require(book.bids().size() == 1 && book.bids().begin()->first == Money(9500, "USD") && book.bids().begin()->second.totalVolume == 20, "SELL sweep must respect limit price and leave 95.00 untouched");
        }

        // 3.4 Exact full fill & duplicate orderId corner cases (passive, aggressive full-fill, opposite-side)
        {
            LimitOrderBook book;
            std::vector<uint64_t> filledIds;
            book.setOnOrderFilled([&](const DomainEvent& ev) { filledIds.push_back(ev.orderId); });

            book.applyEvent(DomainEvent{t0, 1, Money(10000, "USD"), 50, EventType::BUY});
            book.applyEvent(DomainEvent{t0, 2, Money(10000, "USD"), 50, EventType::SELL});
            verifyBookInvariants(book);
            require(book.bids().empty() && book.asks().empty() && book.activeOrdersCount() == 0, "Exact full fill should empty book");
            require(filledIds.size() == 2 && filledIds[0] == 1 && filledIds[1] == 2, "Both exact-fill orders must trigger callback");

            // Passive duplicate orderId replacement
            book.applyEvent(DomainEvent{t0, 10, Money(9900, "USD"), 20, EventType::BUY});
            book.applyEvent(DomainEvent{t0, 10, Money(9950, "USD"), 35, EventType::BUY});
            verifyBookInvariants(book);
            require(book.bids().size() == 1 && book.bids().begin()->first == Money(9950, "USD") && book.bids().begin()->second.totalVolume == 35, "Duplicate orderId should replace old order");

            // Aggressive duplicate orderId that completely fills must NOT leave old resting #10 behind
            book.applyEvent(DomainEvent{t0, 20, Money(10100, "USD"), 15, EventType::SELL});
            book.applyEvent(DomainEvent{t0, 10, Money(10100, "USD"), 15, EventType::BUY}); // reuses ID #10 and fully fills against #20
            verifyBookInvariants(book);
            require(book.bids().empty() && book.asks().empty() && book.activeOrdersCount() == 0, "Aggressive duplicate orderId left stale resting order");

            // Opposite-side duplicate orderId must replace old order rather than self-matching
            book.applyEvent(DomainEvent{t0, 30, Money(10000, "USD"), 25, EventType::SELL});
            book.applyEvent(DomainEvent{t0, 30, Money(10000, "USD"), 25, EventType::BUY});
            verifyBookInvariants(book);
            require(book.asks().empty() && book.bids().size() == 1 && book.bids().begin()->second.totalVolume == 25, "Opposite-side duplicate orderId self-matched instead of replacing");
        }

        // 3.5 MODIFY edge cases + strong exception safety on invalid price / wrong currency
        {
            LimitOrderBook book;
            book.applyEvent(DomainEvent{t0, 1, Money(10000, "USD"), 20, EventType::BUY});
            book.applyEvent(DomainEvent{t0, 2, Money(10000, "USD"), 30, EventType::BUY});
            book.applyEvent(DomainEvent{t0, 3, Money(10200, "USD"), 15, EventType::SELL});

            // Negative-price MODIFY must be ignored without deleting order #1
            book.applyEvent(DomainEvent{t0, 1, Money(-500, "USD"), 10, EventType::MODIFY});
            verifyBookInvariants(book);
            require(book.bids().begin()->second.totalVolume == 50, "Negative-price MODIFY corrupted resting order");

            // Wrong-currency MODIFY must throw CurrencyMismatchException WITHOUT deleting order #1
            bool caughtModCurr = false;
            try {
                book.applyEvent(DomainEvent{t0, 1, Money(10100, "PLN"), 10, EventType::MODIFY});
            } catch (const CurrencyMismatchException&) {
                caughtModCurr = true;
            }
            require(caughtModCurr, "Wrong-currency MODIFY should throw CurrencyMismatchException");
            verifyBookInvariants(book);
            require(book.activeOrdersCount() == 3 && book.bids().begin()->second.totalVolume == 50, "Wrong-currency MODIFY violated strong exception safety");

            // In-place partial reduction preserves FIFO order (#1 stays ahead of #2)
            book.applyEvent(DomainEvent{t0, 1, Money(10000, "USD"), 5, EventType::MODIFY});
            verifyBookInvariants(book);
            require(book.bids().begin()->second.orders.front().orderId == 1 && book.bids().begin()->second.orders.front().volume == 15, "In-place MODIFY must preserve FIFO front position");
            require(book.bids().begin()->second.totalVolume == 45, "In-place MODIFY must update totalVolume");

            // In-place modify reducing full remaining volume removes order
            book.applyEvent(DomainEvent{t0, 1, Money(10000, "USD"), 15, EventType::MODIFY});
            verifyBookInvariants(book);
            require(book.bids().begin()->second.orders.size() == 1 && book.bids().begin()->second.orders.front().orderId == 2, "Full volume reduction should remove order #1");

            // Price-change modify moves resting order to new price level
            book.applyEvent(DomainEvent{t0, 2, Money(10100, "USD"), 25, EventType::MODIFY});
            verifyBookInvariants(book);
            require(book.bids().size() == 1 && book.bids().begin()->first == Money(10100, "USD") && book.bids().begin()->second.totalVolume == 25, "Price-change MODIFY should move order to 101.00");

            // Crossing price-change modify triggers immediate matching against ASK #3 (15 @ 102.00)
            book.applyEvent(DomainEvent{t0, 2, Money(10200, "USD"), 20, EventType::MODIFY});
            verifyBookInvariants(book);
            require(book.asks().empty(), "Crossing MODIFY should completely fill ASK #3");
            require(book.bids().size() == 1 && book.bids().begin()->first == Money(10200, "USD") && book.bids().begin()->second.totalVolume == 5, "Crossing MODIFY remainder (5) should rest at 102.00");

            // Price-change modify with volume == 0 removes order cleanly
            book.applyEvent(DomainEvent{t0, 2, Money(10150, "USD"), 0, EventType::MODIFY});
            verifyBookInvariants(book);
            require(book.bids().empty() && book.activeOrdersCount() == 0, "Price-change MODIFY with volume 0 should remove order");

            // Modify unknown orderId is a safe no-op
            book.applyEvent(DomainEvent{t0, 999999, Money(10200, "USD"), 10, EventType::MODIFY});
            verifyBookInvariants(book);
        }

        // 3.6 CANCEL edge cases & 64-bit PriceLevel::totalVolume (> UINT32_MAX) check
        {
            LimitOrderBook book;
            book.applyEvent(DomainEvent{t0, 1, Money(10000, "USD"), 3000000000U, EventType::BUY});
            book.applyEvent(DomainEvent{t0, 2, Money(10000, "USD"), 3000000000U, EventType::BUY});
            book.applyEvent(DomainEvent{t0, 3, Money(10100, "USD"), 2000000000U, EventType::SELL});
            verifyBookInvariants(book);
            require(book.bids().begin()->second.totalVolume == 6000000000ULL, "64-bit PriceLevel::totalVolume overflowed 32 bits");

            BookSnapshotMapper mapper;
            BookSnapshotDTO hugeSnap = mapper.createSnapshot(book, t0);
            require(approxEqual(hugeSnap.imbalanceX, 0.5), "Snapshot imbalanceX failed on >UINT32_MAX aggregated volume");

            book.applyEvent(DomainEvent{t0, 1, Money(10000, "USD"), 3000000000U, EventType::CANCEL});
            book.applyEvent(DomainEvent{t0, 1, Money(10000, "USD"), 3000000000U, EventType::CANCEL}); // double cancel
            book.applyEvent(DomainEvent{t0, 99999, Money(10000, "USD"), 10, EventType::CANCEL}); // unknown
            verifyBookInvariants(book);
            require(book.bids().begin()->second.totalVolume == 3000000000ULL, "Cancel after >UINT32_MAX volume mismatch");

            book.applyEvent(DomainEvent{t0, 2, Money(10000, "USD"), 3000000000U, EventType::CANCEL});
            book.applyEvent(DomainEvent{t0, 3, Money(10100, "USD"), 2000000000U, EventType::CANCEL});
            verifyBookInvariants(book);
            require(book.bids().empty() && book.asks().empty() && book.activeOrdersCount() == 0, "Full CANCEL cleanup failed");
        }

        // 3.7 Invalid events, currency guard, deep Event Sourcing replay & self-aliasing replay()
        {
            LimitOrderBook book;
            book.applyEvent(DomainEvent::nullEvent());
            book.applyEvent(DomainEvent::endOfStream());
            book.applyEvent(DomainEvent{t0, 100, Money(-100, "USD"), 10, EventType::BUY});
            book.applyEvent(DomainEvent{t0, 101, Money(0, "USD"), 10, EventType::SELL});
            book.applyEvent(DomainEvent{t0, 102, Money(9900, "USD"), 0, EventType::BUY});
            verifyBookInvariants(book);
            require(book.bids().empty() && book.asks().empty() && book.activeOrdersCount() == 0, "Invalid events should not enter book");

            book.applyEvent(DomainEvent{t0, 1, Money(10000, "USD"), 20, EventType::BUY});
            book.applyEvent(DomainEvent{t0, 2, Money(10000, "USD"), 30, EventType::BUY});
            book.applyEvent(DomainEvent{t0, 3, Money(9950, "USD"),  40, EventType::BUY});
            book.applyEvent(DomainEvent{t0, 4, Money(10100, "USD"), 15, EventType::SELL});
            book.applyEvent(DomainEvent{t0, 5, Money(10200, "USD"), 25, EventType::SELL});
            book.applyEvent(DomainEvent{t0, 6, Money(10000, "USD"), 25, EventType::SELL});
            book.applyEvent(DomainEvent{t0, 3, Money(9950, "USD"),  10, EventType::MODIFY});
            verifyBookInvariants(book);

            size_t logSizeBefore = book.eventLog().size();
            bool caughtBookCurrency = false;
            try {
                book.applyEvent(DomainEvent{t0, 777, Money(10000, "PLN"), 10, EventType::BUY});
            } catch (const CurrencyMismatchException&) {
                caughtBookCurrency = true;
            }
            require(caughtBookCurrency && book.eventLog().size() == logSizeBefore, "Rejected currency event polluted eventLog");

            // Self-aliasing replay: book.replay(book.eventLog()) on the SAME instance
            size_t activeBeforeSelfReplay = book.activeOrdersCount();
            book.replay(book.eventLog());
            verifyBookInvariants(book);
            require(book.eventLog().size() == logSizeBefore && book.activeOrdersCount() == activeBeforeSelfReplay, "Self-aliasing book.replay(book.eventLog()) corrupted state");

            LimitOrderBook replayed;
            replayed.replay(book.eventLog());
            verifyBookInvariants(replayed);
            require(replayed.activeOrdersCount() == book.activeOrdersCount(), "Replay activeOrdersCount mismatch");
            require(replayed.bids().size() == book.bids().size() && replayed.asks().size() == book.asks().size(), "Replay level count mismatch");

            replayed.clear();
            require(replayed.eventLog().empty() && replayed.bids().empty() && replayed.asks().empty() && replayed.activeOrdersCount() == 0, "LimitOrderBook::clear() failed");
        }

        std::cout << "FIFO, Sweeps, 64-bit Volumes, Duplicate IDs, Exception Safety & Self-Replay: PASSED" << std::endl;
    }

    static void runSnapshotAndServiceTests() {
        std::cout << "\n=== 4. BookSnapshotMapper & MarketSimulationService Tests ===" << std::endl;
        TimePoint t0{};
        BookSnapshotMapper mapper;
        const ISnapshotMapper& snapshotInterface = mapper;

        LimitOrderBook book;
        BookSnapshotDTO emptySnap = snapshotInterface.createSnapshot(book, t0);
        require(approxEqual(emptySnap.midPrice, 0.0) && approxEqual(emptySnap.imbalanceX, 0.0), "Empty book snapshot must be zeroed");

        book.applyEvent(DomainEvent{t0, 1, Money(9920, "USD"), 20, EventType::BUY});
        BookSnapshotDTO bidOnlySnap = snapshotInterface.createSnapshot(book, t0);
        require(approxEqual(bidOnlySnap.midPrice, 0.0) && approxEqual(bidOnlySnap.imbalanceX, 0.0), "Bid-only snapshot must be zeroed");

        book.applyEvent(DomainEvent{t0, 2, Money(9920, "USD"), 10, EventType::BUY});
        book.applyEvent(DomainEvent{t0, 3, Money(9800, "USD"), 999, EventType::BUY});
        book.applyEvent(DomainEvent{t0, 4, Money(9980, "USD"), 10, EventType::SELL});
        book.applyEvent(DomainEvent{t0, 5, Money(10500, "USD"), 999, EventType::SELL});
        verifyBookInvariants(book);

        BookSnapshotDTO posSnap = snapshotInterface.createSnapshot(book, t0);
        require(approxEqual(posSnap.midPrice, 99.50) && approxEqual(posSnap.imbalanceX, 0.5), "Top-of-book snapshot mismatch");

        book.applyEvent(DomainEvent{t0, 6, Money(9980, "USD"), 20, EventType::SELL});
        require(approxEqual(snapshotInterface.createSnapshot(book, t0).imbalanceX, 0.0), "Balanced imbalanceX must be 0.0");

        book.applyEvent(DomainEvent{t0, 7, Money(9980, "USD"), 60, EventType::SELL});
        require(approxEqual(snapshotInterface.createSnapshot(book, t0).imbalanceX, -0.5), "Negative imbalanceX must be -0.5");

        std::vector<BookSnapshotDTO> baseSeries = {
            BookSnapshotDTO{t0, 100.0, 0.1, 0.0},
            BookSnapshotDTO{t0, 100.5, 0.2, 0.0},
            BookSnapshotDTO{t0, 101.5, 0.3, 0.0},
            BookSnapshotDTO{t0, 101.0, 0.4, 0.0}
        };

        auto h1 = baseSeries;
        snapshotInterface.populateFutureReturns(h1, 1);
        require(h1.size() == 3 && approxEqual(h1[0].futureReturnY, 0.5) && approxEqual(h1[1].futureReturnY, 1.0) && approxEqual(h1[2].futureReturnY, -0.5), "horizon=1 mismatch");

        auto h2 = baseSeries;
        snapshotInterface.populateFutureReturns(h2, 2);
        require(h2.size() == 2 && approxEqual(h2[0].futureReturnY, 1.5) && approxEqual(h2[1].futureReturnY, 0.5), "horizon=2 mismatch");

        auto h0 = baseSeries;
        snapshotInterface.populateFutureReturns(h0, 0);
        require(h0.size() == 4, "horizon=0 should leave snapshots unchanged");

        auto hTooBig = baseSeries;
        snapshotInterface.populateFutureReturns(hTooBig, 4);
        require(hTooBig.empty(), "size <= horizonSteps must clear unlabelled snapshots");

        // MarketSimulationService state reset, RAII stream flag guard (including on throw), and sampling
        std::ios::fmtflags flagsBefore = std::cout.flags();
        std::streamsize precBefore = std::cout.precision();

        MarketSimulationService simService(mapper, 1, 1);

        // Verify RAII guard restores std::cout flags even if simulation throws mid-stream
        StubMarketDataGateway throwingGateway({
            DomainEvent{t0, 1, Money(10000, "USD"), 10, EventType::BUY},
            DomainEvent{t0, 2, Money(10000, "PLN"), 10, EventType::SELL}
        });
        bool caughtSimThrow = false;
        try {
            simService.runSimulation(throwingGateway, 0, 0);
        } catch (const CurrencyMismatchException&) {
            caughtSimThrow = true;
        }
        require(caughtSimThrow, "Simulation should propagate CurrencyMismatchException");
        require(std::cout.flags() == flagsBefore && std::cout.precision() == precBefore, "RAII guard must restore std::cout flags on exception");

        StubMarketDataGateway simGateway({
            DomainEvent{t0, 1, Money(10000, "USD"), 20, EventType::BUY},
            DomainEvent{t0, 2, Money(10200, "USD"), 20, EventType::SELL},
            DomainEvent{t0, 3, Money(10100, "USD"), 60, EventType::BUY}
        });
        auto simSnapshots = simService.runSimulation(simGateway, 0, 0);
        verifyBookInvariants(simService.book());

        require(std::cout.flags() == flagsBefore && std::cout.precision() == precBefore, "runSimulation must restore std::cout format flags");
        require(simService.book().eventLog().size() == 3, "Repeated runSimulation must clear previous eventLog");
        require(simSnapshots.size() == 1 && approxEqual(simSnapshots[0].midPrice, 101.0) && approxEqual(simSnapshots[0].futureReturnY, 0.5), "End-to-end simulation DTO values mismatch");

        std::cout << "Snapshot Mapper, Horizon Trimming & RAII Simulation Service Layer: PASSED" << std::endl;
    }

    static void runPluginAndRegistryTests() {
        std::cout << "\n=== 5. Analyzer Plugin, Layer Supertype & Registry Tests ===" << std::endl;
        TimePoint t0{};

        // Local test plugin proving Layer Supertype reuse & runtime interchangeability
        class DummyPlugin : public AnalyzerPluginBase {
        protected:
            AnalysisResultDTO computeMetrics(const std::vector<BookSnapshotDTO>& snapshots) const override {
                AnalysisResultDTO r;
                r.sampleCount = snapshots.size();
                r.pearsonCorrelation = 0.42;
                r.valid = true;
                return r;
            }
        public:
            DummyPlugin() : AnalyzerPluginBase("dummy", 1) {}
        };

        PluginRegistry reg;
        reg.registerPlugin("simple", []() { return std::unique_ptr<IAnalyzerPlugin>(new SimplePlugin()); });
        reg.registerPlugin("dummy", []() { return std::unique_ptr<IAnalyzerPlugin>(new DummyPlugin()); });

        require(reg.hasPlugin("simple") && reg.hasPlugin("dummy") && !reg.hasPlugin("missing"), "PluginRegistry::hasPlugin failed");

        auto simple = reg.create("simple");
        auto dummy = reg.create("dummy");
        require(std::strcmp(simple->name(), "simple") == 0, "SimplePlugin name mismatch");
        require(std::strcmp(dummy->name(), "dummy") == 0, "DummyPlugin name mismatch");

        // Layer Supertype insufficient sample guard (0 and 1 snapshots)
        std::vector<BookSnapshotDTO> emptyVec;
        AnalysisResultDTO emptyRes = simple->analyze(emptyVec);
        require(!emptyRes.valid && emptyRes.sampleCount == 0 && emptyRes.pluginName == "simple", "Empty sample guard failed");

        std::vector<BookSnapshotDTO> oneVec = {BookSnapshotDTO{t0, 100.0, 0.5, 0.1}};
        AnalysisResultDTO oneRes = simple->analyze(oneVec);
        require(!oneRes.valid && oneRes.sampleCount == 1, "Single sample guard failed");

        // Perfectly positive correlation (+1.0)
        std::vector<BookSnapshotDTO> posCorr = {
            BookSnapshotDTO{t0, 100.0, -1.0, -2.0},
            BookSnapshotDTO{t0, 101.0,  0.0,  0.0},
            BookSnapshotDTO{t0, 102.0,  1.0,  2.0}
        };
        AnalysisResultDTO posRes = simple->analyze(posCorr);
        require(posRes.valid && posRes.sampleCount == 3, "Positive correlation validity failed");
        require(approxEqual(posRes.meanMidPrice, 101.0) && approxEqual(posRes.meanImbalanceX, 0.0) && approxEqual(posRes.meanFutureReturnY, 0.0), "SimplePlugin means mismatch");
        require(approxEqual(posRes.pearsonCorrelation, 1.0), "Perfect positive Pearson correlation must be +1.0");

        // Perfectly negative correlation (-1.0)
        std::vector<BookSnapshotDTO> negCorr = {
            BookSnapshotDTO{t0, 100.0, -1.0,  2.0},
            BookSnapshotDTO{t0, 100.0,  0.0,  0.0},
            BookSnapshotDTO{t0, 100.0,  1.0, -2.0}
        };
        AnalysisResultDTO negRes = simple->analyze(negCorr);
        require(negRes.valid && approxEqual(negRes.pearsonCorrelation, -1.0), "Perfect negative Pearson correlation must be -1.0");

        // Zero-variance constant return series must yield finite 0.0 (no NaN)
        std::vector<BookSnapshotDTO> flatSeries = {
            BookSnapshotDTO{t0, 50.0, -0.5, 0.0},
            BookSnapshotDTO{t0, 50.0,  0.5, 0.0}
        };
        AnalysisResultDTO flatRes = simple->analyze(flatSeries);
        require(flatRes.valid && std::isfinite(flatRes.pearsonCorrelation) && approxEqual(flatRes.pearsonCorrelation, 0.0), "Zero-variance correlation must be finite 0.0");

        // Non-finite NaN snapshot must be safely skipped
        std::vector<BookSnapshotDTO> withNan = posCorr;
        withNan.push_back(BookSnapshotDTO{t0, std::numeric_limits<double>::quiet_NaN(), 0.5, 0.1});
        AnalysisResultDTO nanRes = simple->analyze(withNan);
        require(nanRes.valid && nanRes.sampleCount == 3 && approxEqual(nanRes.pearsonCorrelation, 1.0), "NaN snapshot filtering failed");

        // Runtime plugin swapping through MarketSimulationService
        BookSnapshotMapper mapper;
        MarketSimulationService simService(mapper, 1, 1);
        AnalysisResultDTO svcSimple = simService.runAnalysis(posCorr, *simple);
        AnalysisResultDTO svcDummy = simService.runAnalysis(posCorr, *dummy);
        require(approxEqual(svcSimple.pearsonCorrelation, 1.0) && approxEqual(svcDummy.pearsonCorrelation, 0.42), "Service Layer runtime plugin swap failed");

        // Registry validation guards
        bool caughtUnknown = false;
        try { (void)reg.create("unknown_plugin"); } catch (const std::out_of_range&) { caughtUnknown = true; }
        require(caughtUnknown, "Unknown plugin name should throw out_of_range");

        bool caughtEmptyName = false;
        try { reg.registerPlugin("", []() { return std::unique_ptr<IAnalyzerPlugin>(new SimplePlugin()); }); } catch (const std::invalid_argument&) { caughtEmptyName = true; }
        require(caughtEmptyName, "Empty plugin name should throw invalid_argument");

        bool caughtNullFactory = false;
        try { reg.registerPlugin("bad", nullptr); } catch (const std::invalid_argument&) { caughtNullFactory = true; }
        require(caughtNullFactory, "Null plugin factory should throw invalid_argument");

        reg.clear();
        require(!reg.hasPlugin("simple"), "PluginRegistry::clear() failed");

        std::cout << "IAnalyzerPlugin, Layer Supertype, SimplePlugin & PluginRegistry: PASSED" << std::endl;
    }

public:
    static void runAll() {
        runMoneyTests();
        runDomainEventAndGatewayTests();
        runMatchingEngineTests();
        runSnapshotAndServiceTests();
        runPluginAndRegistryTests();
    }
};

} // namespace lob
