#pragma once

#include "taxbroker/diagnostic_messages.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace taxbroker {

enum class DiagnosticSeverity {
    Warning,
    Error,
    Info,
};

/// These values form part of the frontend API contract. Add new values instead of renaming
/// existing ones once a released frontend consumes them.
enum class DiagnosticCode {
    UnknownRowType,
    UnsupportedRowType,
    UnsupportedAssetClass,
    MissingField,
    InvalidValue,
    InconsistentValue,
    TradeAmountMismatch,
    FieldCountMismatch,
    LocalizedNumberFormat,
    InvalidHeader,
    ParseError,
    DuplicateRate,
    MixedRateYears,
    DuplicateRateYear,
    NoRates,
    InputFileTooLarge,
    InputFileOutOfMemory,
};

/// The kind of row a parser diagnostic is about. The application result uses it to decide which
/// reports the diagnostic affects. It is not part of parser JSON v1.
enum class ParsedRowKind {
    Trade,
    CorporateAction,
    Dividend,
    BondInterest,
    BrokerInterest,
    /// An interest row whose subtype could not be established.
    UnknownInterest,
    Benefit,
    PrivateMarket,
    /// A bond maturity row of a bond; the same row of another class has the capital scope.
    BondRedemption,
    /// A tax row that names no instrument, so it cannot be assigned to one payment: the tax may be
    /// on a dividend or on interest.
    IncomeTax,
};

/// Who holds the cash an interest payment is paid on.
enum class CashHolder {
    Broker, ///< A broker only: Doh-Obr.
    Bank,   ///< A bank - the cash is a bank deposit: Doh-DHO.
};

/// A problem that a parser found in one input file, row or field.
struct ParseDiagnostic {
    DiagnosticSeverity mSeverity{DiagnosticSeverity::Error};
    DiagnosticCode mCode{DiagnosticCode::ParseError};
    /// Store only the filename. Exposing a host path is unnecessary for a local browser client.
    std::string mSourceFile;
    /// One-based row of the file (the line for an XML file); none for a diagnostic of the file.
    std::optional<std::size_t> mRowIndex;
    std::optional<std::string> mTransactionId;
    std::optional<std::string> mField;
    /// English sentence for logs, the CLI and developer tools; the frontend uses the key.
    std::string mMessage;
    /// Set for every diagnostic the code emits; empty only in tests that build a bare diagnostic.
    std::optional<MessageKey> mMessageKey;
    std::vector<MessageParam> mMessageParams;
    /// Absent for a diagnostic of a file or a header, of a row of unknown or unsupported type, and
    /// of a record with the wrong field count.
    std::optional<ParsedRowKind> mRowKind;
    /// Who held the cash of a rejected interest row, when the parser knows it; it decides the
    /// interest form the diagnostic affects. Absent when it does not (both interest forms).
    std::optional<CashHolder> mCashHolder;
};

} // namespace taxbroker
