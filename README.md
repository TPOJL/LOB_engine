# High-Performance Limit Order Book (LOB) Engine & Microstructure Feature Pipeline

A deterministic, low-latency **Limit Order Book (LOB)** matching engine and market microstructure feature extraction pipeline written in modern **C++** (portable across C++14 and C++20).

Developed as part of quantitative and statistical market microstructure research (**Hierarchical Correlation Reconstruction — HCR**) under the supervision of **Prof. Jarosław Duda** at **Jagiellonian University** (*Uniwersytet Jagielloński w Krakowie*).

---

## Key Engineering Highlights

* **Strict Price-Time Priority (FIFO) Matching Engine:** Full support for passive limit order queuing, aggressive spread-crossing sweeps across multiple price levels with strict limit price protection, partial fills, in-place volume reductions (preserving FIFO queue rank), price-level modifications (including crossing modifies), cancellations, and exception-safe Event Sourcing replay.
* **$O(1)$ Order Lifecycle & Top-of-Book Metrics:** Iterator-caching hash index (`std::unordered_map<uint64_t, OrderHandle>`) enables $O(1)$ order cancellation, $O(1)$ in-place modification, and $O(1)$ top-of-book aggregated volume retrieval without scanning order queues.
* **Compact 16-Byte Overflow-Safe `Money` Value Object:** Martin Fowler's `Money` pattern implemented with `int64_t` fixed-point cents, signed 64-bit / `NaN` / `INT64_MIN` overflow guards, and a fixed `char[8]` currency buffer (`sizeof(Money) == 16`, trivially copyable, zero heap allocations).
* **High-Throughput Single-Threaded Performance:** Processes **665,149 NASDAQ LOBSTER events at ~5.4M events/sec end-to-end** (CSV ingestion + FIFO matching + snapshot extraction) and **~18.7M events/sec in-memory** (~53 ns mean / **~125 ns p99** per-event latency under `-O3`), automatically reconstructing aggressive spread-crossing orders (`Type 4`).
* **Strong Exception Safety & Zero-I/O Domain Model (Martin Fowler's PoEAA):** Complete isolation across gateways, domain models (`FillCallback`, 64-bit `PriceLevel::totalVolume`, self-aliasing-safe `replay()`), snapshot mappers (with unlabelled tail trimming), DTOs, and RAII-guarded application service layers.
* **Runtime-Pluggable Statistical Analysis (`Plugin` + `Layer Supertype` + `Registry`):** Decoupled `IAnalyzerPlugin` contract, shared `AnalyzerPluginBase` validation layer, `PluginRegistry` runtime factory, and `SimplePlugin` computing two-pass Pearson correlation (`corr(imbalanceX, futureReturnY) = +0.4524` across 6,650 real NASDAQ MSFT snapshots).
* **Release-Safe Self-Tests & Sanitizer Verification:** Comprehensive invariant-checked test suite (`SelfTestService` using always-active `require()` checks safe under `-DNDEBUG`), verified warning-free (`-Wall -Wextra -Werror`) under **AddressSanitizer (ASan)** and **UndefinedBehaviorSanitizer (UBSan)**.

---

## Enterprise Architecture & Design Patterns

The codebase strictly adheres to **Martin Fowler's *Patterns of Enterprise Application Architecture (PoEAA)*** and **Domain-Driven Design (DDD)** principles to keep the matching core decoupled from I/O and downstream statistical modules:

| Pattern (Martin Fowler) | Component / Header | Architectural Responsibility |
| :--- | :--- | :--- |
| **Money & Value Object** | [`include/Money.hpp`](include/Money.hpp) | Exact 64-bit integer fixed-point monetary representation (`int64_t` cents + fixed `char[8]` currency buffer, 16 bytes trivially copyable), currency-mismatch guards, and remainder-preserving proportional allocation (`allocate()`). |
| **Domain Event & Special Case** | [`include/DomainEvent.hpp`](include/DomainEvent.hpp) | Immutable representation of standardized market events (`BUY`, `SELL`, `MODIFY`, `CANCEL`) paired with `nullEvent()` and `endOfStream()` Special Case factories. |
| **Separated Interface** | [`include/IMarketDataGateway.hpp`](include/IMarketDataGateway.hpp)<br>[`include/ISnapshotMapper.hpp`](include/ISnapshotMapper.hpp)<br>[`include/IAnalyzerPlugin.hpp`](include/IAnalyzerPlugin.hpp) | Pure abstract contracts decoupling the engine and service layer from concrete data sources, snapshot mappers, and analytical plugins. |
| **Gateway** | [`include/MarketDataGateway.hpp`](include/MarketDataGateway.hpp) | Encapsulates external LOBSTER CSV streaming (`parseCsvLine`) and translates exchange execution records (`Type 4`) into synthetic aggressive `BUY`/`SELL` domain orders so the matching engine executes all fills end-to-end. |
| **Service Stub** | [`include/IMarketDataGateway.hpp`](include/IMarketDataGateway.hpp) | `StubMarketDataGateway` provides deterministic in-memory event streams for isolated unit testing without file system I/O. |
| **Domain Model & Event Sourcing** | [`include/LimitOrderBook.hpp`](include/LimitOrderBook.hpp) | Pure, console-I/O-free matching core maintaining bid/ask price trees, FIFO queues, an $O(1)$ `OrderHandle` index, optional `FillCallback`, exception-safe `m_eventLog`, `clear()`, and deterministic `replay()`. |
| **Data Transfer Object (DTO)** | [`include/BookSnapshotDTO.hpp`](include/BookSnapshotDTO.hpp)<br>[`include/AnalysisResultDTO.hpp`](include/AnalysisResultDTO.hpp) | Lightweight, logic-free transport structures carrying extracted microstructure features (`timestamp`, `midPrice`, `imbalanceX`, `futureReturnY`) and statistical plugin outputs (`pearsonCorrelation`, means, sample count). |
| **Mapper** | [`include/BookSnapshotMapper.hpp`](include/BookSnapshotMapper.hpp) | Translates `LimitOrderBook` domain state into `BookSnapshotDTO` records in $O(1)$ time and trims trailing unlabelled `horizonSteps` rows in `populateFutureReturns()` to prevent synthetic zero-return bias. |
| **Layer Supertype** | [`include/AnalyzerPluginBase.hpp`](include/AnalyzerPluginBase.hpp) | Shared base abstraction for all concrete analyzer plugins handling plugin identity and minimum-sample validation before delegating to `computeMetrics()`. |
| **Plugin** | [`include/IAnalyzerPlugin.hpp`](include/IAnalyzerPlugin.hpp)<br>[`include/SimplePlugin.hpp`](include/SimplePlugin.hpp) | Runtime-pluggable statistical analyzer (`SimplePlugin`) linked by configuration name rather than compile-time coupling, computing microstructure means and Pearson correlation `corr(X, Y)` with zero console I/O. |
| **Registry** | [`include/PluginRegistry.hpp`](include/PluginRegistry.hpp) | Well-known lookup and factory registry (`PluginRegistry::instance()`) registering and instantiating `IAnalyzerPlugin` implementations dynamically by configuration name (`create("simple")`). |
| **Service Layer** | [`include/MarketSimulationService.hpp`](include/MarketSimulationService.hpp)<br>[`include/SelfTestService.hpp`](include/SelfTestService.hpp) | Defines the application boundary: orchestrates clean simulation resets, fill logging, periodic DTO extraction, plugin execution (`runAnalysis`), RAII stream-format restoration, and exhaustive Release-safe invariant self-tests. |

---

## UML Class Diagram

The full interactive UML Class Diagram (including a PlantUML export version) is maintained in **[`UML_CLASS_DIAGRAM.md`](UML_CLASS_DIAGRAM.md)**.

```mermaid
classDiagram
    direction TB

    class Money {
        <<Value Object / Money>>
        -int64_t m_amount
        -char m_currency[8]
        +fromDecimal(double amountMajor, const char* currency)$ Money
        +add(Money other) Money
        +subtract(Money other) Money
        +multiply(double factor) Money
        +allocate(vector~int~ ratios) vector~Money~
        +compareTo(Money other) int
    }

    class DomainEvent {
        <<Domain Event / Special Case>>
        +TimePoint timestamp
        +uint64_t orderId
        +Money price
        +uint32_t volume
        +EventType type
        +nullEvent()$ DomainEvent
        +endOfStream()$ DomainEvent
    }

    class IMarketDataGateway {
        <<Separated Interface>>
        +readNextEvent()* DomainEvent
    }

    class MarketDataGateway {
        <<Gateway>>
        -string m_filePath
        -ifstream m_stream
        -uint64_t m_syntheticOrderId
        +parseCsvLine(string line, uint64_t syntheticOrderId)$ DomainEvent
        +readNextEvent() DomainEvent
    }

    class StubMarketDataGateway {
        <<Service Stub>>
        -vector~DomainEvent~ m_events
        +readNextEvent() DomainEvent
    }

    class LimitOrderBook {
        <<Domain Model & Event Sourcing>>
        -vector~DomainEvent~ m_eventLog
        -BidMap m_bids
        -AskMap m_asks
        -unordered_map~uint64_t, OrderHandle~ m_orderIndex
        -FillCallback m_onOrderFilled
        +setOnOrderFilled(FillCallback callback) void
        +clear() void
        +applyEvent(DomainEvent event) void
        +replay(vector~DomainEvent~ history) void
        +hasBothSides() bool
    }

    class BookSnapshotDTO {
        <<Snapshot & DTO>>
        +TimePoint timestamp
        +double midPrice
        +double imbalanceX
        +double futureReturnY
    }

    class ISnapshotMapper {
        <<Separated Interface>>
        +createSnapshot(LimitOrderBook book, TimePoint timestamp)* BookSnapshotDTO
        +populateFutureReturns(vector~BookSnapshotDTO~ snapshots, size_t horizonSteps)* void
    }

    class BookSnapshotMapper {
        <<Mapper>>
        +createSnapshot(LimitOrderBook book, TimePoint timestamp) BookSnapshotDTO
        +populateFutureReturns(vector~BookSnapshotDTO~ snapshots, size_t horizonSteps) void
    }

    class AnalysisResultDTO {
        <<DTO>>
        +string pluginName
        +size_t sampleCount
        +double pearsonCorrelation
        +bool valid
    }

    class IAnalyzerPlugin {
        <<Separated Interface / Plugin>>
        +name()* const char*
        +analyze(vector~BookSnapshotDTO~ snapshots)* AnalysisResultDTO
    }

    class AnalyzerPluginBase {
        <<Layer Supertype>>
        -string m_name
        #computeMetrics(vector~BookSnapshotDTO~ snapshots)* AnalysisResultDTO
    }

    class SimplePlugin {
        <<Plugin>>
        #computeMetrics(vector~BookSnapshotDTO~ snapshots) AnalysisResultDTO
    }

    class PluginRegistry {
        <<Registry>>
        +instance()$ PluginRegistry
        +registerPlugin(string name, Factory factory) void
        +create(string name) unique_ptr~IAnalyzerPlugin~
    }

    class MarketSimulationService {
        <<Service Layer>>
        -LimitOrderBook m_book
        -ISnapshotMapper m_snapshotMapper
        +runSimulation(IMarketDataGateway gateway, uint64_t maxPrintEvents, size_t maxPrintSnapshots) vector~BookSnapshotDTO~
        +runAnalysis(vector~BookSnapshotDTO~ snapshots, IAnalyzerPlugin plugin) AnalysisResultDTO
    }

    class SelfTestService {
        <<Service Layer>>
        +runAll()$ void
    }

    DomainEvent *-- Money : price
    IMarketDataGateway <|.. MarketDataGateway : implements
    IMarketDataGateway <|.. StubMarketDataGateway : implements
    IMarketDataGateway ..> DomainEvent : produces
    LimitOrderBook ..> DomainEvent : processes & logs
    ISnapshotMapper <|.. BookSnapshotMapper : implements
    ISnapshotMapper ..> LimitOrderBook : reads state
    ISnapshotMapper ..> BookSnapshotDTO : creates
    IAnalyzerPlugin <|.. AnalyzerPluginBase : implements
    AnalyzerPluginBase <|-- SimplePlugin : extends
    IAnalyzerPlugin ..> BookSnapshotDTO : consumes
    IAnalyzerPlugin ..> AnalysisResultDTO : returns
    PluginRegistry ..> IAnalyzerPlugin : creates
    MarketSimulationService *-- LimitOrderBook : owns
    MarketSimulationService --> ISnapshotMapper : uses
    MarketSimulationService ..> IMarketDataGateway : coordinates
    MarketSimulationService ..> BookSnapshotDTO : returns
    MarketSimulationService ..> IAnalyzerPlugin : invokes
    MarketSimulationService ..> AnalysisResultDTO : returns
    SelfTestService ..> MarketSimulationService : tests
    SelfTestService ..> MarketDataGateway : tests CSV parser
    SelfTestService ..> StubMarketDataGateway : uses
    SelfTestService ..> PluginRegistry : tests
    SelfTestService ..> SimplePlugin : tests
```

---

## Algorithmic Complexity & Data Structures

| Operation | Complexity | Implementation Details |
| :--- | :---: | :--- |
| **Best Bid / Best Ask Lookup** | $O(1)$ | Cached tree extremes via `m_bids.begin()` (`std::map` with descending comparator) and `m_asks.begin()`. |
| **Order Cancellation (`CANCEL`)** | $O(1)$ amortized | Direct lookup via `m_orderIndex` (`std::unordered_map<uint64_t, OrderHandle>`) storing stable `std::list` and `std::map` iterators; $O(\log L)$ only when the last order at a price level is erased. |
| **In-Place Volume Reduction (`MODIFY`)** | $O(1)$ amortized | Direct iterator dereference via `OrderHandle` updates both order volume and `PriceLevel::totalVolume` in $O(1)$ while preserving FIFO queue priority. |
| **Limit Order Insertion** | $O(\log L)$ | $L$ is the number of active price levels (`std::map::emplace` + $O(1)$ `std::list::push_back`). |
| **Snapshot Feature Extraction (`DTO`)** | $O(1)$ | Reads top-of-book prices and pre-aggregated `PriceLevel::totalVolume` directly from `begin()` iterators without traversing order queues. |

### Microstructure Feature Definitions (`BookSnapshotDTO`)

At every configured sampling interval where both sides of the book are populated, `BookSnapshotMapper` computes:

1. **Mid-Price ($M_t$):**
   $$M_t = \frac{P_{\text{bid}, 1}(t) + P_{\text{ask}, 1}(t)}{2}$$
2. **Top-of-Book Order Imbalance ($X_t \in [-1, 1]$):**
   $$X_t = \frac{V_{\text{bid}, 1}(t) - V_{\text{ask}, 1}(t)}{V_{\text{bid}, 1}(t) + V_{\text{ask}, 1}(t)}$$
3. **Future Mid-Price Return ($Y_t$ over horizon $k$):**
   $$Y_t = M_{t + k} - M_t$$
   *(Trailing $k$ snapshots without a future look-ahead point at $t + k$ are automatically trimmed to avoid artificial zero-return distortion.)*

---

## Repository Structure

```text
LOB_engine/
├── include/
│   ├── Money.hpp                    # Fixed-point 16-byte Money Value Object
│   ├── DomainEvent.hpp              # Standardized Domain Event & Special Cases
│   ├── IMarketDataGateway.hpp       # Separated Interface & in-memory Service Stub
│   ├── MarketDataGateway.hpp        # Fast CSV Gateway & LOBSTER Type-4 re-indexer
│   ├── LimitOrderBook.hpp           # Zero-I/O FIFO Matching Engine & Event Sourcing
│   ├── BookSnapshotDTO.hpp          # Data Transfer Object for statistical features
│   ├── ISnapshotMapper.hpp          # Separated Interface for snapshot extraction
│   ├── BookSnapshotMapper.hpp       # O(1) Domain-to-DTO Mapper with tail trimming
│   ├── AnalysisResultDTO.hpp        # Data Transfer Object for plugin statistical output
│   ├── IAnalyzerPlugin.hpp          # Separated Interface & Plugin contract
│   ├── AnalyzerPluginBase.hpp       # Layer Supertype for analyzer plugins
│   ├── SimplePlugin.hpp             # Pearson correlation & summary statistics plugin
│   ├── PluginRegistry.hpp           # Registry & runtime plugin factory
│   ├── MarketSimulationService.hpp  # Service Layer coordinating simulation & plugin analysis
│   └── SelfTestService.hpp          # Release-safe Diagnostic Service Layer & invariant checks
├── txt/
│   ├── 2026-12-01_pre_refactoring_code_audit.txt  # Pre-refactoring code audit
│   └── 2026-12-06_deep_corner_case_audit.txt      # UB, overflow & corner-case audit
├── LOB_functional_part.docx         # Functional specification & Martin Fowler pattern mapping
├── main.cpp                         # Minimal application entry point
├── UML_CLASS_DIAGRAM.md             # Full Mermaid & PlantUML class diagrams
└── README.md
```

---

## Building, Running & Verification

### Prerequisites
* **Compiler:** `clang++` (macOS / Linux) or `g++` supporting C++14 / C++20.

### 1. Release / Performance Build (`-O3 -DNDEBUG`)
```bash
clang++ -std=c++20 -Wall -Wextra -Werror -O3 -DNDEBUG -Iinclude main.cpp -o lob_engine
./lob_engine
```

### 2. Strict Sanitizer Build (ASan + UBSan)
```bash
clang++ -std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined -g -Iinclude main.cpp -o lob_test
./lob_test
```

### Sample Output (LOBSTER NASDAQ MSFT Dataset, Release `-O3`)
```text
=== 1. Money Value Object Tests ===
Money arithmetic, exact allocation, overflow & NaN/INT64_MIN guards: PASSED

=== 2. DomainEvent & MarketDataGateway Tests ===
DomainEvent Special Cases, CSV boundary validation & Type 4 re-indexing: PASSED

=== 3. LimitOrderBook Matching Engine & Invariants Tests ===
FIFO, Sweeps, 64-bit Volumes, Duplicate IDs, Exception Safety & Self-Replay: PASSED

=== 4. BookSnapshotMapper & MarketSimulationService Tests ===
Snapshot Mapper, Horizon Trimming & RAII Simulation Service Layer: PASSED

=== 5. Analyzer Plugin, Layer Supertype & Registry Tests ===
IAnalyzerPlugin, Layer Supertype, SimplePlugin & PluginRegistry: PASSED

=== LOBSTER MarketSimulationService (Service Layer) ===
Reading from: ../MSFT_data/MSFT_message.csv
... (665139 more events processed)
Simulation finished in 125.61 ms | Total logged events: 665149 | Captured snapshots: 6650 | Active resting orders: 4329
Final Best Bid: 30.13 USD (vol: 50626) | Final Best Ask: 30.14 USD (vol: 16600)

=== Analyzer Plugin Result ===
[Plugin=simple | valid=true | samples=6650 | meanMidPrice=30.5497 | meanImbalanceX=-0.0036 | meanFutureReturnY=-0.000129 | corr(X,Y)=0.4524]
```
