# TaxBrokerReport implementation plan

## Goal

Build a complete, local-first application that imports Trade Republic CSV exports and produces
FURS-compatible XML reports for a selected tax year. Interactive Brokers support will be added
after the Trade Republic workflow is complete.

The processing pipeline must remain broker-neutral after parsing so that adding another broker
requires a new parser and broker-specific validation, without changing merging, tax processing,
XML generation, the API, or the frontend.

## MVP scope

The first complete version supports:

- one or more Trade Republic CSV files;
- overlapping exports from the same broker;
- deterministic merging and duplicate detection;
- historical FIFO processing across all supplied data;
- corporate actions that affect FIFO inventory;
- selection of any requested reporting tax year;
- capital-gains, dividend, bank-deposit-interest, and other-interest reports, including ordinary
  bond coupons;
- standalone FURS-compatible XML generation;
- structured diagnostics returned to the frontend;
- a local backend and browser frontend; and
- downloading each successfully generated XML file.

IBKR parsing and performance optimizations are not required to complete this MVP. Plan the
broker-neutral other-interest model and Doh-Obr generator now, including ordinary bond coupons,
using synthetic fixtures when a live export is unavailable. Slovenian retail government bonds
and their special interest treatment are outside the current TR/IBKR import scope.

## Architectural principles

### Broker-neutral pipeline

Broker parsers convert source files into a common domain model. Every later stage operates only on
that common model:

```text
Broker CSV files
    -> broker parsers
    -> parsed statements
    -> deterministic merge and deduplication
    -> chronological ledger through the selected year
    -> corporate-action and FIFO processing
    -> selected-year report models
    -> FURS XML files
    -> local API and frontend
```

### Standalone replacement for the legacy project

The legacy project is a behavioral reference for established calculations and XML that has been
accepted by eDavki. All required behavior must be ported into the new implementation.

The new application must not have a runtime, build, packaging, or data dependency on the legacy
project. Tests and documentation in the new application must preserve the required behavior so the
legacy tree could be deleted. It is deleted from `main`: the earlier Qt application, with its
code and documentation, stays on the
[main-legacy branch](https://github.com/TheCodeFighter/TaxBrokerReport/tree/main-legacy) as a
behavioral reference only.

### Correctness before concurrency

Merging, tax processing, and XML generation are deterministic and single-threaded unless profiling
later proves that an additional optimization is necessary. Initial concurrency is limited to
parsing independent input files.

## Domain model changes

Each imported event must retain enough information for tax reporting, deterministic ordering,
duplicate handling, and user-facing diagnostics.

Retain:

- the calendar date used for tax reporting;
- the complete source timestamp when the broker supplies one;
- the broker;
- the source filename, without exposing an absolute path;
- a run-local source ID derived from file request order, so equal filenames remain distinguishable;
- the source CSV row;
- the broker transaction ID; and
- a stable input sequence.

The timestamp may be optional because not every future broker is guaranteed to provide one. Stable
ordering must therefore have a documented fallback based on source details and input sequence.
Timezone parsing and normalization must not change the broker-provided tax date.

Monetary values, quantities, exchange rates, and corporate-action ratios remain fixed-point values.
Rounding is performed only at the processing or output boundary defined by the applicable rule.

## Diagnostics

The existing parser diagnostics remain a stable frontend contract. Introduce a broader application
result for diagnostics produced by later pipeline stages. The complete contract is defined in
[`diagnostics.md`](diagnostics.md).

Diagnostics must identify their stage, such as:

- parsing;
- merging and duplicate detection;
- historical-data validation;
- corporate-action processing;
- FIFO and tax processing; or
- XML generation.

Where available, diagnostics include broker, source filename, source row, transaction ID, and field
name. They must not expose absolute paths or duplicate sensitive raw financial values.

Warnings allow processing to continue. Errors have an explicit scope. Each capital-gains, dividend,
bank-deposit-interest, and other-interest result is independently `generated`, `no_data`,
`needs_input`, or `failed`.
For safely isolatable capital errors, one request lists every affected ISIN. The user either
excludes all listed ISINs or fails the capital-gains report. The result records that choice and
lists every excluded ISIN, while valid dividend or interest XML files can still be generated. The
API returns both successful outputs and all diagnostics so the frontend can explain exclusions and
partial success. Doh-DHO and Doh-Obr have independent status and failure scope. Ordinary bond
coupons and broker cash interest have separate subtypes but share the Doh-Obr output.

Safely isolated Doh-Div ISIN errors (a dividend without a rate, an amount that does not fit) use a
separate `dividends_failure_resolution_required` request with the same two choices and the same
rules, for Doh-Div only.

Safely isolated Doh-Obr ISIN errors use a separate
`other_interest_failure_resolution_required` request: exclude all listed ISINs' income from
Doh-Obr or fail that form. Before the answer it is `needs_input`; exclusion keeps valid remaining
income and records the full exclusion list, or returns `no_data` if empty. The choice and
`excludedInvestments` belong to `otherInterest` and never remove rows from another form.
Non-isolatable errors and final XML failures retain their normal scope.

The application result also carries structured requests for missing user decisions. When a Trade
Republic split row has no verified ratio, the frontend asks for the number of new shares and old
shares from the broker's announcement. The backend validates the ratio and never infers it from an
undocumented decimal value.

The same result carries revision-bound corporate-action identity, quantity-correction,
loss-eligibility, tax-classification and missing-income-detail requests. Action records for one
ISIN from different sources within one calendar year always produce a potential-mismatch warning.
One identified action adjusts all brokers' lots once; grouping by year never deduplicates actions.
Explicit category exclusions remain visible separately from per-report failed-ISIN exclusions.

Exclusions affect report rows while preserving evidence needed for other loss checks. Unresolved
dependencies remain structured loss requests, including dependencies on an excluded instrument.
Apply corporate-action source warnings to relevant following-January loss-analysis events too.

The same result carries missing exchange-rate requests grouped by currency and tax date. Official
Banka Slovenije input is the default and is reused for that exact pair across the current run. A
broker-rate fallback requires a prominent explicit warning and remains event-specific. This
request is not available yet: a missing rate blocks the reports that need it, and the user loads the
ECB file of that year or leaves the investment or payment out.

## Multi-file merging

Implement merging as a deterministic, single-threaded operation.

The merge contract must define and test:

- instrument grouping by ISIN;
- aggregation of events from multiple files;
- exact duplicates from overlapping exports;
- conflicting events that share the same broker and transaction ID;
- transaction-ID scope by broker;
- conflicting instrument names or asset classes;
- stable ordering of events with equal dates or timestamps;
- preservation of source references; and
- deterministic diagnostic and output ordering regardless of parser completion order.

The merger creates a combined chronological ledger but does not calculate tax or resolve the effect
of corporate actions on FIFO inventory. Those operations require historical position state and
belong to the following processing stage.

## Reporting-year preparation

The user can select any reporting tax year. Processing must not assume a particular calendar year.

For selected year `Y`:

- exclude events after December 31 of `Y` from its FIFO ledger and report output;
- retain a separate analysis view for loss checks spanning preceding December and following
  January, without changing the year-end FIFO position;
- process all supplied trades before `Y`, including both acquisitions and disposals, because they
  establish the opening FIFO inventory;
- process all relevant corporate actions through December 31 of `Y`;
- process events during `Y` chronologically; and
- include only reportable outcomes belonging to `Y` in the generated report models.

Filtering must therefore occur at the ledger/output stages, not by discarding all rows outside the
selected year immediately after parsing.

The boundary processor's ownership, candidate views and explicit invalid-year result are defined
in [`architecture.md`](architecture.md#reporting-year-preparation-contract). Valid empty years
succeed; once blocking problems are resolved, a year without reportable capital sales returns
capital `no_data` and a clear explanation that Doh-KDVP is not needed from the supplied data.
Final report statuses and GUI presentation are integrated later.

If a disposal cannot be matched because acquisition history is missing, produce a structured
incomplete-history error. In normal mode, identify the investment by name and ISIN and require user
confirmation before excluding every listed unsafe ISIN; the other normal choice is to generate no
capital-gains XML. Developer mode may include known incomplete data only after one explicit confirmation that
shows the warning, every affected name and ISIN and the risk. Neither mode may invent a cost basis.

## Tax processing rules

Document and implement the following rules before considering the processor complete:

- FIFO inventory spans all brokers and accounts for the same instrument;
- corporate actions are applied at their chronological position while historical inventory is
  built;
- conversion into the required reporting currency uses explicit fixed-point rules;
- rounding precision, stage, and direction are explicit and tested;
- broker fees remain preserved in imported data but are not added as separately claimed costs in
  FURS calculations because the applicable FURS deduction is handled by FURS; and
- incomplete or contradictory history produces structured errors.

Loss eligibility must allocate replacement quantities chronologically, distinguish partially
eligible losses, and populate the XML eligibility field explicitly. Missing coverage or external
activity requires a structured decision. Preserve exact lot basis through partial sales and splits;
accept bounded, documented rounding adjustments with a cumulative absolute impact below EUR 0.01
per ISIN/run. Corrections are run-local overlays that rebuild affected history. Developer output
has a separate, deterministic known-source-event export and cannot bypass other errors.

Detailed, source-backed rules belong in `docs/developer/finance/fifo.md`, `docs/developer/finance/tax_rules.md`, and
`docs/developer/finance/calculations.md`. Legacy behavior can be used as a tested reference, but the new
implementation and tests must state the rules explicitly.

### Payer reference data and income-tax relief

Ship payer reference data as standalone offline resources: payers, relief statements and broker
payers, converted from the MIT-licensed `ib-edavki` project into the CSV files described in
[`reference_data.md`](../finance/reference_data.md), with provenance. A Slovenian-company list will be added
next to them. Every payer row has an ISIN, so one row serves every broker; the payers whose ISIN
is not certain wait in a separate file that the app does not read. A missing entry gives an
income row with empty payer facts and a warning, so catalogue coverage never decides whether an income is taxable.

Use exact identifiers to prefill verified payer metadata and relevant treaty references. A
dividend payer with the residence country `SI` is a Slovenian company that deducts the final
tax itself, so that dividend is excluded with `slovenian_tax_settled`, without payment evidence.
A coupon of such an issuer is reported in Doh-Obr, because the payer does not withhold on listed
bonds.
For foreign-tax relief, preserve gross income and actual foreign tax, distinguish a credit from
a treaty exemption, and list the required filing evidence. A list match does not grant relief.
Implement the missing/conflicting-information flow, source-revision invalidation and synthetic
scenarios specified in `tax_rules.md`; loading the files into the app remains a tracked
implementation task.

## Final report models

Tax processing produces broker-neutral report structures rather than writing XML directly. Define
separate models for:

- capital gains;
- dividends;
- bank-deposit interest;
- other interest, with broker-cash and ordinary-bond-coupon subtypes; and
- shared taxpayer and reporting metadata.

These structures form the boundary between tax calculations and XML serialization. They must not
contain CSV-specific or frontend-specific fields. Income models retain payer and source countries,
gross income, foreign tax and form-specific grouping. Date-specific classification and the shared
bank-interest allowance are applied before XML generation. A total at or below the
threshold asks one yes/no question about other banks; the user adds those banks in eDavki.

Income models also retain the foreign tax, applicable confirmed treaty claims and catalogue
provenance. A dividend of a Slovenian payer (it deducts the tax itself) is visibly excluded
without removing capital trades in that issuer. XML exports include the required foreign-tax and
claim fields; the download view explains which supporting evidence still needs attaching in eDavki.

## XML generation

Port the established behavior from the legacy implementation into standalone generators in the new
backend. Do not call or link legacy code. Doh-DHO is the bank-deposit form available in the legacy
reference. Doh-Obr is new work for broker cash interest and ordinary bond coupons; confirm its
schema and interest-type codes from official instructions. Use one result per form, not one per
broker or income subtype. Copy necessary official schemas into standalone resources so checks do
not depend on the legacy tree. Track real bond-export and eDavki verification separately from
synthetic tests when no live example exists; eDavki draft imports are recorded in
[`verification.md`](../finance/verification.md).

Verify each generated report with:

- golden XML fixtures derived from known-good behavior;
- the applicable FURS XSD;
- exact fixed-point formatting and rounding tests;
- XML escaping and non-ASCII text tests;
- optional and empty-value cases;
- multiple instruments and transactions; and
- isolated failures for all four form outputs, including independent Doh-DHO and Doh-Obr failures.

Verify Doh-Obr's explicit ISIN exclusion/failure flow, including preservation of unaffected bond
coupons and broker cash interest, all-excluded `no_data`, stale answers, visible excluded ISINs and
independence from capital-gains exclusions. Final XML failures cannot use this exclusion flow.

A failure in one generator blocks only its affected XML file and is returned through the
structured result defined in [`diagnostics.md`](diagnostics.md). Other valid report files remain
available.

## Backend application service and API

Before implementing the frontend, connect the full backend behind one application-level operation.
Its conceptual input is:

- input files;
- selected reporting year; and
- taxpayer and report metadata.

Its result contains:

- parse and processing diagnostics;
- structured, revision-bound requests for missing official rates, action identity/ratios,
  quantity correction, loss eligibility, classification and income details;
- explicit classification exclusions, recorded corrections and reconciliation totals;
- qualifying bank-interest totals and the other-bank reminder;
- informational fee totals by broker and original currency, with complete broker-rate EUR totals
  where available;
- status for each report type; and
- every successfully generated XML document.

The request type (`ApplicationRequest`), the result facts of a run summary (investments, used
rates, income rows with their provenance and filing evidence, deposit interest against the
allowance, corrections and reconciliation, data sources) and the operation itself exist: an
`ApplicationRun` (`taxbroker_service`) loads the supplied files, parses, merges, prepares the year
and calculates every report and its XML in a decision session. The command line reads the files
into the request, asks the questions, writes the files and prints the summary. The fee and benefit
summaries are in the result. The developer export of incomplete history is in the service and the command line. The
exchange-rate request comes with its own task; until it exists, a missing rate blocks the reports
that need it.

The result and its JSON boundary follow [`diagnostics.md`](diagnostics.md), including deterministic
diagnostic ordering, safe source-row locations, independent report status, and partial success.

This operation was exercised through unit and integration tests before it was exposed through the
local HTTP API. The API (`POST /api/run`, `GET /api/run`, answers, deleting answers and the XML
downloads, see [`architecture.md`](architecture.md), "Local HTTP API") serializes the application
result but does not contain parsing, tax, or XML business logic.

The security rules of the local service (loopback bind, a one-time browser link and a session
cookie, `Host` and `Origin` checks, no CORS, security headers, uploads in memory) are in
[`architecture.md`](architecture.md), "Local service security". They hold before any endpoint
accepts files.

## Frontend

Build the minimum usable local frontend against the tested API contract, with the stack of
[`architecture.md`](architecture.md), "Frontend" (Preact, TypeScript and Vite, embedded in the
server). It must allow the user to:

- select one or more broker files;
- select the reporting tax year;
- enter required taxpayer and report metadata;
- resolve action identity and ratios for the complete ISIN pool;
- see potential corporate-action mismatches across different sources in the same year;
- confirm source corrections and see their recorded quantity and EUR impact;
- confirm loss-check coverage across reporting-year boundaries and declare external activity;
- classify unknown instruments or explicitly exclude them, with a list of missing fields;
- independently choose exclusion of all listed failed ISINs or failure for Doh-KDVP, Doh-Div and
  Doh-Obr, and see each form's exclusions beside its download;
- review company/ETF payer suggestions, resolve withholding and treaty-claim facts, and see the
  evidence required for foreign-tax relief and any settled-Slovenian-tax exclusions;
- see which investments with a sale in the year are in the Doh-KDVP form, blocked or left out;
- see separate bank-deposit, broker-cash and ordinary-bond-interest summaries;
- see the bank-interest allowance reminder and answer the yes/no question about the interest of
  other banks (the app takes no amount; the user adds those banks in eDavki);
- enter each missing official Banka Slovenije rate once per currency and date;
- choose a broker-rate fallback only after a prominent warning;
- start processing;
- see warnings and errors with useful source locations;
- see selected-year fees and benefits by broker and original currency, with EUR totals only when
  complete and without any rate prompt for fees;
- read decimal numbers in the format of the page language (decimal comma in Slovenian, point in
  English);
- understand which report files succeeded or failed; and
- download every successfully generated XML file.

Additional visual polish and convenience features follow only after this end-to-end workflow works.

## Concurrency

Concurrency is bounded and limited to parsing multiple independent files; the single-threaded full
pipeline came first and stays the reference.

- Submit independent files to a bounded worker pool.
- Each parser returns an owned result without shared mutable state.
- Collect results in stable input-file order rather than task-completion order.
- Perform merging deterministically on one thread.
- Keep diagnostics and final output ordering identical between sequential and concurrent parsing.
- Measure performance and avoid creating more work than the number of files or configured workers.

Built: the parsers of a run can take their files from a pool (the calling thread is one of the
workers; the limit is `ApplicationRunOptions`, bounded also by the file count and the hardware
threads). The default limit is 4 on Windows and 1 on Linux and macOS: one file at a time on the
calling thread, no thread. One file starts no thread at any limit. The pool is off by default on
Linux and macOS because it was measured slower or not clearly faster there (below).
`TBR_PARSE_WORKERS` (a whole number from 1 to 16) sets the limit of the command and the server
without a rebuild; any other value keeps the default and logs a warning.
A parser that throws what it does not handle leaves one file-level `parse_error` for its file
(key `parse_error.internal`) that fails every form; the other files' results are kept, and the
run does not crash. The Trade Republic parser copies the
file text, so with a limit of 4, up to 4 files are held twice in memory at the peak.

Checked: `ParseModeEquivalenceTest` runs the same files and answers with one worker in request
order, one worker in reverse order, four workers in reverse order and eight workers interleaved,
and the result JSON (sources, diagnostics, requests, decisions, exclusions, summaries), the four
XML files and the question text are identical; an answer given in one mode is used in the other.
Measured with a limit of 4 (`docs/developer/development/development.md`, "Performance"): the same forms in both modes;
no cost for small files or one file; four files of 50,000 rows are about 15% slower on the pool
than one after the other, so the default is 1 on Linux and stays 1: real exports are small (the
eight manual files parse in about 3 ms), so a faster pool would save little. The likely cause is
the allocator of the static musl build, which serialises the parsers' allocations. Windows and
macOS use their system allocators and were measured on the CI runners with the same four files:
on Windows the pool was about 16% faster in all three rounds, so its default is 4; on macOS it was
faster in two rounds and slower in one, never by 10% in every round, so its default stays 1. The
forms were identical on both.

Do not divide merging into concurrent jobs by trades, dividends, corporate actions, and interest.
Trades and corporate actions are state-dependent, while the expected workload for independent
income collections does not justify synchronization and nondeterministic error handling.

## IBKR extension

Add Interactive Brokers only after the Trade Republic application is complete.

Interactive Brokers exports contain derivatives and margin (*izvedeni finančni instrumenti*,
*finančni vzvodi*: options, futures, CFDs, leveraged products, margin interest), which Trade
Republic does not. They are not supported, for any broker: the rows are left out of every form,
the user gets one warning per broker and run that the files hold one or more such rows, that they
are not reported and are filed in Doh-IFI outside the app, and they never block a form or raise a
question.

The export contract (an Activity Flex Query as XML, its elements, attributes and rules) is in
`architecture.md`, "Interactive Brokers export contract". The row kinds and forms are in
`tax_rules.md`, "IBKR row kinds and forms".

The IBKR work consists of:

1. obtaining privacy-safe examples that define the actual export contract;
2. creating comprehensive synthetic fixtures;
3. implementing broker-specific parsing and validation;
4. mapping IBKR data into the existing common domain model; and
5. running the unchanged merge, tax, XML, API, and frontend pipeline against mixed-broker tests.

If downstream components require broker-specific changes during this phase, treat that as an
architecture problem and first determine whether the common domain model is missing a genuine
broker-neutral concept.

## Implementation sequence

1. Define the detailed Trade Republic MVP completion criteria.
2. Extend the event model with source timestamp, broker, filename, row, transaction ID, and stable
   sequence while retaining the tax date.
3. Document FIFO, corporate-action, conversion, rounding, fee, and incomplete-history rules.
4. Define pipeline-level diagnostics and partial-success behavior.
5. Implement and test deterministic multi-file merging and deduplication.
6. Implement the chronological ledger limited by the selected reporting year's end.
7. Apply historical corporate actions and build cross-broker FIFO state.
8. Produce selected-year capital-gains, dividend, bank-deposit and other-interest report models.
9. Port standalone XML generation from verified legacy behavior.
10. Add golden-output, XSD-validation, boundary, and failure-isolation tests.
11. Connect the complete backend through one application-service operation.
12. Add full-pipeline integration tests without a frontend.
13. Expose the application service through the local API.
14. Build the minimum usable frontend and connect it to the API.
15. Package and test the complete local application.
16. Add bounded concurrent parsing while preserving deterministic results.
17. Define and implement the IBKR parser from privacy-safe fixtures.
18. Verify mixed-broker FIFO and reports through the unchanged downstream pipeline.

## MVP completion criteria

The Trade Republic MVP is complete when:

- multiple overlapping TR exports can be imported without double-counting;
- results are deterministic across repeated runs;
- selected-year processing uses all supplied relevant history and excludes later events;
- corporate actions and FIFO inventory produce tested outcomes;
- incomplete history is visible in the frontend, and affected ISINs can be explicitly excluded
  without blocking unrelated reports;
- Doh-KDVP, Doh-Div and Doh-DHO match verified reference behavior and their applicable schemas;
- Doh-Obr, including ordinary bond coupons, follows official instructions and validates using
  synthetic fixtures, with unavailable live-example verification explicitly tracked;
- isolated Doh-Obr ISIN errors require an explicit exclusion/failure choice, preserve unrelated
  income and reports, and expose the excluded ISINs and reasons;
- loss eligibility includes adjacent-year and quantitative scenarios;
- corporate actions apply once across brokers and show same-year source-mismatch warnings;
- rounding corrections, classifications, income details and external bank interest have explicit
  structured decisions, with recorded exclusions and adjustment budgets;
- the complete backend pipeline is covered by integration tests;
- the local frontend can run the pipeline and download successful files; and
- the new application has no dependency on the legacy project.
