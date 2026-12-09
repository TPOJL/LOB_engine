# UML Class Diagram — LOB Matching Engine, Snapshot Pipeline & Plugin Layer

This diagram reflects the **strict UML static dependency and ownership relationships** (who depends on / `#include`s whom) across the currently implemented codebase, structured around Martin Fowler's *Patterns of Enterprise Application Architecture (PoEAA)*.

> **Note:** GitHub renders the Mermaid diagram below natively. This diagram is updated alongside the codebase whenever new plugins or persistence layers are added.

```mermaid
classDiagram
    direction TB

    class Money {
        <<Value Object / Money>>
        -int64_t m_amount
        -char m_currency[8]
        -setCurrency(const char* curr) void
        -sameCurrency(Money other) bool
        -checkCurrency(Money other) void
        -roundToInt64(double value)$ int64_t
        +fromDecimal(double amountMajor, const char* currency)$ Money
        +amount() int64_t
        +currency() const char*
        +add(Money other) Money
        +subtract(Money other) Money
        +multiply(double factor) Money
        +allocate(vector~int~ ratios) vector~Money~
        +compareTo(Money other) int
        +greaterThan(Money other) bool
    }

    class CurrencyMismatchException {
        <<Exception>>
        +CurrencyMismatchException(string curr1, string curr2)
    }

    class EventType {
        <<enumeration>>
        NONE
        BUY
        SELL
        MODIFY
        CANCEL
        END_OF_STREAM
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
        +isEndOfStream() bool
        +isNull() bool
    }

    class IMarketDataGateway {
        <<Separated Interface>>
        +readNextEvent()* DomainEvent
    }

    class MarketDataGateway {
        <<Gateway>>
        -string m_filePath
        -ifstream m_stream
        -string m_lineBuffer
        -uint64_t m_syntheticOrderId
        -skipSpaces(const char* p)$ const char*
        -mapLobsterEventType(int rawType, int direction)$ EventType
        +filePath() string
        +parseCsvLine(string line, uint64_t syntheticOrderId)$ DomainEvent
        +readNextEvent() DomainEvent
    }

    class StubMarketDataGateway {
        <<Service Stub>>
        -vector~DomainEvent~ m_events
        -size_t m_cursor
        +readNextEvent() DomainEvent
    }

    class LimitOrderBook {
        <<Domain Model & Event Sourcing>>
        -vector~DomainEvent~ m_eventLog
        -BidMap m_bids
        -AskMap m_asks
        -unordered_map~uint64_t, OrderHandle~ m_orderIndex
        -FillCallback m_onOrderFilled
        -notifyOrderFilled(DomainEvent order) void
        -validateBookCurrency(Money price) void
        -matchAtLevel(DomainEvent incoming, PriceLevel level, bool matchedAny) void
        -removeOrder(iterator idxIt) void
        -handleBuy(DomainEvent incoming) void
        -handleSell(DomainEvent incoming) void
        -handleCancel(DomainEvent event) void
        -handleModify(DomainEvent event) void
        +setOnOrderFilled(FillCallback callback) void
        +clear() void
        +applyEvent(DomainEvent event) void
        +replay(vector~DomainEvent~ history) void
        +hasBothSides() bool
        +eventLog() vector~DomainEvent~
        +bids() BidMap
        +asks() AskMap
        +activeOrdersCount() size_t
    }

    class PriceLevel {
        <<Inner Struct>>
        +uint64_t totalVolume
        +list~DomainEvent~ orders
    }

    class OrderHandle {
        <<Inner Struct>>
        +BidMap_iterator bidLevel
        +AskMap_iterator askLevel
        +EventQueue_iterator orderIt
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
        +double meanMidPrice
        +double meanImbalanceX
        +double meanFutureReturnY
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
        -size_t m_minSamples
        #computeMetrics(vector~BookSnapshotDTO~ snapshots)* AnalysisResultDTO
        +name() const char*
        +analyze(vector~BookSnapshotDTO~ snapshots) AnalysisResultDTO
    }

    class SimplePlugin {
        <<Plugin>>
        #computeMetrics(vector~BookSnapshotDTO~ snapshots) AnalysisResultDTO
    }

    class PluginRegistry {
        <<Registry>>
        -unordered_map~string, Factory~ m_factories
        +instance()$ PluginRegistry
        +registerPlugin(string pluginName, Factory factory) void
        +hasPlugin(string pluginName) bool
        +create(string pluginName) unique_ptr~IAnalyzerPlugin~
        +clear() void
    }

    class MarketSimulationService {
        <<Service Layer>>
        -LimitOrderBook m_book
        -ISnapshotMapper m_snapshotMapper
        -size_t m_snapshotIntervalEvents
        -size_t m_futureHorizonSteps
        +runSimulation(IMarketDataGateway gateway, uint64_t maxPrintEvents, size_t maxPrintSnapshots) vector~BookSnapshotDTO~
        +runAnalysis(vector~BookSnapshotDTO~ snapshots, IAnalyzerPlugin plugin) AnalysisResultDTO
        +book() LimitOrderBook
    }

    class SelfTestService {
        <<Service Layer>>
        -require(bool condition, const char* message)$ void
        -verifyBookInvariants(LimitOrderBook book)$ void
        -runMoneyTests()$ void
        -runDomainEventAndGatewayTests()$ void
        -runMatchingEngineTests()$ void
        -runSnapshotAndServiceTests()$ void
        -runPluginAndRegistryTests()$ void
        +runAll()$ void
    }

    %% Value Object & Domain Event relationships
    Money ..> CurrencyMismatchException : throws
    DomainEvent *-- Money : price
    DomainEvent *-- EventType : type

    %% Input Gateway Layer relationships
    IMarketDataGateway <|.. MarketDataGateway : implements
    IMarketDataGateway <|.. StubMarketDataGateway : implements
    IMarketDataGateway ..> DomainEvent : produces

    %% Core Order Book Domain Model relationships
    LimitOrderBook *-- PriceLevel : m_bids / m_asks
    LimitOrderBook *-- OrderHandle : m_orderIndex
    PriceLevel o-- DomainEvent : FIFO queue
    LimitOrderBook ..> DomainEvent : processes & logs

    %% Snapshot & DTO Mapping Layer relationships
    ISnapshotMapper <|.. BookSnapshotMapper : implements
    ISnapshotMapper ..> LimitOrderBook : reads state
    ISnapshotMapper ..> BookSnapshotDTO : creates

    %% Plugin, Layer Supertype & Registry relationships
    IAnalyzerPlugin <|.. AnalyzerPluginBase : implements
    AnalyzerPluginBase <|-- SimplePlugin : extends
    IAnalyzerPlugin ..> BookSnapshotDTO : consumes
    IAnalyzerPlugin ..> AnalysisResultDTO : returns
    PluginRegistry ..> IAnalyzerPlugin : creates

    %% Service Layer relationships
    MarketSimulationService *-- LimitOrderBook : owns m_book
    MarketSimulationService --> ISnapshotMapper : uses m_snapshotMapper
    MarketSimulationService ..> IMarketDataGateway : coordinates
    MarketSimulationService ..> BookSnapshotDTO : returns vector
    MarketSimulationService ..> IAnalyzerPlugin : invokes
    MarketSimulationService ..> AnalysisResultDTO : returns

    SelfTestService ..> MarketSimulationService : tests
    SelfTestService ..> MarketDataGateway : tests CSV parser
    SelfTestService ..> StubMarketDataGateway : uses
    SelfTestService ..> BookSnapshotMapper : tests
    SelfTestService ..> PluginRegistry : tests
    SelfTestService ..> SimplePlugin : tests
```

## Legend of UML Relationships

| Symbol | Relationship | Meaning in C++ Code |
| :--- | :--- | :--- |
| `A <\|.. B` | **Realization (Implementation)** | Class `B` inherits from and implements pure virtual interface `A`. |
| `A *-- B` | **Composition** | `A` owns `B` by value; `B`'s lifetime is strictly bound to `A`. |
| `A o-- B` | **Aggregation** | `A` holds a collection of `B` elements (`std::list<DomainEvent>`). |
| `A --> B` | **Directed Association** | `A` holds a reference or pointer to `B` (`const ISnapshotMapper&`). |
| `A ..> B` | **Dependency** | `A` `#include`s `B` and uses it as a method parameter or return type (`B` has no knowledge of `A`). |

<details>
<summary><b>Click to expand PlantUML source code (for Draw.io / PlantText export)</b></summary>

```plantuml
@startuml
skinparam classAttributeIconSize 0
skinparam packageStyle rectangle

package "Value Objects & Domain Events" {
    class Money <<Value Object / Money>> {
        - m_amount : int64_t
        - m_currency : char[8]
        + {static} fromDecimal(amountMajor : double, currency : const char*) : Money
        + amount() : int64_t
        + currency() : const char*
        + add(other : Money) : Money
        + subtract(other : Money) : Money
        + multiply(factor : double) : Money
        + allocate(ratios : vector<int>) : vector<Money>
        + compareTo(other : Money) : int
        + greaterThan(other : Money) : bool
    }

    enum EventType {
        NONE
        BUY
        SELL
        MODIFY
        CANCEL
        END_OF_STREAM
    }

    struct DomainEvent <<Domain Event / Special Case>> {
        + timestamp : TimePoint
        + orderId : uint64_t
        + price : Money
        + volume : uint32_t
        + type : EventType
        + {static} nullEvent() : DomainEvent
        + {static} endOfStream() : DomainEvent
        + isEndOfStream() : bool
        + isNull() : bool
    }
}

package "Input Gateway Layer" {
    interface IMarketDataGateway <<Separated Interface>> {
        + {abstract} readNextEvent() : DomainEvent
    }

    class MarketDataGateway <<Gateway>> {
        - m_filePath : string
        - m_stream : ifstream
        - m_lineBuffer : string
        - m_syntheticOrderId : uint64_t
        - {static} mapLobsterEventType(rawType : int, direction : int) : EventType
        + filePath() : const string&
        + {static} parseCsvLine(line : const string&, syntheticOrderId : uint64_t&) : DomainEvent
        + readNextEvent() : DomainEvent
    }

    class StubMarketDataGateway <<Service Stub>> {
        - m_events : vector<DomainEvent>
        - m_cursor : size_t
        + readNextEvent() : DomainEvent
    }
}

package "Core Matching Engine" {
    struct PriceLevel {
        + totalVolume : uint64_t
        + orders : list<DomainEvent>
    }

    class LimitOrderBook <<Domain Model & Event Sourcing>> {
        - m_eventLog : vector<DomainEvent>
        - m_bids : map<Money, PriceLevel, BidPriceCompare>
        - m_asks : map<Money, PriceLevel>
        - m_orderIndex : unordered_map<uint64_t, OrderHandle>
        - m_onOrderFilled : FillCallback
        - validateBookCurrency(price : const Money&) : void
        - matchAtLevel(incoming : DomainEvent&, level : PriceLevel&, matchedAny : bool&) : void
        + setOnOrderFilled(callback : FillCallback) : void
        + clear() : void
        + applyEvent(event : DomainEvent) : void
        + replay(history : vector<DomainEvent>) : void
        + hasBothSides() : bool
        + eventLog() : const vector<DomainEvent>&
        + bids() : const BidMap&
        + asks() : const AskMap&
        + activeOrdersCount() : size_t
    }
}

package "Snapshot & Mapping Layer" {
    struct BookSnapshotDTO <<Snapshot & DTO>> {
        + timestamp : TimePoint
        + midPrice : double
        + imbalanceX : double
        + futureReturnY : double
    }

    interface ISnapshotMapper <<Separated Interface>> {
        + {abstract} createSnapshot(book : LimitOrderBook, timestamp : TimePoint) : BookSnapshotDTO
        + {abstract} populateFutureReturns(snapshots : vector<BookSnapshotDTO>&, horizonSteps : size_t) : void
    }

    class BookSnapshotMapper <<Mapper>> {
        + createSnapshot(book : LimitOrderBook, timestamp : TimePoint) : BookSnapshotDTO
        + populateFutureReturns(snapshots : vector<BookSnapshotDTO>&, horizonSteps : size_t) : void
    }
}

package "Analytical Plugin & Registry Layer" {
    struct AnalysisResultDTO <<DTO>> {
        + pluginName : string
        + sampleCount : size_t
        + meanMidPrice : double
        + meanImbalanceX : double
        + meanFutureReturnY : double
        + pearsonCorrelation : double
        + valid : bool
    }

    interface IAnalyzerPlugin <<Separated Interface / Plugin>> {
        + {abstract} name() : const char*
        + {abstract} analyze(snapshots : const vector<BookSnapshotDTO>&) : AnalysisResultDTO
    }

    abstract class AnalyzerPluginBase <<Layer Supertype>> {
        - m_name : string
        - m_minSamples : size_t
        # {abstract} computeMetrics(snapshots : const vector<BookSnapshotDTO>&) : AnalysisResultDTO
        + name() : const char*
        + analyze(snapshots : const vector<BookSnapshotDTO>&) : AnalysisResultDTO
    }

    class SimplePlugin <<Plugin>> {
        # computeMetrics(snapshots : const vector<BookSnapshotDTO>&) : AnalysisResultDTO
    }

    class PluginRegistry <<Registry>> {
        - m_factories : unordered_map<string, Factory>
        + {static} instance() : PluginRegistry&
        + registerPlugin(pluginName : const string&, factory : Factory) : void
        + hasPlugin(pluginName : const string&) : bool
        + create(pluginName : const string&) : unique_ptr<IAnalyzerPlugin>
        + clear() : void
    }
}

package "Application Service Layer" {
    class MarketSimulationService <<Service Layer>> {
        - m_book : LimitOrderBook
        - m_snapshotMapper : const ISnapshotMapper&
        - m_snapshotIntervalEvents : size_t
        - m_futureHorizonSteps : size_t
        + runSimulation(gateway : IMarketDataGateway&, maxPrintEvents : uint64_t, maxPrintSnapshots : size_t) : vector<BookSnapshotDTO>
        + runAnalysis(snapshots : const vector<BookSnapshotDTO>&, plugin : const IAnalyzerPlugin&) : AnalysisResultDTO
        + book() : LimitOrderBook&
    }

    class SelfTestService <<Service Layer>> {
        - {static} require(condition : bool, message : const char*) : void
        - {static} verifyBookInvariants(book : const LimitOrderBook&) : void
        + {static} runAll() : void
    }
}

DomainEvent *-- Money
DomainEvent *-- EventType
IMarketDataGateway <|.. MarketDataGateway
IMarketDataGateway <|.. StubMarketDataGateway
IMarketDataGateway ..> DomainEvent
LimitOrderBook *-- PriceLevel
PriceLevel o-- DomainEvent
LimitOrderBook ..> DomainEvent
ISnapshotMapper <|.. BookSnapshotMapper
ISnapshotMapper ..> LimitOrderBook
ISnapshotMapper ..> BookSnapshotDTO
IAnalyzerPlugin <|.. AnalyzerPluginBase
AnalyzerPluginBase <|-- SimplePlugin
IAnalyzerPlugin ..> BookSnapshotDTO
IAnalyzerPlugin ..> AnalysisResultDTO
PluginRegistry ..> IAnalyzerPlugin
MarketSimulationService *-- LimitOrderBook
MarketSimulationService --> ISnapshotMapper
MarketSimulationService ..> IMarketDataGateway
MarketSimulationService ..> BookSnapshotDTO
MarketSimulationService ..> IAnalyzerPlugin
MarketSimulationService ..> AnalysisResultDTO
SelfTestService ..> MarketSimulationService
SelfTestService ..> MarketDataGateway
SelfTestService ..> StubMarketDataGateway
SelfTestService ..> BookSnapshotMapper
SelfTestService ..> PluginRegistry
SelfTestService ..> SimplePlugin
@enduml
```
</details>
