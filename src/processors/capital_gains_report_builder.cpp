#include "processors/capital_gains_report_builder.hpp"

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <stdexcept>
#include <utility>
#include <variant>

namespace taxbroker {
namespace {

std::vector<std::vector<StatementEventReference>>
collectSelectedYearSales(const std::vector<TradeInstrument>& aInstruments,
                         const ReportingYearLedger& aLedger) {
    std::vector<std::vector<StatementEventReference>> sales(aInstruments.size());

    for (std::size_t position = aLedger.mHistoricalCapitalEventCount;
         position < aLedger.mCapitalEvents.size();
         ++position)
    {
        const auto& event = aLedger.mCapitalEvents.at(position);

        if (event.mKind != StatementEventKind::Trade)
        {
            continue;
        }

        const auto instrumentIndex = event.mInstrumentIndex.value();
        const auto& trade = aInstruments.at(instrumentIndex).mTransactions.at(event.mEventIndex);

        if (trade.mTradeSide == TradeSide::Sell)
        {
            sales.at(instrumentIndex).push_back(event);
        }
    }

    return sales;
}

/// The loss-rule result of a sale, or nullptr for a sale without a loss unit.
const LossSaleEligibility* lossOf(const LossEligibilityIsin& aLoss,
                                  const StatementEventReference& aSale) {
    const auto found =
        std::find_if(aLoss.mSales.begin(),
                     aLoss.mSales.end(),
                     [&aSale](const LossSaleEligibility& aEntry) { return aEntry.mSale == aSale; });

    return found == aLoss.mSales.end() ? nullptr : &*found;
}

/// Exact EUR per unit of the matched units: the basis of the match over its units. For a lot a
/// split changed this is the basis over the units after the split.
ExactRational exactUnitValueOf(const FifoMatch& aMatch) {
    // basis ticks / (UnitPrice scale * raw units): the Units scale cancels, as in
    // exactLotUnitValue. The divisor is positive and the ticks are far below the 256-bit range.
    return std::get<ExactRational>(
        divideExact(aMatch.mBasis.mTicks,
                    ExactRational{WideInteger{UNIT_PRICE_SCALE} * aMatch.mUnits}));
}

/// The F4 value of an exact unit value, rounded once to 8 decimals, half away from zero.
NumericResult<UnitPrice> filingUnitPriceOf(const ExactRational& aUnitValue) {
    return roundToScaled(aUnitValue,
                         UNIT_PRICE_SCALE,
                         DestinationRange{.mPolicy = ValuePolicy::Nonnegative});
}

/// Tells whether the unit value of the match fits F4 (a UnitPrice).
bool hasFilingUnitPrice(const FifoMatch& aMatch) {
    return std::holds_alternative<UnitPrice>(filingUnitPriceOf(exactUnitValueOf(aMatch)));
}

/// The units of the sale that make a loss within the holding period, as the loss rule counts them.
Units listedLossUnitsOf(const FifoIsinResult& aPool, const StatementEventReference& aSale) {
    return std::accumulate(aPool.mMatches.begin(),
                           aPool.mMatches.end(),
                           Units{0},
                           [&aSale](Units aSum, const FifoMatch& aMatch) {
                               return aMatch.mSale == aSale && aMatch.mGainTicks.numerator() < 0 &&
                                              !isPastHoldingPeriod(aMatch)
                                          ? aSum + aMatch.mUnits
                                          : aSum;
                           });
}

/// Why the ISIN gets no list.
std::optional<KdvpBlockedIsin> findBlock(const FifoIsinResult& aPool,
                                         const LossEligibilityIsin& aLoss,
                                         const std::vector<StatementEventReference>& aYearSales) {
    if (aPool.mStatus != FifoIsinStatus::Matched)
    {
        return KdvpBlockedIsin{.mIsin = aPool.mIsin,
                               .mName = aPool.mName,
                               .mReason = KdvpBlockReason::FifoStopped,
                               .mSales = aYearSales};
    }

    std::vector<StatementEventReference> largeValueSales;

    // Units past the holding period get no row, so only listed units need an F4.
    for (const auto& sale : aYearSales)
    {
        const bool needsLargeValue = std::any_of(aPool.mMatches.begin(),
                                                 aPool.mMatches.end(),
                                                 [&sale](const FifoMatch& aMatch) {
                                                     return aMatch.mSale == sale &&
                                                            !isPastHoldingPeriod(aMatch) &&
                                                            !hasFilingUnitPrice(aMatch);
                                                 });

        if (needsLargeValue)
        {
            largeValueSales.push_back(sale);
        }
    }

    if (!largeValueSales.empty())
    {
        return KdvpBlockedIsin{.mIsin = aPool.mIsin,
                               .mName = aPool.mName,
                               .mReason = KdvpBlockReason::UnitValueTooLarge,
                               .mSales = std::move(largeValueSales)};
    }

    std::vector<StatementEventReference> lossSales;

    for (const auto& sale : aYearSales)
    {
        const auto* loss = lossOf(aLoss, sale);

        // A decided sale is written in one or more rows, whatever part of its loss is blocked. A
        // rule that blocks more units than the sale has loss units is a fault; the gates report it.
        if (loss != nullptr && (loss->mState != LossSaleState::Decided ||
                                loss->ineligibleUnits() > listedLossUnitsOf(aPool, sale)))
        {
            lossSales.push_back(sale);
        }
    }

    if (lossSales.empty())
    {
        return std::nullopt;
    }

    return KdvpBlockedIsin{.mIsin = aPool.mIsin,
                           .mName = aPool.mName,
                           .mReason = KdvpBlockReason::LossNotReportable,
                           .mSales = std::move(lossSales)};
}

/// The ISIN and name a sale is listed under: the ones it had on its date after an ISIN change, else
/// those of its pool.
ListedInstrument listedAsOf(const std::vector<TradeInstrument>& aInstruments,
                            const FifoIsinResult& aPool,
                            const StatementEventReference& aSale) {
    const TradeTransaction& trade =
        aInstruments.at(aSale.mInstrumentIndex.value()).mTransactions.at(aSale.mEventIndex);

    return trade.mListedAs.value_or(ListedInstrument{.mIsin = aPool.mIsin, .mName = aPool.mName});
}

/// The F2 of a purchase row. Shares received in an exchange at a status change are `E` in the list
/// of the ISIN they were received under; a list under the old ISIN (a sale made before the
/// exchange) shows the same lot as bought.
KdvpPurchaseMethod purchaseMethodOf(const TradeTransaction& aPurchase,
                                    const Isin& aListedIsin,
                                    const Isin& aPoolIsin) {
    return aPurchase.mPurchaseKind == PurchaseKind::StatusChangeExchange && aListedIsin == aPoolIsin
               ? KdvpPurchaseMethod::E
               : KdvpPurchaseMethod::B;
}

/// Returns the tax-free units of each sale of the year, past the holding period.
std::vector<KdvpLongHeldUnits>
collectLongHeldUnits(const std::vector<TradeInstrument>& aInstruments,
                     const FifoIsinResult& aPool,
                     const std::vector<StatementEventReference>& aYearSales) {
    std::vector<KdvpLongHeldUnits> longHeld;

    for (const auto& sale : aYearSales)
    {
        const Units units =
            std::accumulate(aPool.mMatches.begin(),
                            aPool.mMatches.end(),
                            Units{0},
                            [&sale](Units aSum, const FifoMatch& aMatch) {
                                return aMatch.mSale == sale && isPastHoldingPeriod(aMatch)
                                           ? aSum + aMatch.mUnits
                                           : aSum;
                            });

        if (units > 0)
        {
            const ListedInstrument listed = listedAsOf(aInstruments, aPool, sale);

            longHeld.push_back(
                {.mIsin = listed.mIsin, .mName = listed.mName, .mSale = sale, .mUnits = units});
        }
    }

    return longHeld;
}

/// The units of one purchase that sales of the year use, all at one exact unit value.
struct PurchaseGroup {
    std::size_t mPurchaseIndex{};
    ExactRational mUnitValue;
    Units mUnits{};
};

/// The listed units of the sales of the year, by purchase and exact unit value, in the order the
/// sales use them. A purchase sold before and after a split has one group for each unit state; a
/// sale in a different state than the last one of its purchase starts a new group. With aSales,
/// only the units of those sales count (the sales listed under one ISIN).
std::vector<PurchaseGroup>
purchaseGroupsOf(const FifoIsinResult& aPool,
                 const std::vector<StatementEventReference>* aSales = nullptr) {
    std::vector<PurchaseGroup> groups;

    for (const auto& match : aPool.mMatches)
    {
        if (isPastHoldingPeriod(match) ||
            (aSales != nullptr &&
             std::find(aSales->begin(), aSales->end(), match.mSale) == aSales->end()))
        {
            continue;
        }

        const auto value = exactUnitValueOf(match);

        // Only the last group of the purchase can take the units: after a split and a reverse
        // split that cancel, units sold before, between and after them are three groups.
        const auto last =
            std::find_if(groups.rbegin(), groups.rend(), [&match](const PurchaseGroup& aGroup) {
                return aGroup.mPurchaseIndex == match.mPurchase.mEventIndex;
            });

        if (last != groups.rend() && last->mUnitValue == value)
        {
            last->mUnits += match.mUnits;
        }
        else
        {
            groups.push_back({.mPurchaseIndex = match.mPurchase.mEventIndex,
                              .mUnitValue = value,
                              .mUnits = match.mUnits});
        }
    }

    return groups;
}

/// Tells whether F4 times F3 of the group, rounded to four decimals, differs from the exact basis
/// of the group rounded the same way. The group's value fits F4 because findBlock checked it.
bool hasBasisDifference(const PurchaseGroup& aGroup) {
    // 10^16 ticks per EUR: UnitPrice and Units both have eight decimals.
    constexpr std::int64_t kTicksPerEuro = 10'000'000'000'000'000;
    const auto filing = std::get<UnitPrice>(filingUnitPriceOf(aGroup.mUnitValue));
    const auto reconstructed = std::get<ExactRational>(
        ExactRational::create(WideInteger{filing} * aGroup.mUnits, WideInteger{kTicksPerEuro}));
    const auto unitsInUnits = std::get<ExactRational>(
        ExactRational::create(WideInteger{aGroup.mUnits}, WideInteger{UNITS_SCALE}));
    const auto exact = multiplyExact(aGroup.mUnitValue, unitsInUnits);

    return roundToScaled(reconstructed, MONEY_SCALE) !=
           roundToScaled(std::get<ExactRational>(exact), MONEY_SCALE);
}

/// The purchase rows of one list that have a basis difference, for the sales listed under aListed.
std::vector<KdvpBasisDifference>
basisDifferencesOf(const FifoIsinResult& aPool,
                   std::size_t aInstrumentIndex,
                   const ListedInstrument& aListed,
                   const std::vector<StatementEventReference>& aSales) {
    std::vector<KdvpBasisDifference> differences;

    for (const PurchaseGroup& group : purchaseGroupsOf(aPool, &aSales))
    {
        if (hasBasisDifference(group))
        {
            differences.push_back({
                .mIsin = aListed.mIsin,
                .mName = aListed.mName,
                .mPurchase = {StatementEventKind::Trade, aInstrumentIndex, group.mPurchaseIndex},
            });
        }
    }

    return differences;
}

/// A run of listed sale units with one F10 value.
struct SalePart {
    Units mUnits{};
    KdvpLossRule mLossRule{KdvpLossRule::NotBlocked};
};

/// Splits the listed units of a sale into runs by F10. In FIFO order, the loss units of the
/// sale take the blocked units first, with aBlockedRule as their F10; profitable units are never
/// blocked. Neighbouring runs with the same F10 are one run.
std::vector<SalePart> salePartsOf(const FifoIsinResult& aPool,
                                  const StatementEventReference& aSale,
                                  Units aBlockedUnits,
                                  KdvpLossRule aBlockedRule) {
    std::vector<SalePart> parts;
    Units blockedLeft = aBlockedUnits;

    const auto append = [&parts](Units aUnits, KdvpLossRule aRule) {
        if (aUnits == 0)
        {
            return;
        }

        if (!parts.empty() && parts.back().mLossRule == aRule)
        {
            parts.back().mUnits += aUnits;
        }
        else
        {
            parts.push_back({.mUnits = aUnits, .mLossRule = aRule});
        }
    };

    for (const auto& match : aPool.mMatches)
    {
        if (match.mSale != aSale || isPastHoldingPeriod(match))
        {
            continue;
        }

        const Units blocked =
            match.mGainTicks.numerator() < 0 ? std::min(blockedLeft, match.mUnits) : Units{0};

        blockedLeft -= blocked;
        append(blocked, aBlockedRule);
        append(match.mUnits - blocked, KdvpLossRule::NotBlocked);
    }

    return parts;
}

/// The sales of the year of one pool that are listed under one ISIN and name.
struct ListedSales {
    ListedInstrument mListed;
    std::vector<StatementEventReference> mSales;
};

/// Groups the year's sales of a pool by the ISIN they are listed under, in the order of their first
/// sale. A pool without an ISIN change has one group, under its own ISIN.
std::vector<ListedSales> listedSalesOf(const std::vector<TradeInstrument>& aInstruments,
                                       const FifoIsinResult& aPool,
                                       const std::vector<StatementEventReference>& aYearSales) {
    std::vector<ListedSales> groups;

    for (const StatementEventReference& sale : aYearSales)
    {
        const ListedInstrument listed = listedAsOf(aInstruments, aPool, sale);
        auto group =
            std::find_if(groups.begin(), groups.end(), [&listed](const ListedSales& aGroup) {
                return aGroup.mListed.mIsin == listed.mIsin;
            });

        if (group == groups.end())
        {
            groups.push_back({.mListed = listed});
            group = groups.end() - 1;
        }

        group->mSales.push_back(sale);
    }

    return groups;
}

/// Builds the list of the sales listed under one ISIN of a pool that findBlock did not block. The
/// purchase rows hold only the units those sales use. Units past the holding period get no row.
KdvpInventoryList buildList(const std::vector<TradeInstrument>& aInstruments,
                            std::size_t aInstrumentIndex,
                            const ReportingYearLedger& aLedger,
                            const FifoIsinResult& aPool,
                            const LossEligibilityIsin& aLoss,
                            const ListedSales& aListedSales) {
    // A purchase used only by earlier sales or by sales of another list has no group and gets no
    // row.
    const std::vector<PurchaseGroup> groups = purchaseGroupsOf(aPool, &aListedSales.mSales);

    KdvpInventoryList list{.mIsin = aListedSales.mListed.mIsin,
                           .mName = aListedSales.mListed.mName};
    Units stock = 0;

    for (std::size_t position = 0; position < aLedger.mCapitalEvents.size(); ++position)
    {
        const auto& event = aLedger.mCapitalEvents.at(position);

        if (event.mKind != StatementEventKind::Trade || event.mInstrumentIndex != aInstrumentIndex)
        {
            continue;
        }

        const auto& trade = aInstruments.at(aInstrumentIndex).mTransactions.at(event.mEventIndex);

        if (trade.mTradeSide == TradeSide::Buy)
        {
            for (const auto& group : groups)
            {
                if (group.mPurchaseIndex != event.mEventIndex)
                {
                    continue;
                }

                // Every sale uses only earlier purchases, so the stock never goes below zero.
                // findBlock checked that the unit value fits F4.
                stock += group.mUnits;
                list.mRows.push_back(
                    {.mEntry =
                         KdvpPurchaseRow{
                             .mPurchase = event,
                             .mDate = trade.mMetadata.mTaxDate,
                             .mMethod =
                                 purchaseMethodOf(trade, aListedSales.mListed.mIsin, aPool.mIsin),
                             .mUnits = group.mUnits,
                             .mUnitPrice =
                                 std::get<UnitPrice>(filingUnitPriceOf(group.mUnitValue))},
                     .mStock = stock});
            }
        }
        else if (position >= aLedger.mHistoricalCapitalEventCount &&
                 std::find(aListedSales.mSales.begin(), aListedSales.mSales.end(), event) !=
                     aListedSales.mSales.end())
        {
            const auto* loss = lossOf(aLoss, event);
            const Units blockedUnits = loss != nullptr ? loss->ineligibleUnits() : Units{0};

            // A sale with only units past the holding period has no part and no row.
            for (const auto& part : salePartsOf(aPool, event, blockedUnits, KdvpLossRule::Blocked))
            {
                stock -= part.mUnits;
                list.mRows.push_back({.mEntry = KdvpSaleRow{.mSale = event,
                                                            .mDate = trade.mMetadata.mTaxDate,
                                                            .mUnits = part.mUnits,
                                                            .mUnitPrice = trade.mUnitPrice,
                                                            .mLossRule = part.mLossRule},
                                      .mStock = stock});
            }
        }
    }

    return list;
}

/// The purchase groups of a developer export: the units of the sales of the year that the pool
/// matched, then the units still open when the pool stopped, by purchase and exact unit value.
/// Nothing when a value does not fit F4 or cannot be made.
std::optional<std::vector<PurchaseGroup>> developerGroupsOf(const FifoIsinResult& aPool) {
    auto groups = purchaseGroupsOf(aPool);

    for (const auto& lot : aPool.mOpenLots)
    {
        if (lot.mState.mRemainingUnits <= 0)
        {
            continue;
        }

        auto value = exactLotUnitValue(lot.mState);

        if (!std::holds_alternative<ExactRational>(value))
        {
            return std::nullopt;
        }

        const auto& exact = std::get<ExactRational>(value);
        const auto last =
            std::find_if(groups.rbegin(), groups.rend(), [&lot](const PurchaseGroup& aGroup) {
                return aGroup.mPurchaseIndex == lot.mPurchase.mEventIndex;
            });

        if (last != groups.rend() && last->mUnitValue == exact)
        {
            last->mUnits += lot.mState.mRemainingUnits;
        }
        else
        {
            groups.push_back({.mPurchaseIndex = lot.mPurchase.mEventIndex,
                              .mUnitValue = exact,
                              .mUnits = lot.mState.mRemainingUnits});
        }
    }

    const bool allFit = std::all_of(groups.begin(), groups.end(), [](const PurchaseGroup& aGroup) {
        return std::holds_alternative<UnitPrice>(filingUnitPriceOf(aGroup.mUnitValue));
    });

    if (!allFit)
    {
        return std::nullopt;
    }

    return groups;
}

/// The developer list of an ISIN whose pool stopped at a sale with too few units: normal rows
/// before that sale (purchases also list the units still open there), then every purchase and sale
/// in full with no F10 and F8 as the running total, which may be negative. Nothing when a unit
/// value does not fit. The row rule is in `docs/developer/finance/fifo.md`, "Developer mode".
std::optional<KdvpInventoryList>
buildDeveloperList(const std::vector<TradeInstrument>& aInstruments,
                   std::size_t aInstrumentIndex,
                   const ReportingYearLedger& aLedger,
                   const FifoIsinResult& aPool) {
    const auto groups = developerGroupsOf(aPool);

    if (!groups || aPool.mStatus != FifoIsinStatus::InsufficientUnits || !aPool.mStoppedAt)
    {
        return std::nullopt;
    }

    const auto gap =
        std::find(aLedger.mCapitalEvents.begin(), aLedger.mCapitalEvents.end(), *aPool.mStoppedAt);

    if (gap == aLedger.mCapitalEvents.end())
    {
        return std::nullopt;
    }

    const auto gapPosition = static_cast<std::size_t>(gap - aLedger.mCapitalEvents.begin());

    KdvpInventoryList list{.mIsin = aPool.mIsin, .mName = aPool.mName, .mUnsafe = true};
    Units stock = 0;

    for (std::size_t position = 0; position < aLedger.mCapitalEvents.size(); ++position)
    {
        const auto& event = aLedger.mCapitalEvents.at(position);

        if (event.mKind != StatementEventKind::Trade || event.mInstrumentIndex != aInstrumentIndex)
        {
            continue;
        }

        const auto& trade = aInstruments.at(aInstrumentIndex).mTransactions.at(event.mEventIndex);
        const bool isBuy = trade.mTradeSide == TradeSide::Buy;

        if (position >= gapPosition)
        {
            // The files' own events, in full.
            if (isBuy)
            {
                stock += trade.mUnits;
                list.mRows.push_back(
                    {.mEntry =
                         KdvpPurchaseRow{.mPurchase = event,
                                         .mDate = trade.mMetadata.mTaxDate,
                                         .mMethod =
                                             purchaseMethodOf(trade, aPool.mIsin, aPool.mIsin),
                                         .mUnits = trade.mUnits,
                                         .mUnitPrice = trade.mUnitPrice},
                     .mStock = stock});
            }
            else
            {
                stock -= trade.mUnits;
                list.mRows.push_back({.mEntry = KdvpSaleRow{.mSale = event,
                                                            .mDate = trade.mMetadata.mTaxDate,
                                                            .mUnits = trade.mUnits,
                                                            .mUnitPrice = trade.mUnitPrice,
                                                            .mLossRule = KdvpLossRule::NotAssessed},
                                      .mStock = stock});
            }

            continue;
        }

        if (isBuy)
        {
            for (const auto& group : *groups)
            {
                if (group.mPurchaseIndex != event.mEventIndex)
                {
                    continue;
                }

                stock += group.mUnits;
                list.mRows.push_back(
                    {.mEntry =
                         KdvpPurchaseRow{
                             .mPurchase = event,
                             .mDate = trade.mMetadata.mTaxDate,
                             .mMethod = purchaseMethodOf(trade, aPool.mIsin, aPool.mIsin),
                             .mUnits = group.mUnits,
                             .mUnitPrice =
                                 std::get<UnitPrice>(filingUnitPriceOf(group.mUnitValue))},
                     .mStock = stock});
            }
        }
        else if (position >= aLedger.mHistoricalCapitalEventCount)
        {
            // The loss rule is not run for a stopped pool, so the loss units of a sale before the
            // gap have no F10; a profitable unit has true.
            const auto lossUnits = listedLossUnitsOf(aPool, event);

            for (const auto& part : salePartsOf(aPool, event, lossUnits, KdvpLossRule::NotAssessed))
            {
                stock -= part.mUnits;
                list.mRows.push_back({.mEntry = KdvpSaleRow{.mSale = event,
                                                            .mDate = trade.mMetadata.mTaxDate,
                                                            .mUnits = part.mUnits,
                                                            .mUnitPrice = trade.mUnitPrice,
                                                            .mLossRule = part.mLossRule},
                                      .mStock = stock});
            }
        }
    }

    return list;
}

} // namespace

DeveloperExportCheck CapitalGainsReportBuilder::checkDeveloperExport(
    const ReportingYearLedger& aLedger, const FifoIsinResult& aPool, std::size_t aInstrumentIndex) {
    if (aPool.mStatus != FifoIsinStatus::InsufficientUnits || !aPool.mStoppedAt)
    {
        return DeveloperExportCheck::NotApplicable;
    }

    const auto gap =
        std::find(aLedger.mCapitalEvents.begin(), aLedger.mCapitalEvents.end(), *aPool.mStoppedAt);

    if (gap == aLedger.mCapitalEvents.end())
    {
        return DeveloperExportCheck::NotApplicable;
    }

    // The ledger holds the events up to 31 December, so this is the year's own end.
    const bool actionAfterGap =
        std::any_of(gap, aLedger.mCapitalEvents.end(), [aInstrumentIndex](const auto& aEvent) {
            return aEvent.mKind == StatementEventKind::CorporateAction &&
                   aEvent.mInstrumentIndex == aInstrumentIndex;
        });

    if (actionAfterGap)
    {
        return DeveloperExportCheck::CorporateActionAfterGap;
    }

    if (!developerGroupsOf(aPool))
    {
        return DeveloperExportCheck::UnitValueTooLarge;
    }

    return DeveloperExportCheck::Possible;
}

CapitalGainsBuildResult CapitalGainsReportBuilder::build(const MergedStatement& aStatement,
                                                         const ReportingYearLedger& aLedger,
                                                         const FifoMatchingResult& aFifo,
                                                         const LossEligibilityResult& aLoss,
                                                         const std::vector<Isin>& aExcludedIsins,
                                                         const std::vector<Isin>& aDeveloperIsins) {
    CapitalGainsBuildResult result;
    CapitalGainsReportKDVP report;
    std::vector<KdvpBasisDifference> basisDifferences;
    const auto& instruments = aStatement.mPresentation.mTradeInstruments;
    const auto yearSales = collectSelectedYearSales(instruments, aLedger);

    if (aLoss.mIsins.size() != instruments.size())
    {
        throw std::logic_error("The loss result has another count of ISINs than the instruments.");
    }

    // aFifo.mIsins and aLoss.mIsins follow the instruments, so an index is all three; the ISIN
    // checks below make sure of it.
    for (std::size_t index = 0; index < instruments.size(); ++index)
    {
        // A tax rule or the user already left this instrument out; it is not an excluded ISIN.
        if (yearSales.at(index).empty() || aLedger.isLeftOut(instruments.at(index).mIsin))
        {
            continue;
        }

        const auto& pool = fifoPoolAt(aFifo, instruments, index);
        const auto& loss = aLoss.mIsins.at(index);

        if (loss.mIsin != pool.mIsin)
        {
            throw std::logic_error("The loss result has another ISIN at this place than the "
                                   "instruments.");
        }

        const bool leftOut = std::find(aExcludedIsins.begin(), aExcludedIsins.end(), pool.mIsin) !=
                             aExcludedIsins.end();
        auto blocked = findBlock(pool, loss, yearSales.at(index));

        if (leftOut)
        {
            result.mExcluded.push_back(KdvpExcludedIsin{
                .mIsin = pool.mIsin,
                .mName = pool.mName,
                .mBlockReason = blocked ? std::optional{blocked->mReason} : std::nullopt,
                .mSales = yearSales.at(index)});

            continue;
        }

        const bool isDeveloper =
            std::find(aDeveloperIsins.begin(), aDeveloperIsins.end(), pool.mIsin) !=
            aDeveloperIsins.end();

        if (blocked && isDeveloper)
        {
            // Incomplete history is the one stop that the developer export may pass.
            auto developerList = buildDeveloperList(instruments, index, aLedger, pool);

            if (developerList)
            {
                report.mLists.push_back(std::move(*developerList));
                blocked.reset();

                continue;
            }
        }

        if (blocked)
        {
            result.mBlocked.push_back(std::move(*blocked));

            continue;
        }

        // One list for each ISIN the sales are listed under (two after an ISIN change that follows
        // a sale of the old ISIN).
        for (const ListedSales& listedSales : listedSalesOf(instruments, pool, yearSales.at(index)))
        {
            KdvpInventoryList list =
                buildList(instruments, index, aLedger, pool, loss, listedSales);

            if (!list.mRows.empty())
            {
                const std::vector<KdvpBasisDifference> differences =
                    basisDifferencesOf(pool, index, listedSales.mListed, listedSales.mSales);

                report.mLists.push_back(std::move(list));
                basisDifferences.insert(basisDifferences.end(),
                                        differences.begin(),
                                        differences.end());
            }
        }

        const std::vector<KdvpLongHeldUnits> longHeld =
            collectLongHeldUnits(instruments, pool, yearSales.at(index));

        result.mLongHeld.insert(result.mLongHeld.end(), longHeld.begin(), longHeld.end());
    }

    if (result.mBlocked.empty())
    {
        result.mReport = std::move(report);
        result.mBasisDifferences = std::move(basisDifferences);
    }

    return result;
}

std::vector<ProcessingDiagnostic>
basisDifferenceDiagnostics(const MergedStatement& aStatement,
                           const CapitalGainsBuildResult& aBuilt) {
    std::vector<ProcessingDiagnostic> diagnostics;

    for (const auto& difference : aBuilt.mBasisDifferences)
    {
        const auto& purchase = aStatement.mPresentation.mTradeInstruments
                                   .at(difference.mPurchase.mInstrumentIndex.value())
                                   .mTransactions.at(difference.mPurchase.mEventIndex);
        auto message = makeDiagnosticMessage(MessageKey::XmlBasisRoundingDifference);

        diagnostics.push_back({
            .mSeverity = DiagnosticSeverity::Warning,
            .mCode = ProcessingDiagnosticCode::XmlBasisRoundingDifference,
            .mContext =
                {
                    .mStage = PipelineStage::FifoTax,
                    .mAffectedReports = {ReportType::CapitalGains},
                    .mSources = purchase.mMetadata.mSources,
                    .mTaxDate = purchase.mMetadata.mTaxDate,
                    .mInstrumentName = difference.mName,
                    .mIsin = difference.mIsin,
                },
            .mMessage = std::move(message.mEnglish),
            .mMessageKey = message.mKey,
            .mMessageParams = std::move(message.mParams),
        });
    }

    return diagnostics;
}

} // namespace taxbroker
