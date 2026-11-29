#include "../support/kdvp_row_fifo.hpp"
#include "../support/log_capture.hpp"
#include "../support/test_environment.hpp"
#include "../support/xsd_validation.hpp"
#include "cli/report_command.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {
using taxbroker::cli::kExitBlocked;
using taxbroker::cli::kExitFailure;
using taxbroker::cli::kExitSuccess;
using taxbroker::cli::runCli;
using taxbroker::test::expectValidForKdvpSchemas;
using taxbroker::test::fifoOverKdvpRows;

struct CliRun {
    int mExitCode{};
    std::string mOut;
    std::string mErr;
};

/// A temporary folder for the input files of one test, with `out` as the output folder.
class TemporaryCliFolder {
  public:
    TemporaryCliFolder() {
        const auto token = std::chrono::steady_clock::now().time_since_epoch().count();
        mDirectory = std::filesystem::temp_directory_path() /
                     ("taxbroker_cli_synthetic_" + std::to_string(token));

        if (!std::filesystem::create_directory(mDirectory))
        {
            throw std::runtime_error{"Unable to create the synthetic CLI directory"};
        }
    }

    TemporaryCliFolder(const TemporaryCliFolder&) = delete;
    TemporaryCliFolder& operator=(const TemporaryCliFolder&) = delete;

    ~TemporaryCliFolder() {
        std::error_code error;
        std::filesystem::remove_all(mDirectory, error);
    }

    /// Writes the Trade Republic header and exactly the rows supplied by the test.
    [[nodiscard]] std::string writeCsv(std::string_view aName,
                                       std::initializer_list<std::string_view> aRows) const {
        std::string text =
            "datetime,date,account_type,category,type,asset_class,name,symbol,shares,price,"
            "amount,fee,tax,currency,original_amount,original_currency,fx_rate,description,"
            "transaction_id,counterparty_name,counterparty_iban,payment_reference,mcc_code\n";

        for (const auto row : aRows)
        {
            text += std::string{row} + '\n';
        }

        return writeText(aName, text);
    }

    [[nodiscard]] std::string writeText(std::string_view aName, std::string_view aText) const {
        const auto path = mDirectory / aName;
        std::ofstream output{path, std::ios::binary};

        output << aText;
        output.close();

        if (!output)
        {
            throw std::runtime_error{"Unable to write a synthetic CLI file"};
        }

        return path.string();
    }

    [[nodiscard]] std::string outputDirectory() const {
        return (mDirectory / "out").string();
    }

    [[nodiscard]] bool hasOutput(std::string_view aName) const {
        return std::filesystem::exists(mDirectory / "out" / aName);
    }

    [[nodiscard]] std::string readOutput(std::string_view aName) const {
        std::ifstream input{mDirectory / "out" / aName, std::ios::binary};

        return std::string{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
    }

    /// The names in a subfolder ("" for the folder itself), sorted.
    [[nodiscard]] std::vector<std::string> fileNames(std::string_view aSubfolder) const {
        std::vector<std::string> names;

        for (const auto& entry : std::filesystem::directory_iterator{mDirectory / aSubfolder})
        {
            names.push_back(entry.path().filename().string());
        }

        std::sort(names.begin(), names.end());

        return names;
    }

  private:
    std::filesystem::path mDirectory;
};

/// Runs the command with aInput as what the user types; without it the input ends at once.
CliRun run(const std::vector<std::string>& aArguments, std::string_view aInput = "") {
    std::istringstream in{std::string{aInput}};
    std::ostringstream out;
    std::ostringstream err;

    const int exitCode = runCli(aArguments, in, out, err);

    return CliRun{exitCode, out.str(), err.str()};
}

bool contains(const std::string& aText, std::string_view aPart) {
    return aText.find(aPart) != std::string::npos;
}

constexpr std::string_view kTaxpayer = R"({"taxNumber": "12345679", "isResident": true})";

TEST(CliReportIntegrationTest, TwoFilesWriteTheGoldenXmlAndSummary2024) {
    // Example "one sale uses two purchases" in tax_rules.md, with the purchases and the sale in
    // two files.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto purchases = folder.writeCsv(
        "purchases.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-02-10T09:00:00Z,2024-02-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,20,20,-400,,,EUR,,,,,synthetic-buy-2,,,,)",
        });
    const auto sales = folder.writeCsv(
        "sales.csv",
        {
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-15,30,450,,,EUR,,,,,synthetic-sell,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             purchases,
                             sales});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(result.mErr.empty());

    const std::string expectedSummary = R"(TaxBrokerReport 2024 (original return)
Input files: 2
  source-0001 purchases.csv
  source-0002 sales.csv
Reference data: built-in (ib-edavki 22220f5)
ECB rate files: built-in 2016 to 2025

Forms:
  Capital gains (Doh-KDVP): generated, written to Doh-KDVP_2024.xml
  Dividends (Doh-Div): no data, no dividend to report in 2024
  Bank-deposit interest (Doh-DHO): no data, no bank-deposit interest to report in 2024
  Other interest (Doh-Obr): no data, no cash interest or bond coupon to report in 2024

Investments with a sale in 2024: 1
  XX0000000001 Synthetic Share: listed, 1 sale, 15.0000 units

Units past the holding period (tax free, not in the XML): 0

Fees in 2024 (information only, not in any form): none
Benefits in 2024 (information only, not in any form): none

Approximate tax for 2024 (information only, FURS makes the real assessment):
  Capital gains: 60.88 EUR
  Total: 60.88 EUR

Private-market events skipped (only a cash amount, no units): 0

Doh-KDVP errors: 0

Doh-KDVP warnings: 0
)";

    EXPECT_EQ(result.mOut, expectedSummary);
    EXPECT_EQ(folder.readOutput("summary_2024.txt"), expectedSummary);
    // Both files were written under a temporary name first and then renamed.
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml.tmp"));
    EXPECT_FALSE(folder.hasOutput("summary_2024.txt.tmp"));

    const auto xml = folder.readOutput("Doh-KDVP_2024.xml");

    // Row 1 lists only the 5 units of the 20 @ 20 purchase that the sale uses. F8 is the running
    // stock of the listed rows: 10, 10 + 5 = 15, 15 - 15 = 0.
    EXPECT_EQ(xml, R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Envelope xmlns="http://edavki.durs.si/Documents/Schemas/Doh_KDVP_9.xsd" xmlns:edp="http://edavki.durs.si/Documents/Schemas/EDP-Common-1.xsd">
  <edp:Header>
    <edp:taxpayer>
      <edp:taxNumber>12345679</edp:taxNumber>
      <edp:taxpayerType>FO</edp:taxpayerType>
      <edp:resident>true</edp:resident>
    </edp:taxpayer>
    <edp:Workflow>
      <edp:DocumentWorkflowID>O</edp:DocumentWorkflowID>
      <edp:DocumentWorkflowName>Original</edp:DocumentWorkflowName>
    </edp:Workflow>
  </edp:Header>
  <edp:Signatures />
  <body>
    <edp:bodyContent />
    <Doh_KDVP>
      <KDVP>
        <DocumentWorkflowID>O</DocumentWorkflowID>
        <DocumentWorkflowName>Original</DocumentWorkflowName>
        <Year>2024</Year>
        <PeriodStart>2024-01-01</PeriodStart>
        <PeriodEnd>2024-12-31</PeriodEnd>
        <IsResident>true</IsResident>
        <SecurityCount>1</SecurityCount>
        <SecurityShortCount>0</SecurityShortCount>
        <SecurityWithContractCount>0</SecurityWithContractCount>
        <SecurityWithContractShortCount>0</SecurityWithContractShortCount>
        <ShareCount>0</ShareCount>
      </KDVP>
      <KDVPItem>
        <ItemID>1</ItemID>
        <InventoryListType>PLVP</InventoryListType>
        <Securities>
          <ISIN>XX0000000001</ISIN>
          <Name>Synthetic Share</Name>
          <IsFond>false</IsFond>
          <Row>
            <ID>0</ID>
            <Purchase>
              <F1>2024-01-10</F1>
              <F2>B</F2>
              <F3>10.0000</F3>
              <F4>10.0000</F4>
              <F5>0.0000</F5>
            </Purchase>
            <F8>10.0000</F8>
          </Row>
          <Row>
            <ID>1</ID>
            <Purchase>
              <F1>2024-02-10</F1>
              <F2>B</F2>
              <F3>5.0000</F3>
              <F4>20.0000</F4>
              <F5>0.0000</F5>
            </Purchase>
            <F8>15.0000</F8>
          </Row>
          <Row>
            <ID>2</ID>
            <Sale>
              <F6>2024-03-10</F6>
              <F7>15.0000</F7>
              <F9>30.0000</F9>
              <F10>true</F10>
            </Sale>
            <F8>0.0000</F8>
          </Row>
        </Securities>
      </KDVPItem>
    </Doh_KDVP>
  </body>
</Envelope>
)xml");

    expectValidForKdvpSchemas(xml);

    const auto fifoLists = fifoOverKdvpRows(xml);

    ASSERT_EQ(fifoLists.size(), 1U);

    const auto& fifoList = fifoLists.at(0);

    EXPECT_EQ(fifoList.mIsin, "XX0000000001");
    EXPECT_TRUE(fifoList.mProblems.empty());
    // F8: 10, 10 + 5 = 15, 15 - 15 = 0.
    EXPECT_EQ(fifoList.mWrittenF8, (std::vector<std::string>{"10", "15", "0"}));
    EXPECT_EQ(fifoList.mCountedF8, (std::vector<std::string>{"10", "15", "0"}));
    // 15 x 30 - (10 x 10 + 5 x 20) = 450 - 200 = 250.
    EXPECT_EQ(fifoList.mSaleGains, (std::vector<std::string>{"250"}));
}

/// Sets an environment variable for the life of the object, also when a test fails early.
class ScopedEnvironment {
  public:
    ScopedEnvironment(std::string_view aName, std::string_view aValue) : mName(aName) {
        taxbroker::test::setTestEnvironment(aName, aValue);
    }

    ScopedEnvironment(const ScopedEnvironment&) = delete;
    ScopedEnvironment& operator=(const ScopedEnvironment&) = delete;

    ~ScopedEnvironment() {
        taxbroker::test::unsetTestEnvironment(mName);
    }

  private:
    std::string mName;
};

TEST(CliReportIntegrationTest, TheParseWorkersVariableReachesTheRunAndKeepsTheForm2024) {
    // The files and the sale of the golden test above; the variable allows 4 parse workers.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto purchases = folder.writeCsv(
        "purchases.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-02-10T09:00:00Z,2024-02-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,20,20,-400,,,EUR,,,,,synthetic-buy-2,,,,)",
        });
    const auto sales = folder.writeCsv(
        "sales.csv",
        {
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-15,30,450,,,EUR,,,,,synthetic-sell,,,,)",
        });

    const ScopedEnvironment workers("TBR_PARSE_WORKERS", "4");
    const taxbroker::LogCapture log;

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             purchases,
                             sales});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(result.mErr.empty());

    // The limit of the variable, not the default 1, reached the run (the workers used also depend
    // on the hardware threads, so only the limit is checked).
    EXPECT_EQ(log.count("of limit 4, files 2"), 1U);

    const auto xml = folder.readOutput("Doh-KDVP_2024.xml");

    // The same form as the golden test: row 1 lists only the 5 units of the 20 @ 20 purchase that
    // the sale uses; F8 is 10, 10 + 5 = 15, 15 - 15 = 0.
    EXPECT_EQ(xml, R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Envelope xmlns="http://edavki.durs.si/Documents/Schemas/Doh_KDVP_9.xsd" xmlns:edp="http://edavki.durs.si/Documents/Schemas/EDP-Common-1.xsd">
  <edp:Header>
    <edp:taxpayer>
      <edp:taxNumber>12345679</edp:taxNumber>
      <edp:taxpayerType>FO</edp:taxpayerType>
      <edp:resident>true</edp:resident>
    </edp:taxpayer>
    <edp:Workflow>
      <edp:DocumentWorkflowID>O</edp:DocumentWorkflowID>
      <edp:DocumentWorkflowName>Original</edp:DocumentWorkflowName>
    </edp:Workflow>
  </edp:Header>
  <edp:Signatures />
  <body>
    <edp:bodyContent />
    <Doh_KDVP>
      <KDVP>
        <DocumentWorkflowID>O</DocumentWorkflowID>
        <DocumentWorkflowName>Original</DocumentWorkflowName>
        <Year>2024</Year>
        <PeriodStart>2024-01-01</PeriodStart>
        <PeriodEnd>2024-12-31</PeriodEnd>
        <IsResident>true</IsResident>
        <SecurityCount>1</SecurityCount>
        <SecurityShortCount>0</SecurityShortCount>
        <SecurityWithContractCount>0</SecurityWithContractCount>
        <SecurityWithContractShortCount>0</SecurityWithContractShortCount>
        <ShareCount>0</ShareCount>
      </KDVP>
      <KDVPItem>
        <ItemID>1</ItemID>
        <InventoryListType>PLVP</InventoryListType>
        <Securities>
          <ISIN>XX0000000001</ISIN>
          <Name>Synthetic Share</Name>
          <IsFond>false</IsFond>
          <Row>
            <ID>0</ID>
            <Purchase>
              <F1>2024-01-10</F1>
              <F2>B</F2>
              <F3>10.0000</F3>
              <F4>10.0000</F4>
              <F5>0.0000</F5>
            </Purchase>
            <F8>10.0000</F8>
          </Row>
          <Row>
            <ID>1</ID>
            <Purchase>
              <F1>2024-02-10</F1>
              <F2>B</F2>
              <F3>5.0000</F3>
              <F4>20.0000</F4>
              <F5>0.0000</F5>
            </Purchase>
            <F8>15.0000</F8>
          </Row>
          <Row>
            <ID>2</ID>
            <Sale>
              <F6>2024-03-10</F6>
              <F7>15.0000</F7>
              <F9>30.0000</F9>
              <F10>true</F10>
            </Sale>
            <F8>0.0000</F8>
          </Row>
        </Securities>
      </KDVPItem>
    </Doh_KDVP>
  </body>
</Envelope>
)xml");
}

TEST(CliReportIntegrationTest, SelfReportWritesWorkflowCodeI) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--self-report",
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut, "TaxBrokerReport 2024 (self-report)\n"));

    const auto xml = folder.readOutput("Doh-KDVP_2024.xml");

    EXPECT_TRUE(contains(xml, "<edp:DocumentWorkflowID>I</edp:DocumentWorkflowID>"));
    EXPECT_TRUE(contains(xml, "<edp:DocumentWorkflowName>SamoPrijava</edp:DocumentWorkflowName>"));
    EXPECT_TRUE(contains(xml, "<DocumentWorkflowID>I</DocumentWorkflowID>"));
    EXPECT_TRUE(contains(xml, "<DocumentWorkflowName>SamoPrijava</DocumentWorkflowName>"));
    EXPECT_FALSE(contains(xml, ">O<"));

    expectValidForKdvpSchemas(xml);
}

TEST(CliReportIntegrationTest, SaleOfOldAndNewUnitsListsOnlyTheNewUnitAndSummarisesTheOld2025) {
    // Example in "Long-held investments" in tax_rules.md (sale in 2025, so 15 years). FIFO takes
    // the 2 units from 2005, which are past the 15 years, and 1 unit from 2020.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2005-04-01T09:00:00Z,2005-04-01,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,2,10,-20,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2020-04-01T09:00:00Z,2020-04-01,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,2,20,-40,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2025-06-02T09:00:00Z,2025-06-02,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-3,30,90,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    // The listed unit is the one from 2020; the 2 units from 2005 are in the summary only.
    EXPECT_EQ(result.mOut, R"(TaxBrokerReport 2025 (original return)
Input files: 1
  source-0001 history.csv
Reference data: built-in (ib-edavki 22220f5)
ECB rate files: built-in 2016 to 2025

Forms:
  Capital gains (Doh-KDVP): generated, written to Doh-KDVP_2025.xml
  Dividends (Doh-Div): no data, no dividend to report in 2025
  Bank-deposit interest (Doh-DHO): no data, no bank-deposit interest to report in 2025
  Other interest (Doh-Obr): no data, no cash interest or bond coupon to report in 2025

Investments with a sale in 2025: 1
  XX0000000001 Synthetic Share: listed, 1 sale, 1.0000 units

Units past the holding period (tax free, not in the XML): 1
  XX0000000001 Synthetic Share: sale 2025-06-02, 2.0000 units

Fees in 2025 (information only, not in any form): none
Benefits in 2025 (information only, not in any form): none

Approximate tax for 2025 (information only, FURS makes the real assessment):
  Capital gains: 1.90 EUR (probably no tax to pay: FURS does not assess a tax of 10 EUR or less)
  Total: 0.00 EUR

Private-market events skipped (only a cash amount, no units): 0

Doh-KDVP errors: 0

Doh-KDVP warnings: 0
)");

    const auto xml = folder.readOutput("Doh-KDVP_2025.xml");

    // Two rows: purchase 2020-04-01 with F3 1, sale 2025-06-02 with F7 1. The 2005 purchase has
    // no row.
    EXPECT_EQ(xml, R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Envelope xmlns="http://edavki.durs.si/Documents/Schemas/Doh_KDVP_9.xsd" xmlns:edp="http://edavki.durs.si/Documents/Schemas/EDP-Common-1.xsd">
  <edp:Header>
    <edp:taxpayer>
      <edp:taxNumber>12345679</edp:taxNumber>
      <edp:taxpayerType>FO</edp:taxpayerType>
      <edp:resident>true</edp:resident>
    </edp:taxpayer>
    <edp:Workflow>
      <edp:DocumentWorkflowID>O</edp:DocumentWorkflowID>
      <edp:DocumentWorkflowName>Original</edp:DocumentWorkflowName>
    </edp:Workflow>
  </edp:Header>
  <edp:Signatures />
  <body>
    <edp:bodyContent />
    <Doh_KDVP>
      <KDVP>
        <DocumentWorkflowID>O</DocumentWorkflowID>
        <DocumentWorkflowName>Original</DocumentWorkflowName>
        <Year>2025</Year>
        <PeriodStart>2025-01-01</PeriodStart>
        <PeriodEnd>2025-12-31</PeriodEnd>
        <IsResident>true</IsResident>
        <SecurityCount>1</SecurityCount>
        <SecurityShortCount>0</SecurityShortCount>
        <SecurityWithContractCount>0</SecurityWithContractCount>
        <SecurityWithContractShortCount>0</SecurityWithContractShortCount>
        <ShareCount>0</ShareCount>
      </KDVP>
      <KDVPItem>
        <ItemID>1</ItemID>
        <InventoryListType>PLVP</InventoryListType>
        <Securities>
          <ISIN>XX0000000001</ISIN>
          <Name>Synthetic Share</Name>
          <IsFond>false</IsFond>
          <Row>
            <ID>0</ID>
            <Purchase>
              <F1>2020-04-01</F1>
              <F2>B</F2>
              <F3>1.0000</F3>
              <F4>20.0000</F4>
              <F5>0.0000</F5>
            </Purchase>
            <F8>1.0000</F8>
          </Row>
          <Row>
            <ID>1</ID>
            <Sale>
              <F6>2025-06-02</F6>
              <F7>1.0000</F7>
              <F9>30.0000</F9>
              <F10>true</F10>
            </Sale>
            <F8>0.0000</F8>
          </Row>
        </Securities>
      </KDVPItem>
    </Doh_KDVP>
  </body>
</Envelope>
)xml");

    expectValidForKdvpSchemas(xml);

    const auto fifoLists = fifoOverKdvpRows(xml);

    ASSERT_EQ(fifoLists.size(), 1U);
    // Only the listed unit: 1 x (30 - 20) = 10.
    EXPECT_EQ(fifoLists.at(0).mSaleGains, (std::vector<std::string>{"10"}));
}

TEST(CliReportIntegrationTest, NoSaleInTheYearGivesNoDataAndNoXml) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_EQ(result.mOut, R"(TaxBrokerReport 2025 (original return)
Input files: 1
  source-0001 history.csv
Reference data: built-in (ib-edavki 22220f5)
ECB rate files: built-in 2016 to 2025

Forms:
  Capital gains (Doh-KDVP): no data, no sale in 2025 needs a Doh-KDVP form
  Dividends (Doh-Div): no data, no dividend to report in 2025
  Bank-deposit interest (Doh-DHO): no data, no bank-deposit interest to report in 2025
  Other interest (Doh-Obr): no data, no cash interest or bond coupon to report in 2025

Investments with a sale in 2025: 0

Units past the holding period (tax free, not in the XML): 0

Fees in 2025 (information only, not in any form): none
Benefits in 2025 (information only, not in any form): none

Approximate tax for 2025 (information only, FURS makes the real assessment): none

Private-market events skipped (only a cash amount, no units): 0

Doh-KDVP errors: 0

Doh-KDVP warnings: 0
)");
    EXPECT_EQ(folder.readOutput("summary_2025.txt"), result.mOut);
}

TEST(CliReportIntegrationTest, PrivateMarketEventsAreSkippedWithAWarning) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-05-02T09:00:00Z,2024-05-02,DEFAULT,CASH,PRIVATE_MARKET_BUY,PRIVATE_FUND,Synthetic Private Fund,XX0000000009,,,-100,,,EUR,,,,,synthetic-private-buy-1,,,,)",
            R"(2024-11-15T09:00:00Z,2024-11-15,DEFAULT,CASH,PRIVATE_MARKET_SELL,PRIVATE_FUND,Synthetic Private Fund,XX0000000009,,,150,,,EUR,,,,,synthetic-private-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // The private-market sale does not block: the share is reported, the fund is skipped.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_FALSE(contains(folder.readOutput("Doh-KDVP_2024.xml"), "XX0000000009"));
    EXPECT_EQ(result.mOut, R"(TaxBrokerReport 2024 (original return)
Input files: 1
  source-0001 history.csv
Reference data: built-in (ib-edavki 22220f5)
ECB rate files: built-in 2016 to 2025

Forms:
  Capital gains (Doh-KDVP): generated, written to Doh-KDVP_2024.xml
  Dividends (Doh-Div): no data, no dividend to report in 2024
  Bank-deposit interest (Doh-DHO): no data, no bank-deposit interest to report in 2024
  Other interest (Doh-Obr): no data, no cash interest or bond coupon to report in 2024

Investments with a sale in 2024: 1
  XX0000000001 Synthetic Share: listed, 1 sale, 10.0000 units

Units past the holding period (tax free, not in the XML): 0

Fees in 2024 (information only, not in any form): none
Benefits in 2024 (information only, not in any form): none

Approximate tax for 2024 (information only, FURS makes the real assessment):
  Capital gains: 49.00 EUR
  Total: 49.00 EUR

Private-market events skipped (only a cash amount, no units): 2
  XX0000000009 Synthetic Private Fund: 2024-05-02, history.csv row 4
  XX0000000009 Synthetic Private Fund: 2024-11-15, history.csv row 5

Doh-KDVP errors: 0

Doh-KDVP warnings: 2
  diagnostic-0001 unsupported_tax_treatment, XX0000000009 Synthetic Private Fund, 2024-05-02, history.csv row 4
    Private-market events have only a cash amount, without units or a price, so they are skipped and are not in the Doh-KDVP report. Check whether you have to report them yourself.
  diagnostic-0002 unsupported_tax_treatment, XX0000000009 Synthetic Private Fund, 2024-11-15, history.csv row 5
    Private-market events have only a cash amount, without units or a price, so they are skipped and are not in the Doh-KDVP report. Check whether you have to report them yourself.
)");
}

TEST(CliReportIntegrationTest, ASavebackDoesNotChangeAPurchase) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-03-01T09:00:00Z,2024-03-01,DEFAULT,CASH,BENEFITS_SAVEBACK,FUND,Synthetic Fund,XX0000000001,,,1.50,,,EUR,,,,,synthetic-saveback-1,,,,)",
            R"(2024-03-01T10:00:00Z,2024-03-01,DEFAULT,TRADING,BUY,FUND,Synthetic Fund,XX0000000001,0.1,15,-1.50,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-06-03T09:00:00Z,2024-06-03,DEFAULT,TRADING,SELL,FUND,Synthetic Fund,XX0000000001,-0.1,20,2.00,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // The purchase is 0.1 units at EUR 15.00 (EUR 1.50). The saveback of EUR 1.50 is not
    // subtracted: that would give EUR 0.00.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    ASSERT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));

    const auto xml = folder.readOutput("Doh-KDVP_2024.xml");

    EXPECT_TRUE(contains(xml, "<F1>2024-03-01</F1>"));
    EXPECT_TRUE(contains(xml, "<F3>0.1000</F3>"));
    EXPECT_TRUE(contains(xml, "<F4>15.0000</F4>"));
    EXPECT_TRUE(contains(xml, "<F6>2024-06-03</F6>"));
    EXPECT_TRUE(contains(xml, "<F7>0.1000</F7>"));
    EXPECT_TRUE(contains(xml, "<F9>20.0000</F9>"));
    EXPECT_TRUE(contains(result.mOut, "Doh-KDVP warnings: 0"));
    EXPECT_TRUE(
        contains(result.mOut, "Private-market events skipped (only a cash amount, no units): 0"));
}

TEST(CliReportIntegrationTest, ABonusIsNotASkippedPrivateMarketEvent) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-05-02T09:00:00Z,2024-05-02,DEFAULT,CASH,BONUS,,,,,,3,,,EUR,,,,,synthetic-bonus-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_EQ(result.mOut, R"(TaxBrokerReport 2024 (original return)
Input files: 1
  source-0001 history.csv
Reference data: built-in (ib-edavki 22220f5)
ECB rate files: built-in 2016 to 2025

Forms:
  Capital gains (Doh-KDVP): generated, written to Doh-KDVP_2024.xml
  Dividends (Doh-Div): no data, no dividend to report in 2024
  Bank-deposit interest (Doh-DHO): no data, no bank-deposit interest to report in 2024
  Other interest (Doh-Obr): no data, no cash interest or bond coupon to report in 2024

Investments with a sale in 2024: 1
  XX0000000001 Synthetic Share: listed, 1 sale, 10.0000 units

Units past the holding period (tax free, not in the XML): 0

Fees in 2024 (information only, not in any form): none
Benefits in 2024 (information only, not in any form):
  Trade Republic, bonus: 1 benefit, 3.0000 EUR
  Total: 3.0000 EUR

Approximate tax for 2024 (information only, FURS makes the real assessment):
  Capital gains: 49.00 EUR
  Total: 49.00 EUR

Private-market events skipped (only a cash amount, no units): 0

Doh-KDVP errors: 0

Doh-KDVP warnings: 0
)");
}

TEST(CliReportIntegrationTest, FeesAndEveryKindOfBenefitAreListedInTheSummary) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            // A purchase with a fee of EUR 1.00 and a sale with a fee of EUR 5.00.
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,-1.00,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,-5.00,,EUR,,,,,synthetic-sell-1,,,,)",
            // A purchase in USD with a fee of USD 2.00 and no broker rate.
            R"(2024-06-03T09:00:00Z,2024-06-03,DEFAULT,TRADING,BUY,STOCK,Synthetic Dollar Share,XX0000000004,10,10,-100,-2.00,,USD,,,,,synthetic-buy-usd-1,,,,)",
            // One benefit of each kind: EUR 2.50, EUR 5, EUR 3 and USD 2.50 (no rate for it).
            R"(2024-04-01T09:00:00Z,2024-04-01,DEFAULT,CASH,BENEFITS_SAVEBACK,FUND,Synthetic Reward Fund,XX1000000002,,,2.50,,,EUR,,,,,synthetic-saveback-1,,,,)",
            R"(2024-04-02T09:00:00Z,2024-04-02,DEFAULT,CASH,STOCKPERK,STOCK,Synthetic Reward Share,XX1000000003,,,5,,,EUR,,,,,synthetic-stockperk-1,,,,)",
            R"(2024-05-02T09:00:00Z,2024-05-02,DEFAULT,CASH,BONUS,,,,,,3,,,EUR,,,,,synthetic-bonus-1,,,,)",
            R"(2024-05-03T09:00:00Z,2024-05-03,DEFAULT,CASH,REFERRAL,,,,,,2.50,,,USD,,,,,synthetic-referral-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    // The EUR fees are EUR 1.00 + EUR 5.00 = EUR 6.00. The USD fee and the USD benefit have no
    // broker rate, so their rows and both totals in EUR are not available.
    EXPECT_TRUE(contains(result.mOut, R"(Fees in 2024 (information only, not in any form):
  Trade Republic: 2 fees, 6.0000 EUR
  Trade Republic: 1 fee, 2.0000 USD
  Trade Republic in EUR: not available (a fee has no broker rate)
  Total in EUR: not available (a fee has no broker rate)
Benefits in 2024 (information only, not in any form):
  Trade Republic, saveback: 1 benefit, 2.5000 EUR
  Trade Republic, stock perk: 1 benefit, 5.0000 EUR
  Trade Republic, bonus: 1 benefit, 3.0000 EUR
  Trade Republic, referral: 1 benefit, 2.5000 USD
  Trade Republic, referral in EUR: not available (a benefit is not in EUR)
  Total in EUR: not available (a benefit is not in EUR)
)"));
}

// The bond fixture (`test_data/csv/README.md`) holds a bond from purchase to a corrected maturity.
TEST(CliReportIntegrationTest, ABondMaturityIsInformationOnlyAndKeepsTheReport) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto bondFixture = std::filesystem::path{__FILE__}.parent_path().parent_path() /
                             "test_data" / "csv" / "traderepublic_bond_maturity_fixture.csv";
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history,
                             bondFixture.string()});

    // Doh-KDVP is generated: the maturity rows are no sale and the bond is not in the XML. The
    // bond matured in the year asks its type, and with no input Doh-Obr is blocked (exit 1).
    EXPECT_EQ(result.mExitCode, kExitBlocked);
    ASSERT_TRUE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_FALSE(contains(folder.readOutput("Doh-KDVP_2025.xml"), "XS0000000001"));
    EXPECT_TRUE(contains(result.mOut, "Doh-KDVP errors: 0"));
    EXPECT_FALSE(contains(result.mOut, "unknown_row_type"));
    EXPECT_TRUE(contains(result.mOut, "Investments with a sale in 2025: 1\n"));
    EXPECT_TRUE(contains(result.mOut, "  XX0000000001 Synthetic Share: listed, 1 sale"));
}

TEST(CliReportIntegrationTest, APrivateMarketBuyWithSharesGetsAnExtraWarning) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-05-02T09:00:00Z,2024-05-02,DEFAULT,CASH,PRIVATE_MARKET_BUY,PRIVATE_FUND,Synthetic Private Fund,XX0000000009,100,1,-100,,,EUR,,,,,synthetic-private-buy-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // Still no block: the fund is skipped, with the parser warning and the year warning.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_FALSE(contains(folder.readOutput("Doh-KDVP_2024.xml"), "XX0000000009"));
    EXPECT_EQ(result.mOut, R"(TaxBrokerReport 2024 (original return)
Input files: 1
  source-0001 history.csv
Reference data: built-in (ib-edavki 22220f5)
ECB rate files: built-in 2016 to 2025

Forms:
  Capital gains (Doh-KDVP): generated, written to Doh-KDVP_2024.xml
  Dividends (Doh-Div): no data, no dividend to report in 2024
  Bank-deposit interest (Doh-DHO): no data, no bank-deposit interest to report in 2024
  Other interest (Doh-Obr): no data, no cash interest or bond coupon to report in 2024

Investments with a sale in 2024: 1
  XX0000000001 Synthetic Share: listed, 1 sale, 10.0000 units

Units past the holding period (tax free, not in the XML): 0

Fees in 2024 (information only, not in any form): none
Benefits in 2024 (information only, not in any form): none

Approximate tax for 2024 (information only, FURS makes the real assessment):
  Capital gains: 49.00 EUR
  Total: 49.00 EUR

Private-market events skipped (only a cash amount, no units): 1
  XX0000000009 Synthetic Private Fund: 2024-05-02, history.csv row 4

Doh-KDVP errors: 0

Doh-KDVP warnings: 1
  diagnostic-0002 unsupported_tax_treatment, XX0000000009 Synthetic Private Fund, 2024-05-02, history.csv row 4
    Private-market events have only a cash amount, without units or a price, so they are skipped and are not in the Doh-KDVP report. Check whether you have to report them yourself.

Not about a form: 1
  diagnostic-0001 warning unsupported_asset_class, history.csv row 4
    This private-market row has units or a unit price. Private-market rows are not used as purchases, so these units are not in the capital-gains report. Check the row and report it yourself if needed.
)");
}

TEST(CliReportIntegrationTest, PrivateMarketSaleWithoutAnIsinIsListedByItsName) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
            // symbol is blank.
            R"(2024-05-02T09:00:00Z,2024-05-02,DEFAULT,CASH,PRIVATE_MARKET_SELL,PRIVATE_FUND,Synthetic Private Fund,,,,150,,,EUR,,,,,synthetic-private-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Private-market events skipped (only a cash amount, no units): 1\n"
                         "  (no ISIN) Synthetic Private Fund: 2024-05-02, history.csv row 4\n"));
    // Only the name, with one space after the comma.
    EXPECT_TRUE(contains(result.mOut,
                         "Doh-KDVP warnings: 1\n"
                         "  diagnostic-0001 unsupported_tax_treatment, Synthetic Private Fund, "
                         "2024-05-02, history.csv row 4\n"));
}

TEST(CliReportIntegrationTest, ATaxRuleExclusionStillGeneratesTheXml) {
    // A crypto purchase of the year is left out by a tax rule, listed without a warning; the
    // stock sale is still written.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-02-10T09:00:00Z,2024-02-10,DEFAULT,TRADING,BUY,CRYPTO,Synthetic Coin,XX0000000005,1,50,-50,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): generated, written to Doh-KDVP_2024.xml\n"));
    // The tax rule leaves the crypto purchase out on purpose: an excluded item, no warning.
    EXPECT_TRUE(contains(result.mOut,
                         "Excluded items (left out of the reports, not in the XML): 1\n"
                         "  XX0000000005 Synthetic Coin: crypto, tax rule: crypto is not part of "
                         "Doh-KDVP; check whether a separate crypto return applies to you\n"));
    EXPECT_TRUE(contains(result.mOut, "Doh-KDVP errors: 0\n\nDoh-KDVP warnings: 0\n"));
    EXPECT_FALSE(contains(result.mOut, "tax_category_not_reported"));
    EXPECT_FALSE(contains(result.mOut, "unsupported_asset_class"));
    EXPECT_FALSE(contains(folder.readOutput("Doh-KDVP_2024.xml"), "XX0000000005"));
}

TEST(CliReportIntegrationTest, CryptoSaleIsLeftOutByATaxRule) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,CRYPTO,Synthetic Coin,XX0000000005,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,CRYPTO,Synthetic Coin,XX0000000005,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // Nothing is left to report, which is not an error: the crypto sale is not a Doh-KDVP sale.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(contains(result.mOut, "Capital gains (Doh-KDVP): no data"));
    EXPECT_TRUE(contains(result.mOut, "Investments with a sale in 2024: 0\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Excluded items (left out of the reports, not in the XML): 1\n"
                         "  XX0000000005 Synthetic Coin: crypto, tax rule: crypto is not part of "
                         "Doh-KDVP; check whether a separate crypto return applies to you\n"));
    EXPECT_TRUE(contains(result.mOut, "Doh-KDVP errors: 0\n\nDoh-KDVP warnings: 0\n"));
}

TEST(CliReportIntegrationTest, PrivateFundTradeSaleBlocksTheReport) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,PRIVATE_FUND,Synthetic Private Fund,XX0000000009,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,PRIVATE_FUND,Synthetic Private Fund,XX0000000009,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): blocked, no XML was written (see the errors "
                         "below)\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000009 Synthetic Private Fund: blocked "
                         "(unsupported_tax_treatment)\n"
                         "    sale 2024-03-10, history.csv row 3\n"));
    // The parser's two class warnings come first, so the gate's error is the third diagnostic.
    EXPECT_TRUE(contains(result.mOut,
                         "Doh-KDVP errors: 1\n"
                         "  diagnostic-0003 unsupported_tax_treatment, XX0000000009 Synthetic "
                         "Private Fund, 2024-03-10, history.csv row 3\n"
                         "    Sales of the asset class private_fund are not supported in the "
                         "capital-gains report yet, so this investment's sales cannot be "
                         "reported. No Doh-KDVP file was written.\n"));
}

TEST(CliReportIntegrationTest, BlankAssetClassBlocksTheReport) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,,Synthetic Share,XX0000000001,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // The class is unknown: the question is open, so nothing is written (no answer was given).
    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): blocked, no XML was written (see the errors "
                         "below)\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: blocked (tax_classification_unknown)\n"
                         "    sale 2024-03-10, history.csv row 3\n"));
    // The parser's errors for the two rows come first; the classification took them over, so they
    // no longer block. Its own error comes last.
    EXPECT_TRUE(contains(result.mOut,
                         "Doh-KDVP errors: 3\n"
                         "  diagnostic-0001 missing_field, history.csv row 2\n"
                         "    Asset classification is unresolved; the event was retained.\n"
                         "    Handled by the classification of its investment: see the question "
                         "or the excluded items.\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  diagnostic-0003 tax_classification_unknown, XX0000000001 Synthetic "
                         "Share, 2024-01-10, history.csv row 2 (+1 more)\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Open questions: 1\n"
                         "  request-0001 tax_classification_required, XX0000000001 Synthetic "
                         "Share\n"));
}

TEST(CliReportIntegrationTest, ConflictingClassAcrossFilesBlocksTheReport) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto purchases = folder.writeCsv(
        "purchases.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
        });
    const auto sales = folder.writeCsv(
        "sales.csv",
        {
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,FUND,Synthetic Share,XX0000000001,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             purchases,
                             sales});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): blocked, no XML was written (see the errors "
                         "below)\n"));
    // STOCK in one file and FUND in the other: the merger reports the conflict, which the
    // classification took over, and asks the question with both labels.
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: blocked (tax_classification_unknown)\n"
                         "    sale 2024-03-10, sales.csv row 2\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Doh-KDVP errors: 2\n"
                         "  diagnostic-0001 instrument_asset_class_conflict, XX0000000001 "
                         "Synthetic Share, purchases.csv row 2 (+1 more)\n"
                         "    Asset classes differ for the same ISIN; the merged asset class is "
                         "unknown.\n"
                         "    Handled by the classification of its investment: see the question "
                         "or the excluded items.\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  diagnostic-0002 tax_classification_unknown, XX0000000001 Synthetic "
                         "Share, 2024-01-10, purchases.csv row 2 (+1 more)\n"));
}

TEST(CliReportIntegrationTest, SplitBeforeTheSaleBlocksTheReport) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): blocked, no XML was written (see the errors "
                         "below)\n"));
    // The split needs its ratio; the input ends at once, so the question stays open.
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: blocked (corporate_action_ambiguous)\n"
                         "    sale 2025-03-10, history.csv row 4\n"));
    // The error points at the split, not at the sale.
    EXPECT_TRUE(contains(result.mOut,
                         "Doh-KDVP errors: 1\n"
                         "  diagnostic-0001 corporate_action_ambiguous, XX0000000001 Synthetic "
                         "Share, 2023-01-15, history.csv row 3\n"));
}

TEST(CliReportIntegrationTest, SplitAfterTheSaleInTheSameYearBlocksTheReport) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,2,10,-20,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2025-09-01T09:00:00Z,2025-09-01,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // Without an answer the split blocks, also one after the sale: the input ends at once.
    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): blocked, no XML was written (see the errors "
                         "below)\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: blocked (corporate_action_ambiguous)\n"
                         "    sale 2025-03-10, history.csv row 3\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  diagnostic-0001 corporate_action_ambiguous, XX0000000001 Synthetic "
                         "Share, 2025-09-01, history.csv row 4\n"));
}

TEST(CliReportIntegrationTest, ASplitAnsweredAfterTheSaleOfTheYearGivesTheReport) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,2,10,-20,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2025-09-01T09:00:00Z,2025-09-01,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
        });

    // The ratio 2 : 1, an empty line for the broker's date, and yes to the preview.
    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "2 : 1\n\nyes\n");

    // Up to the sale the split would come after 2 units, from the day after it after 1 unit.
    // With the row date 1 unit becomes 2. The March sale used a lot the split had not changed,
    // so its rows are written: 1 unit bought at EUR 10, 1 sold at EUR 30.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "Effective date from the announcement (YYYY-MM-DD, 2025-01-11 to "
                         "2025-03-10 with 2.0000 units, or 2025-03-11 to 2025-12-31 with 1.0000 "
                         "units), or empty for 2025-09-01:\n"
                         "After it you hold 2.0000 units (2 : 1 from 2025-09-01).\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): generated, written to Doh-KDVP_2025.xml\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Doh-KDVP errors: 0\n\nDoh-KDVP warnings: 1\n"
                         "  diagnostic-0001 corporate_action_applied, XX0000000001 Synthetic "
                         "Share, 2025-09-01, history.csv row 4\n"
                         "    The corporate action was applied with the ratio 2 new for 1 old "
                         "shares from 2025-09-01, as you entered it. The broker did not supply "
                         "this ratio.\n"));
    ASSERT_TRUE(folder.hasOutput("Doh-KDVP_2025.xml"));

    const auto xml = folder.readOutput("Doh-KDVP_2025.xml");

    EXPECT_TRUE(contains(xml,
                         "<Purchase>\n"
                         "              <F1>2025-01-10</F1>\n"
                         "              <F2>B</F2>\n"
                         "              <F3>1.0000</F3>\n"
                         "              <F4>10.0000</F4>\n"));
    EXPECT_TRUE(contains(xml,
                         "<Sale>\n"
                         "              <F6>2025-03-10</F6>\n"
                         "              <F7>1.0000</F7>\n"
                         "              <F9>30.0000</F9>\n"));
}

TEST(CliReportIntegrationTest, TwoSplitRowsOnOneDayAreGroupedAsOneActionInTheTerminal) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-06-01T09:00:00Z,2024-06-01,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,10,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2024-06-01T09:00:00Z,2024-06-01,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,10,,,,,,,,,,synthetic-split-2,,,,)",
            R"(2024-09-01T09:00:00Z,2024-09-01,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-20,6,120,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    // The rows 1 and 2 are one action; the ratio 2 : 1, an empty line for the broker's date, and
    // yes to the preview: 10 units become 20.
    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "1 1\n2 : 1\n\nyes\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "  1. 2024-06-01, Trade Republic, unresolved split (direction not known), "
                         "transaction synthetic-split-1, shares 10 (the broker's own value, not a "
                         "ratio)\n"
                         "  2. 2024-06-01, Trade Republic, unresolved split (direction not known), "
                         "transaction synthetic-split-2, shares 10 (the broker's own value, not a "
                         "ratio)\n"));
    EXPECT_TRUE(
        contains(result.mOut, "After it you hold 20.0000 units (2 : 1 from 2024-06-01).\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): generated, written to Doh-KDVP_2024.xml\n"));
    ASSERT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));

    // One sale row of 20 units at EUR 6 (EUR 120); the 10 units bought for EUR 100 are 20 units
    // after the split, EUR 5 each.
    const auto xml = folder.readOutput("Doh-KDVP_2024.xml");

    EXPECT_TRUE(contains(xml,
                         "<Sale>\n"
                         "              <F6>2024-09-01</F6>\n"
                         "              <F7>20.0000</F7>\n"
                         "              <F9>6.0000</F9>\n"));
}

TEST(CliReportIntegrationTest, OneSplitBookedByTwoBrokersOnTwoDatesIsAppliedOnceToTheWholePool) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    // Trade Republic: 10 units bought for EUR 500, its split row on 2024-06-10 and the sale of 30
    // units for EUR 900.
    const auto trHistory = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,50,-500,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-06-10T09:00:00Z,2024-06-10,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,10,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2024-09-16T09:00:00Z,2024-09-16,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-30,30,900,,,EUR,,,,,synthetic-sell-1,,,,)",
        });
    // Interactive Brokers: 5 units bought for EUR 250 and its row of the same split two days later.
    const auto ibkrFile = folder.writeText("ibkr.xml",
                                           R"xml(<FlexQueryResponse queryName="synthetic" type="AF">
  <FlexStatements count="1">
    <FlexStatement accountId="U0000000">
      <AccountInformation accountId="U0000000" ibEntity="IB-IE"/>
      <Trades>
        <Trade transactionID="synthetic-ibkr-buy-1" levelOfDetail="EXECUTION" transactionType="ExchTrade" assetCategory="STK" subCategory="COMMON" description="Synthetic Share" isin="XX0000000001" currency="EUR" tradeDate="20240111" dateTime="20240111;040000" buySell="BUY" quantity="5" tradePrice="50" proceeds="-250" ibCommission="0" ibCommissionCurrency="EUR" taxes="0" notes="" multiplier="1"/>
      </Trades>
      <CorporateActions>
        <CorporateAction accountId="U0000000" transactionID="synthetic-ibkr-split-1" actionID="S1" type="FS" assetCategory="STK" description="Synthetic Share" isin="XX0000000001" currency="EUR" dateTime="20240612;202500" reportDate="20240612" quantity="5" proceeds="0" value="0"/>
      </CorporateActions>
    </FlexStatement>
  </FlexStatements>
</FlexQueryResponse>
)xml");

    // The two rows are one split (yes), 2 : 1 from the first row's date, and yes to the preview:
    // 10 + 5 units become 30.
    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             trHistory,
                             "--ibkr",
                             ibkrFile},
                            "yes\n2 : 1\n\nyes\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut, "Trade Republic"));
    EXPECT_TRUE(contains(result.mOut, "Interactive Brokers"));
    EXPECT_TRUE(
        contains(result.mOut, "After it you hold 30.0000 units (2 : 1 from 2024-06-10).\n"));
    EXPECT_TRUE(contains(result.mOut, "corporate-action rows from more than one file in 2024"));
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): generated, written to Doh-KDVP_2024.xml\n"));
    ASSERT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));

    // One sale of 30 units at EUR 30. The purchases are listed in the units after the split:
    // 10 units for EUR 500 are 20 units at EUR 25, and 5 units for EUR 250 are 10 units at EUR 25.
    const auto xml = folder.readOutput("Doh-KDVP_2024.xml");

    EXPECT_TRUE(contains(xml,
                         "<Sale>\n"
                         "              <F6>2024-09-16</F6>\n"
                         "              <F7>30.0000</F7>\n"
                         "              <F9>30.0000</F9>\n"));
    EXPECT_TRUE(contains(xml,
                         "<Purchase>\n"
                         "              <F1>2024-01-10</F1>\n"
                         "              <F2>B</F2>\n"
                         "              <F3>20.0000</F3>\n"
                         "              <F4>25.0000</F4>\n"));
    EXPECT_TRUE(contains(xml,
                         "<Purchase>\n"
                         "              <F1>2024-01-11</F1>\n"
                         "              <F2>B</F2>\n"
                         "              <F3>10.0000</F3>\n"
                         "              <F4>25.0000</F4>\n"));
}

TEST(CliReportIntegrationTest, ADateWithoutUnitsIsRejectedAndAskedAgain) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-01T09:00:00Z,2024-03-01,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1,12,12,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-05-01T09:00:00Z,2024-05-01,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2024-06-01T09:00:00Z,2024-06-01,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "2 : 1\n2024-04-01\ncancel\n");

    // From 2024-03-02 to 2024-05-01 no unit is held (sold in March, bought again in May). Such a
    // date has no preview; the session rejects the date, and the question is asked again.
    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_TRUE(contains(result.mOut,
                         "Effective date from the announcement (YYYY-MM-DD, 2024-01-11 to "
                         "2024-03-01 with 1.0000 units, or 2024-05-02 to 2025-03-10 with 1.0000 "
                         "units), or empty for 2024-06-01:\n"
                         "On the effective date in the answer to request-0001, no units are held "
                         "just before the action. Check the announcement, or close the "
                         "question.\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: blocked (corporate_action_ambiguous)\n"));
}

TEST(CliReportIntegrationTest, ARatioThatLeavesTooFewUnitsForALaterSaleIsAskedAgain) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-05-01T09:00:00Z,2024-05-01,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-5,12,60,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-06-01T09:00:00Z,2024-06-01,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "1 : 10\n2024-03-01\nyes\ncancel\n");

    // On 2024-03-01 the action comes before the sale of 5 units on 2024-05-01: 10 x 1 / 10 = 1
    // unit is too few, so the answer is rejected and the question is asked again.
    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_TRUE(contains(result.mOut,
                         "After it you hold 1.0000 units (1 : 10 from 2024-03-01).\n"
                         "Is this right? (yes or no):\n"
                         "With the ratio and the effective date in the answer to request-0001, a "
                         "later sale needs more units than are held after the action. Check the "
                         "ratio and the date in the announcement.\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: blocked (corporate_action_ambiguous)\n"));
}

TEST(CliReportIntegrationTest, ASaleWithTooFewUnitsBeforeASplitRowAsksForTheSplitDate) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-06-01T09:00:00Z,2024-06-01,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-20,6,120,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-06-03T09:00:00Z,2024-06-03,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,10,,,,,,,,,,synthetic-split-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "2 : 1\n2024-05-30\nyes\n");

    // The sale of 20 units needs more than the 10 bought, and the split row follows 2 days
    // later: the split may have taken effect before the sale. 2 : 1 from 2024-05-30 makes the
    // 10 units 20, so the sale fits and the report is written: the purchase row lists the 20
    // units at EUR 10 / 2 = EUR 5.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "  The sale on 2024-06-01 needs more units than you held. If the action "
                         "took effect on\n"
                         "  or before that sale, enter it; if not, cancel: earlier purchases are "
                         "then missing.\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Effective date from the announcement (YYYY-MM-DD, 2024-01-11 to "
                         "2024-06-01):\n"
                         "After it you hold 20.0000 units (2 : 1 from 2024-05-30).\n"));
    EXPECT_TRUE(
        contains(result.mOut, "  XX0000000001 Synthetic Share: listed, 1 sale, 20.0000 units\n"));
    EXPECT_FALSE(contains(result.mOut, "incomplete_history"));
}

TEST(CliReportIntegrationTest, ASaleWithTooFewUnitsBeforeASplitRowBlocksWithoutInput) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-06-01T09:00:00Z,2024-06-01,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-20,6,120,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-06-03T09:00:00Z,2024-06-03,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,10,,,,,,,,,,synthetic-split-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--no-input",
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // The question stays open; its error names the sale and the 10 days.
    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: blocked (corporate_action_ambiguous)\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "    A sale of this investment on 2024-06-01 needs more units than the "
                         "earlier purchases left, and a corporate action, such as a split, follows "
                         "it within 10 days."));
    EXPECT_FALSE(contains(result.mOut, "incomplete_history"));
}

TEST(CliReportIntegrationTest, ACancelledQuestionBeforeASaleWithTooFewUnitsGivesIncompleteHistory) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-06-01T09:00:00Z,2024-06-01,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-20,6,120,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-06-03T09:00:00Z,2024-06-03,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,10,,,,,,,,,,synthetic-split-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "cancel\n");

    // The sale of 20 units needs more than the 10 bought, and the split row follows 2 days later.
    // The question says that a cancel means missing purchases, so the sale gets the error it would
    // have without the split row.
    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "  The sale on 2024-06-01 needs more units than you held. If the action "
                         "took effect on\n"
                         "  or before that sale, enter it; if not, cancel: earlier purchases are "
                         "then missing.\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: blocked (incomplete_history)\n"
                         "    sale 2024-06-01, history.csv row 3\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Doh-KDVP errors: 1\n"
                         "  diagnostic-0001 incomplete_history, XX0000000001 Synthetic Share, "
                         "2024-06-01, history.csv row 3\n"));
    EXPECT_FALSE(contains(result.mOut, "corporate_action_ambiguous"));
    EXPECT_TRUE(contains(result.mOut,
                         "Answered in this run: 1\n"
                         "  XX0000000001 Synthetic Share, corporate action on 2024-06-03: "
                         "cancelled\n"));
}

TEST(CliReportIntegrationTest, SaleWithoutEnoughPurchasesBlocksTheReport) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // 2 units sold, 1 bought.
    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): blocked, no XML was written (see the errors "
                         "below)\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: blocked (incomplete_history)\n"
                         "    sale 2025-03-10, history.csv row 3\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Doh-KDVP errors: 1\n"
                         "  diagnostic-0001 incomplete_history, XX0000000001 Synthetic Share, "
                         "2025-03-10, history.csv row 3\n"));
}

// Questions in the terminal

TEST(CliReportIntegrationTest, ALossQuestionAnsweredNoWritesTheLossAsDeductible) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,30,-300,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,20,200,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "no\n");

    // 10 x 20 - 10 x 30 = -100: a loss. The window is 30 days before and after the sale
    // (2025-02-08 to 2025-04-09); the purchase of 2025-01-10 is outside it, so the files cannot
    // decide and the command asks. The answer no keeps the loss of all 10 units (F10 true).
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_EQ(result.mOut,
              R"(Question request-0001: the 30-day loss rule for XX0000000001 Synthetic Share
  Your files cannot decide the loss of 1 sale:
    sale 2025-03-10: 10.0000 units, 10.0000 at a loss, 10.0000 open; window 2025-02-08 to 2025-04-09, no purchase in your files counts against it
  Within 30 days before or after the sale, did you also buy or sell this investment
  anywhere that is not in your files (another broker, another account, or after the
  export)? yes: the open loss is not deductible (F10 false). no: it is deductible.
  cancel: no answer, and the sales cannot be reported.
Your answer (yes, no or cancel):

TaxBrokerReport 2025 (original return)
Input files: 1
  source-0001 history.csv
Reference data: built-in (ib-edavki 22220f5)
ECB rate files: built-in 2016 to 2025

Forms:
  Capital gains (Doh-KDVP): generated, written to Doh-KDVP_2025.xml
  Dividends (Doh-Div): no data, no dividend to report in 2025
  Bank-deposit interest (Doh-DHO): no data, no bank-deposit interest to report in 2025
  Other interest (Doh-Obr): no data, no cash interest or bond coupon to report in 2025

Investments with a sale in 2025: 1
  XX0000000001 Synthetic Share: listed, 1 sale, 10.0000 units

Units past the holding period (tax free, not in the XML): 0

Fees in 2025 (information only, not in any form): none
Benefits in 2025 (information only, not in any form): none

Approximate tax for 2025 (information only, FURS makes the real assessment):
  Capital gains: 0.00 EUR
  Total: 0.00 EUR

Private-market events skipped (only a cash amount, no units): 0

Doh-KDVP errors: 0

Doh-KDVP warnings: 0

Answered in this run: 1
  XX0000000001 Synthetic Share, 30-day loss rule: no, not bought or sold anywhere else (the open loss is deductible)
)");
    EXPECT_TRUE(result.mOut.ends_with(folder.readOutput("summary_2025.txt")));
    EXPECT_EQ(folder.readOutput("summary_2025.txt").rfind("TaxBrokerReport 2025", 0), 0U);

    const auto xml = folder.readOutput("Doh-KDVP_2025.xml");

    EXPECT_TRUE(contains(xml, "<F10>true</F10>"));
    EXPECT_FALSE(contains(xml, "<F10>false</F10>"));
    expectValidForKdvpSchemas(xml);
}

TEST(CliReportIntegrationTest, ALossQuestionAnsweredYesWritesTheLossAsBlocked) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,30,-300,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,20,200,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "YES\n");

    // The answer yes (in any case) blocks the loss of all 10 open units (F10 false).
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: listed, 1 sale, 10.0000 units, 10.0000 "
                         "units with a loss blocked by the 30-day rule (F10 false)\n"));
    // The answer leaves one warning, so the summary still says that the open loss was treated as
    // not deductible.
    EXPECT_TRUE(contains(
        result.mOut,
        "Doh-KDVP errors: 0\n"
        "\n"
        "Doh-KDVP warnings: 1\n"
        "  diagnostic-0001 loss_eligibility_unresolved, XX0000000001 Synthetic Share, 2025-03-10, "
        "history.csv row 3\n"
        "    You answered that you bought or sold this investment at another broker or account "
        "within 30 days of a sale at a loss. The whole open loss was treated as not deductible "
        "(F10 false), the safe side. In eDavki, correct the part of the loss that the 30-day rule "
        "does not block.\n"
        "\n"
        "Answered in this run: 1\n"
        "  XX0000000001 Synthetic Share, 30-day loss rule: yes, bought or sold "
        "elsewhere (the open loss is not deductible, F10 false)\n"));

    const auto xml = folder.readOutput("Doh-KDVP_2025.xml");

    EXPECT_TRUE(contains(xml, "<F10>false</F10>"));
    expectValidForKdvpSchemas(xml);
}

TEST(CliReportIntegrationTest, AJanuarySplitInADecemberLossWindowIsAskedThenTheLoss) {
    // 10 bought, 4 sold at a loss on 2024-12-10, a split row on 2025-01-05 and 4 bought on
    // 2025-01-08. The split ratio is asked first: 2 : 1 from the row date (6 units, 12 after).
    // The 4 new units are 2 units of the sale, so 2 loss units are open; yes blocks them too.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-03-01T09:00:00Z,2024-03-01,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-12-10T09:00:00Z,2024-12-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-4,8,32,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2025-01-05T09:00:00Z,2025-01-05,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,6,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-01-08T09:00:00Z,2025-01-08,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,4,4,-16,,,EUR,,,,,synthetic-buy-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "2 : 1\n\nyes\nyes\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "Effective date from the announcement (YYYY-MM-DD, 2024-03-02 to "
                         "2024-12-10 with 10.0000 units, or 2024-12-11 to 2025-01-08 with 6.0000 "
                         "units, or 2025-01-09 to 2025-01-30 with 10.0000 units), or empty for "
                         "2025-01-05:"));
    // 4 units bought after 2 : 1 are 2 units of the sale.
    EXPECT_TRUE(contains(result.mOut, "in the units of this sale: 2025-01-08 2.0000 units\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: listed, 1 sale, 4.0000 units, 4.0000 "
                         "units with a loss blocked by the 30-day rule (F10 false)\n"));

    const auto xml = folder.readOutput("Doh-KDVP_2024.xml");

    EXPECT_TRUE(contains(xml, "<F10>false</F10>"));
    expectValidForKdvpSchemas(xml);
}

TEST(CliReportIntegrationTest, AJanuarySaleWithTooFewUnitsBeforeTheJanuarySplitIsAsked) {
    // 10 bought, 4 sold at a loss on 2024-12-10, 12 sold on 2025-01-03, a split row on
    // 2025-01-05: only 6 units before the January sale, so the split may have taken effect
    // before it. The question ends at that sale and stays open.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-03-01T09:00:00Z,2024-03-01,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-12-10T09:00:00Z,2024-12-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-4,8,32,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2025-01-03T09:00:00Z,2025-01-03,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-12,4,48,,,EUR,,,,,synthetic-sell-2,,,,)",
            R"(2025-01-05T09:00:00Z,2025-01-05,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,12,,,,,,,,,,synthetic-split-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--no-input",
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_TRUE(result.mErr.empty());
    EXPECT_TRUE(contains(result.mOut,
                         "    A sale of this investment on 2025-01-03 needs more units than the "
                         "earlier purchases left, and a corporate action, such as a split, follows "
                         "it within 10 days."));
}

TEST(CliReportIntegrationTest, AJanuarySaleWithTooFewUnitsLongBeforeTheJanuarySplitIsNotAsked) {
    // 10 bought, 4 sold at a loss on 2024-12-30, 12 sold on 2025-01-02 with only 6 held, a split
    // row on 2025-01-20, inside the loss window (to 2025-01-29). The row is 18 days after the
    // January sale, more than the 10 days a broker may book late, so the sale points to missing
    // purchases: no units are known just before the split, and no question is asked.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-03-01T09:00:00Z,2024-03-01,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-12-30T09:00:00Z,2024-12-30,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-4,8,32,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2025-01-02T09:00:00Z,2025-01-02,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-12,4,48,,,EUR,,,,,synthetic-sell-2,,,,)",
            R"(2025-01-20T09:00:00Z,2025-01-20,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,12,,,,,,,,,,synthetic-split-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    // No ratio question; the error belongs to the investment, so the exclusion question is asked
    // and the input has ended.
    EXPECT_FALSE(contains(result.mOut, "a corporate action of XX0000000001"));
    EXPECT_TRUE(contains(result.mOut,
                         "Question request-0001: Doh-KDVP cannot include 1 investment:\n"
                         "  XX0000000001 Synthetic Share: corporate_action_missing_position\n"));
    EXPECT_TRUE(
        contains(result.mOut,
                 "  XX0000000001 Synthetic Share: blocked (corporate_action_missing_position)\n"
                 "    sale 2024-12-30, history.csv row 3\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Doh-KDVP errors: 1\n"
                         "  diagnostic-0001 corporate_action_missing_position, XX0000000001 "
                         "Synthetic Share, 2025-01-20, history.csv row 5\n"));
}

TEST(CliReportIntegrationTest, TwoJanuarySplitsInADecemberLossWindowAreAskedInDateOrder) {
    // 10 bought, 4 sold at a loss on 2024-12-10 (window to 2025-01-09), a split row on 2025-01-03,
    // 2 bought on 2025-01-05 and a second split row on 2025-01-07. The first split is asked
    // first; the second is asked after it, with the first applied to the units before it.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-03-01T09:00:00Z,2024-03-01,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-12-10T09:00:00Z,2024-12-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-4,8,32,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2025-01-03T09:00:00Z,2025-01-03,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,6,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-01-05T09:00:00Z,2025-01-05,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,2,4,-8,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2025-01-07T09:00:00Z,2025-01-07,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,14,,,,,,,,,,synthetic-split-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "2 : 1\n\nyes\n2 : 1\n\nyes\nyes\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    // First split: 10 - 4 = 6 units at its row; 6 + 2 = 8 after the January purchase, up to the
    // day before the second row.
    EXPECT_TRUE(contains(result.mOut,
                         "Question request-0001: a corporate action of XX0000000001 Synthetic "
                         "Share on 2025-01-03\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Effective date from the announcement (YYYY-MM-DD, 2024-03-02 to "
                         "2024-12-10 with 10.0000 units, or 2024-12-11 to 2025-01-05 with 6.0000 "
                         "units, or 2025-01-06 to 2025-01-06 with 8.0000 units), or empty for "
                         "2025-01-03:\n"
                         "After it you hold 12.0000 units (2 : 1 from 2025-01-03).\n"));
    // Second split: 6 units are 12 after 2 : 1 from 2025-01-03, plus the 2 bought on 2025-01-05
    // are 14 at its row.
    EXPECT_TRUE(contains(result.mOut,
                         "Question request-0001: a corporate action of XX0000000001 Synthetic "
                         "Share on 2025-01-07\n"));
    EXPECT_TRUE(contains(result.mOut, "  You held 14.0000 units just before it.\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Effective date from the announcement (YYYY-MM-DD, 2025-01-04 to "
                         "2025-01-05 with 12.0000 units, or 2025-01-06 to 2025-01-30 with 14.0000 "
                         "units), or empty for 2025-01-07:\n"
                         "After it you hold 28.0000 units (2 : 1 from 2025-01-07).\n"));
    // The 2 units bought after the first 2 : 1 and before the second are 1 unit of the sale, so
    // 3 of the 4 loss units are open; yes blocks them too.
    EXPECT_TRUE(contains(result.mOut,
                         "    sale 2024-12-10: 4.0000 units, 4.0000 at a loss, 3.0000 open; window "
                         "2024-11-10 to 2025-01-09, purchases in your files that count against it, "
                         "in the units of this sale: 2025-01-05 1.0000 units\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: listed, 1 sale, 4.0000 units, 4.0000 "
                         "units with a loss blocked by the 30-day rule (F10 false)\n"));

    const auto xml = folder.readOutput("Doh-KDVP_2024.xml");

    EXPECT_TRUE(contains(xml, "<F10>false</F10>"));
    expectValidForKdvpSchemas(xml);
}

TEST(CliReportIntegrationTest, AJanuarySplitWithAnOpenLossAnsweredNoGivesTwoSaleRows) {
    // 10 bought, 4 sold at a loss on 2024-12-10, split row on 2025-01-05 answered 2 : 1, 4 bought
    // on 2025-01-08. No keeps the 2 open units deductible, but the other 2 are blocked by the
    // January purchase (4 new units are 2 units of the sale): a partly blocked sale, written as
    // two sale rows of 2 units, the blocked units first.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-03-01T09:00:00Z,2024-03-01,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-12-10T09:00:00Z,2024-12-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-4,8,32,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2025-01-05T09:00:00Z,2025-01-05,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,6,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-01-08T09:00:00Z,2025-01-08,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,4,4,-16,,,EUR,,,,,synthetic-buy-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "2 : 1\n\nyes\nno\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: listed, 1 sale, 4.0000 units, 2.0000 "
                         "units with a loss blocked by the 30-day rule (F10 false)\n"));

    const auto xml = folder.readOutput("Doh-KDVP_2024.xml");

    EXPECT_TRUE(contains(xml, R"xml(            <Sale>
              <F6>2024-12-10</F6>
              <F7>2.0000</F7>
              <F9>8.0000</F9>
              <F10>false</F10>
            </Sale>
            <F8>2.0000</F8>
)xml"));
    EXPECT_TRUE(contains(xml, R"xml(            <Sale>
              <F6>2024-12-10</F6>
              <F7>2.0000</F7>
              <F9>8.0000</F9>
              <F10>true</F10>
            </Sale>
            <F8>0.0000</F8>
)xml"));
    expectValidForKdvpSchemas(xml);

    const auto fifoLists = fifoOverKdvpRows(xml);

    ASSERT_EQ(fifoLists.size(), 1U);

    const auto& fifoList = fifoLists.at(0);

    EXPECT_TRUE(fifoList.mProblems.empty());
    // F8: the 4 units the sale uses, 4 - 2 = 2, 2 - 2 = 0.
    EXPECT_EQ(fifoList.mWrittenF8, (std::vector<std::string>{"4", "2", "0"}));
    EXPECT_EQ(fifoList.mCountedF8, (std::vector<std::string>{"4", "2", "0"}));
    // 2 x (8 - 10) = -4 for each of the two sale rows.
    EXPECT_EQ(fifoList.mSaleGains, (std::vector<std::string>{"-4", "-4"}));
}

TEST(CliReportIntegrationTest, AnInvalidLossAnswerIsAskedAgain) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,30,-300,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,20,200,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "maybe\n\ny\n  no  \n");

    // "maybe", an empty line and "y" are not answers; " no " with spaces around it is.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "Your answer (yes, no or cancel):\n"
                         "Answer yes, no or cancel.\n"
                         "Your answer (yes, no or cancel):\n"
                         "Answer yes, no or cancel.\n"
                         "Your answer (yes, no or cancel):\n"
                         "Answer yes, no or cancel.\n"
                         "Your answer (yes, no or cancel):\n"
                         "\n"
                         "TaxBrokerReport 2025 (original return)\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share, 30-day loss rule: no, not bought or "
                         "sold anywhere else (the open loss is deductible)\n"));
}

TEST(CliReportIntegrationTest, ALossQuestionWithNoInputBlocksAndListsTheRequest) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,30,-300,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,20,200,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    // The input has an answer, but --no-input never reads it.
    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--no-input",
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "no\n");

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_EQ(result.mOut, R"(TaxBrokerReport 2025 (original return)
Input files: 1
  source-0001 history.csv
Reference data: built-in (ib-edavki 22220f5)
ECB rate files: built-in 2016 to 2025

Forms:
  Capital gains (Doh-KDVP): blocked, no XML was written (see the errors below)
  Dividends (Doh-Div): no data, no dividend to report in 2025
  Bank-deposit interest (Doh-DHO): no data, no bank-deposit interest to report in 2025
  Other interest (Doh-Obr): no data, no cash interest or bond coupon to report in 2025

Investments with a sale in 2025: 1
  XX0000000001 Synthetic Share: blocked (loss_eligibility_unresolved)
    sale 2025-03-10, history.csv row 3

Units past the holding period (tax free, not in the XML): 0

Fees in 2025 (information only, not in any form): none
Benefits in 2025 (information only, not in any form): none

Approximate tax for 2025 (information only, FURS makes the real assessment):
  Capital gains: no estimate (the form is not complete)
  Total: no estimate

Private-market events skipped (only a cash amount, no units): 0

Doh-KDVP errors: 1
  diagnostic-0001 loss_eligibility_unresolved, XX0000000001 Synthetic Share, 2025-03-10, history.csv row 3
    Part of this sale was sold at a loss. Answer whether, within 30 days before or after the sale, you also bought or sold this investment anywhere that is not in your files: at another broker, in another account, or after the last day of your export. If you did, the whole open loss is treated as not deductible, and you correct it yourself in eDavki. Until you answer, no Doh-KDVP file is written.

Doh-KDVP warnings: 0

Open questions: 1
  request-0001 loss_eligibility_confirmation_required, XX0000000001 Synthetic Share
  Run the command again in a terminal (without --no-input) to answer them.
)");
    EXPECT_EQ(folder.readOutput("summary_2025.txt"), result.mOut);
}

TEST(CliReportIntegrationTest, ALossQuestionAtTheEndOfTheInputStaysOpen) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,30,-300,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,20,200,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    // The input ends before an answer (Ctrl-D in a terminal).
    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "");

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Your answer (yes, no or cancel):\n"
                         "Input ended: the open questions are listed in the summary.\n"
                         "\n"
                         "TaxBrokerReport 2025 (original return)\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Open questions: 1\n"
                         "  request-0001 loss_eligibility_confirmation_required, XX0000000001 "
                         "Synthetic Share\n"));
    EXPECT_FALSE(contains(result.mOut, "Answered in this run"));
}

TEST(CliReportIntegrationTest, ACancelledLossQuestionBlocksTheReport) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,30,-300,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,20,200,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "cancel\n");

    // A cancel closes the question: the sale gets an error without a request.
    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Doh-KDVP errors: 1\n"
                         "  diagnostic-0001 loss_eligibility_unresolved, XX0000000001 Synthetic "
                         "Share, 2025-03-10, history.csv row 3\n"
                         "    The question about the loss of this sale was closed without an "
                         "answer, so the sale cannot be reported. No Doh-KDVP file was "
                         "written.\n"));
    // The sale's error belongs to the investment, so the exclusion question follows; the input
    // has ended.
    EXPECT_TRUE(
        contains(result.mOut,
                 "Open questions: 1\n"
                 "  request-0001 capital_gains_failure_resolution_required, 1 investment\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Answered in this run: 1\n"
                         "  XX0000000001 Synthetic Share, 30-day loss rule: cancelled\n"));
}

TEST(CliReportIntegrationTest, ALossQuestionWithAKnownPurchaseListsIt) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,30,-300,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,20,200,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2025-03-20T09:00:00Z,2025-03-20,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,3,21,-63,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2025-03-25T09:00:00Z,2025-03-25,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,21,-21,,,EUR,,,,,synthetic-buy-3,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "yes\n");

    // The purchases of 3 units on 2025-03-20 and 1 unit on 2025-03-25 lie in the window, so they
    // block the loss of 3 + 1 = 4 of the 10 units; 10 - 4 = 6 stay open. The answer yes blocks
    // those 6 too, so all 10 are blocked (F10 false) and the row is written whole.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "    sale 2025-03-10: 10.0000 units, 10.0000 at a loss, 6.0000 open; "
                         "window 2025-02-08 to 2025-04-09, purchases in your files that count "
                         "against it, in the units of this sale: 2025-03-20 3.0000 units, "
                         "2025-03-25 1.0000 units\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: listed, 1 sale, 10.0000 units, 10.0000 "
                         "units with a loss blocked by the 30-day rule (F10 false)\n"));
}

TEST(CliReportIntegrationTest, ALossQuestionOfTwoSalesListsBothAndOneAnswerCoversThem) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,30,-300,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-4,20,80,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2025-06-10T09:00:00Z,2025-06-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-6,25,150,,,EUR,,,,,synthetic-sell-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "no\n");

    // Both sales lose (4 x 20 - 4 x 30 = -40, 6 x 25 - 6 x 30 = -30) and no purchase lies in a
    // window: 2025-06-10 is 92 days after 2025-03-10. One question, one answer.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "  Your files cannot decide the loss of 2 sales:\n"
                         "    sale 2025-03-10: 4.0000 units, 4.0000 at a loss, 4.0000 open; "
                         "window 2025-02-08 to 2025-04-09, no purchase in your files counts "
                         "against it\n"
                         "    sale 2025-06-10: 6.0000 units, 6.0000 at a loss, 6.0000 open; "
                         "window 2025-05-11 to 2025-07-10, no purchase in your files counts "
                         "against it\n"));
    EXPECT_TRUE(
        contains(result.mOut, "  XX0000000001 Synthetic Share: listed, 2 sales, 10.0000 units\n"));
}

// Quantity corrections

TEST(CliReportIntegrationTest,
     ADiscardedDigitShortageIsCorrectedAndTheSaleRowHasTheCorrectedUnits) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,0.3333333340,30,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-01-11T09:00:00Z,2025-01-11,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,0.3333333340,30,-10,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2025-01-12T09:00:00Z,2025-01-12,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,0.3333333340,30,-10,,,EUR,,,,,synthetic-buy-3,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1.0000000000,36,36,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // The three purchases of 0.333333334 units are stored as 0.33333333 each. The exact units
    // (1.000000002) cover the sale of 1 unit, so the sale is reduced to the 0.99999999 units that
    // are open, with a warning and without a question.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_FALSE(contains(result.mOut, "Question request-"));
    EXPECT_TRUE(contains(result.mOut, "Doh-KDVP warnings: 1\n"));
    EXPECT_TRUE(contains(result.mOut, "quantity_rounding_reconciled"));

    const auto xml = folder.readOutput("Doh-KDVP_2025.xml");

    EXPECT_TRUE(contains(xml, "<F7>0.99999999</F7>"));
    EXPECT_FALSE(contains(xml, "<F7>1</F7>"));
    expectValidForKdvpSchemas(xml);
}

TEST(CliReportIntegrationTest, AShortageWithoutProofAsksAndEnterTakesTheUnitsLeft) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,0.99999999,30,-30,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1,36,36,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "Question request-0001: the sale of XX0000000001 Synthetic Share on "
                         "2025-03-10 is 1.0000 units, but your earlier purchases left only "
                         "0.99999999 units.\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Answered in this run: 1\n"
                         "  XX0000000001 Synthetic Share, sale on 2025-03-10: sale quantity "
                         "0.99999999 units\n"));
    EXPECT_TRUE(contains(result.mOut, "source_quantity_corrected"));

    const auto xml = folder.readOutput("Doh-KDVP_2025.xml");

    EXPECT_TRUE(contains(xml, "<F7>0.99999999</F7>"));
    expectValidForKdvpSchemas(xml);
}

TEST(CliReportIntegrationTest, AShortageWithoutProofAndNoInputBlocksAndListsTheQuestion) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,0.99999999,30,-30,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1,36,36,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--no-input",
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_TRUE(contains(result.mOut, "Open questions: 1\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  request-0001 quantity_correction_required, XX0000000001 Synthetic "
                         "Share\n"));
    EXPECT_TRUE(contains(result.mOut, "incomplete_history"));
}

TEST(CliReportIntegrationTest, ACancelledQuantityQuestionBlocksTheReportAsMissingHistory) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,0.99999999,30,-30,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1,36,36,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "cancel\n");

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_TRUE(
        contains(result.mOut, "XX0000000001 Synthetic Share, sale on 2025-03-10: cancelled"));
}

TEST(CliReportIntegrationTest, ARowWhoseRoundedUnitValueChangesItsBasisGetsAWarning) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10000,1.01,-10100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,20000,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-30000,1.2,36000,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    // The ratio 3 : 1: 10'000 units become 30'000 and cost EUR 10'100 in all, EUR 0.33666667 each
    // when rounded. 0.33666667 x 30'000 = EUR 10'100.0001, not EUR 10'100.0000.
    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "3 : 1\n\nyes\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut, "Doh-KDVP warnings: 2\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "xml_basis_rounding_difference, XX0000000001 Synthetic Share, "
                         "2022-01-10, history.csv row 2\n"));

    const auto xml = folder.readOutput("Doh-KDVP_2025.xml");

    EXPECT_TRUE(contains(xml, "<F3>30000.0000</F3>"));
    EXPECT_TRUE(contains(xml, "<F4>0.33666667</F4>"));
    expectValidForKdvpSchemas(xml);
}

TEST(CliReportIntegrationTest, ABasisDifferenceIsNotReportedWhenAGateErrorStopsTheXml) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10000,1.01,-10100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,20000,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,PRIVATE_FUND,Synthetic Private Fund,XX0000000009,1,10,-10,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-30000,1.2,36000,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2025-03-11T09:00:00Z,2025-03-11,DEFAULT,TRADING,SELL,PRIVATE_FUND,Synthetic Private Fund,XX0000000009,-1,30,30,,,EUR,,,,,synthetic-sell-2,,,,)",
        });

    // The share row has the basis difference of the test above (0.33666667 x 30'000 =
    // EUR 10'100.0001). The private-fund sale has a gate error, and `fail` keeps it, so no XML is
    // written and the share row is in no file.
    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "3 : 1\n\nyes\nfail\n");

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000009 Synthetic Private Fund: blocked "
                         "(unsupported_tax_treatment)\n"));
    EXPECT_FALSE(contains(result.mOut, "xml_basis_rounding_difference"));
}

TEST(CliReportIntegrationTest, ASplitRatioAnsweredClosesTheQuestion) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    // The ratio 2 : 1, an empty line for the broker's date, and yes to the preview.
    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "2 : 1\n\nyes\n");

    // 1 unit before the split; 1 x 2 / 1 = 2 after it. The dates with 1 unit run from the day
    // after the purchase (2022-01-11) to the day of the sale (2025-03-10): the action comes
    // before the trades of its day, and a later date would put the sale of 2 units before the
    // split. The split is applied (a warning: the user gave the ratio) and the sale uses the
    // changed lot: the purchase row lists the 2 units after the split at EUR 10 / 2 = EUR 5.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    ASSERT_TRUE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_EQ(
        result.mOut,
        R"(Question request-0001: a corporate action of XX0000000001 Synthetic Share on 2023-01-15
  Source: Trade Republic, transaction synthetic-split-1, shares 1 (the broker's own value, not a ratio)
  You held 1.0000 units just before it.
  Enter the ratio from the announcement as new : old, for example 10 : 1 (every old share
  becomes 10 shares; "nine additional shares for every share" is also 10 : 1; a reverse
  split is 1 : 10), or your shares just before and just after it as before -> after, for
  example 0,52 -> 5,2 (a decimal comma or point), or cancel.
Ratio:
Effective date from the announcement (YYYY-MM-DD, 2022-01-11 to 2025-03-10), or empty for 2023-01-15:
After it you hold 2.0000 units (2 : 1 from 2023-01-15).
Is this right? (yes or no):

TaxBrokerReport 2025 (original return)
Input files: 1
  source-0001 history.csv
Reference data: built-in (ib-edavki 22220f5)
ECB rate files: built-in 2016 to 2025

Forms:
  Capital gains (Doh-KDVP): generated, written to Doh-KDVP_2025.xml
  Dividends (Doh-Div): no data, no dividend to report in 2025
  Bank-deposit interest (Doh-DHO): no data, no bank-deposit interest to report in 2025
  Other interest (Doh-Obr): no data, no cash interest or bond coupon to report in 2025

Investments with a sale in 2025: 1
  XX0000000001 Synthetic Share: listed, 1 sale, 2.0000 units

Units past the holding period (tax free, not in the XML): 0

Fees in 2025 (information only, not in any form): none
Benefits in 2025 (information only, not in any form): none

Approximate tax for 2025 (information only, FURS makes the real assessment):
  Capital gains: 12.33 EUR
  Total: 12.33 EUR

Private-market events skipped (only a cash amount, no units): 0

Doh-KDVP errors: 0

Doh-KDVP warnings: 1
  diagnostic-0001 corporate_action_applied, XX0000000001 Synthetic Share, 2023-01-15, history.csv row 3
    The corporate action was applied with the ratio 2 new for 1 old shares from 2023-01-15, as you entered it. The broker did not supply this ratio.

Answered in this run: 1
  XX0000000001 Synthetic Share, corporate action on 2023-01-15: 2 : 1 from 2023-01-15, 2.0000 units after it
)");
    EXPECT_TRUE(result.mOut.ends_with(folder.readOutput("summary_2025.txt")));

    // The purchase row of the 1 unit bought in 2022: 2 units after the split, EUR 5 each, F8 = 2;
    // the sale of 2 units at EUR 30, F8 = 0.
    const auto xml = folder.readOutput("Doh-KDVP_2025.xml");

    EXPECT_TRUE(contains(xml, R"xml(            <Purchase>
              <F1>2022-01-10</F1>
              <F2>B</F2>
              <F3>2.0000</F3>
              <F4>5.0000</F4>
              <F5>0.0000</F5>
            </Purchase>
            <F8>2.0000</F8>
)xml"));
    EXPECT_TRUE(contains(xml, R"xml(            <Sale>
              <F6>2025-03-10</F6>
              <F7>2.0000</F7>
              <F9>30.0000</F9>
              <F10>true</F10>
            </Sale>
            <F8>0.0000</F8>
)xml"));
    expectValidForKdvpSchemas(xml);

    const auto fifoLists = fifoOverKdvpRows(xml);

    ASSERT_EQ(fifoLists.size(), 1U);

    const auto& fifoList = fifoLists.at(0);

    EXPECT_TRUE(fifoList.mProblems.empty());
    // F8: 2, then 2 - 2 = 0.
    EXPECT_EQ(fifoList.mWrittenF8, (std::vector<std::string>{"2", "0"}));
    EXPECT_EQ(fifoList.mCountedF8, (std::vector<std::string>{"2", "0"}));
    // 2 x 30 - 2 x 5 = 50.
    EXPECT_EQ(fifoList.mSaleGains, (std::vector<std::string>{"50"}));
}

TEST(CliReportIntegrationTest, ASplitRatioFromTheSharesBeforeAndAfterIsTheSameRatio) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "1 -> 2.00\n2023-01-15\nyes\n");

    // 1 share before and 2.00 after: 100000000 and 200000000 ticks of 10^-8, reduced to 2 : 1.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut, "After it you hold 2.0000 units (2 : 1 from 2023-01-15).\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Answered in this run: 1\n"
                         "  XX0000000001 Synthetic Share, corporate action on 2023-01-15: 2 : 1 "
                         "from 2023-01-15, 2.0000 units after it\n"));
}

TEST(CliReportIntegrationTest, AReverseSplitFromTheSharesBeforeAndAfterGivesItsRatio) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "10 -> 1\n\nyes\n");

    // 10 shares before, 1 after: 1 : 10, so 10 x 1 / 10 = 1 unit after it.
    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_TRUE(contains(result.mOut, "  You held 10.0000 units just before it.\n"));
    EXPECT_TRUE(
        contains(result.mOut, "After it you hold 1.0000 units (1 : 10 from 2023-01-15).\n"));
}

TEST(CliReportIntegrationTest, AnUnchangedRatioIsRejectedAndAskedAgain) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "5 : 5\n2 : 1\n\nyes\n");

    // 5 : 5 has no preview, so it goes to the session as it is, which rejects it
    // (answer_rejected.ratio_unchanged); the question is asked again, with the same ID.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "Ratio:\n"
                         "The answer to request-0001 has the same number of new and old shares, "
                         "which would not change the position. Enter the ratio from the "
                         "announcement.\n"
                         "\n"
                         "Question request-0001: a corporate action of XX0000000001 Synthetic "
                         "Share on 2023-01-15\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share, corporate action on 2023-01-15: 2 : 1 "
                         "from 2023-01-15, 2.0000 units after it\n"));
}

TEST(CliReportIntegrationTest, AZeroInARatioIsRejectedAndAskedAgain) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "0 : 1\n1 : 0\n2 : 1\n\nyes\n");

    // answer_rejected.ratio_not_positive names the number to correct.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "The number in newShares of the answer to request-0001 must be a whole "
                         "number above 0.\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "The number in oldShares of the answer to request-0001 must be a whole "
                         "number above 0.\n"));
    EXPECT_TRUE(contains(result.mOut, "Answered in this run: 1\n"));
}

TEST(CliReportIntegrationTest, ARatioWhosePositionDoesNotFitIsRejectedAndAskedAgain) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "1000000000000 : 1\n\n2 : 1\n\nyes\n");

    // 1 unit x 10^12 is more than the largest units value (about 9.2 x 10^10), so there is no
    // preview and the session rejects it (answer_rejected.ratio_out_of_range).
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "The ratio in the answer to request-0001 gives a position that cannot "
                         "be represented. Check the numbers.\n"));
    EXPECT_TRUE(contains(result.mOut, "Answered in this run: 1\n"));
}

TEST(CliReportIntegrationTest, ARatioNotConfirmedIsAskedAgain) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "2 : 1\n\nok\nno\n3 : 1\n\nyes\n");

    // "ok" is not an answer to the preview; no goes back to the ratio.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "After it you hold 2.0000 units (2 : 1 from 2023-01-15).\n"
                         "Is this right? (yes or no):\n"
                         "Answer yes or no.\n"
                         "Is this right? (yes or no):\n"
                         "Ratio:\n"));
    EXPECT_TRUE(contains(result.mOut, "After it you hold 3.0000 units (3 : 1 from 2023-01-15).\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "    The corporate action was applied with the ratio 3 new for 1 old "
                         "shares from 2023-01-15, as you entered it."));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share, corporate action on 2023-01-15: 3 : 1 "
                         "from 2023-01-15, 3.0000 units after it\n"));
}

TEST(CliReportIntegrationTest, AnEffectiveDateOutsideTheRangeIsRejectedAndAskedAgain) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "2 : 1\n15.01.2023\n2025-03-11\n2 : 1\n2025-03-10\nyes\n");

    // 15.01.2023 is not a date in the form YYYY-MM-DD. 2025-03-11 is one day after the range
    // (the sale of 2025-03-10 would come before the split), so it has no preview and the session
    // rejects it (answer_rejected.effective_date_out_of_range). 2025-03-10, the last day, is
    // accepted.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "Effective date from the announcement (YYYY-MM-DD, 2022-01-11 to "
                         "2025-03-10), or empty for 2023-01-15:\n"
                         "Enter the date as YYYY-MM-DD.\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Effective date from the announcement (YYYY-MM-DD, 2022-01-11 to "
                         "2025-03-10), or empty for 2023-01-15:\n"
                         "The effective date in the answer to request-0001 must be from "
                         "2022-01-11 to 2025-03-10."));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share, corporate action on 2023-01-15: 2 : 1 "
                         "from 2025-03-10, 2.0000 units after it\n"));
}

TEST(CliReportIntegrationTest, AnUnreadableRatioIsAskedAgainWithoutAnAnswer) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "ten\n2.5 : 1\n-2 : 1\n+2 : 1\n: 1\n2 : one\none -> 2\n"
                            "1 -> 2.000000001\n2 : 1\n\nyes\n");

    // None of the first eight lines reaches the session, so the question is shown only once.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "Ratio:\n"
                         "Enter the ratio as new : old, the shares as before -> after, or "
                         "cancel.\n"
                         "Ratio:\n"
                         "Enter whole numbers, for example 10 : 1.\n"
                         "Ratio:\n"
                         "Enter whole numbers, for example 10 : 1.\n"
                         "Ratio:\n"
                         "Enter whole numbers, for example 10 : 1.\n"
                         "Ratio:\n"
                         "Enter whole numbers, for example 10 : 1.\n"
                         "Ratio:\n"
                         "Enter whole numbers, for example 10 : 1.\n"
                         "Ratio:\n"
                         "Enter the shares as numbers above 0 with up to 8 decimals, for example "
                         "0,52 -> 5,2.\n"
                         "Ratio:\n"
                         "Enter the shares as numbers above 0 with up to 8 decimals, for example "
                         "0,52 -> 5,2.\n"
                         "Ratio:\n"
                         "Effective date"));
    EXPECT_EQ(result.mOut.find("Question request-0001"),
              result.mOut.rfind("Question request-0001"));
    EXPECT_TRUE(contains(result.mOut, "Answered in this run: 1\n"));
}

TEST(CliReportIntegrationTest, ShareCountsOfZeroOrBelowAreAskedAgainWithoutAnAnswer) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "0 -> 5\n-1 -> 2\n1 -> 0\n1 -> 2\n\nyes\n");

    // The command refuses the first three lines itself, so the session's message about
    // oldShares or newShares never appears. 1 -> 2 is then 2 : 1.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "Ratio:\n"
                         "Enter the shares as numbers above 0 with up to 8 decimals, for example "
                         "0,52 -> 5,2.\n"
                         "Ratio:\n"
                         "Enter the shares as numbers above 0 with up to 8 decimals, for example "
                         "0,52 -> 5,2.\n"
                         "Ratio:\n"
                         "Enter the shares as numbers above 0 with up to 8 decimals, for example "
                         "0,52 -> 5,2.\n"
                         "Ratio:\n"
                         "Effective date"));
    EXPECT_FALSE(contains(result.mOut, "must be a whole number above 0"));
    EXPECT_EQ(result.mOut.find("Question request-0001"),
              result.mOut.rfind("Question request-0001"));
    EXPECT_TRUE(contains(result.mOut, "After it you hold 2.0000 units (2 : 1 from 2023-01-15).\n"));
}

TEST(CliReportIntegrationTest, ShareCountsWithADecimalCommaGiveTheirRatio) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "0,52 -> 5,2\n\nyes\n");

    // 0,52 is 0.52 and 5,2 is 5.2: 52000000 and 520000000 ticks of 10^-8, reduced to 10 : 1.
    // 1 unit before the split, so 1 x 10 / 1 = 10 units after it.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(
        contains(result.mOut, "After it you hold 10.0000 units (10 : 1 from 2023-01-15).\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Answered in this run: 1\n"
                         "  XX0000000001 Synthetic Share, corporate action on 2023-01-15: 10 : 1 "
                         "from 2023-01-15, 10.0000 units after it\n"));
}

TEST(CliReportIntegrationTest, AShareCountWithACommaAndAPointIsAskedAgain) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "1.000,5 -> 2\n2 : 1\n\nyes\n");

    // A comma and a point in one number could be digit grouping, which is never read.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "Ratio:\n"
                         "Enter the shares as numbers above 0 with up to 8 decimals, for example "
                         "0,52 -> 5,2.\n"
                         "Ratio:\n"
                         "Effective date"));
    EXPECT_TRUE(contains(result.mOut, "After it you hold 2.0000 units (2 : 1 from 2023-01-15).\n"));
}

TEST(CliReportIntegrationTest, AnUnusualRatioIsWarnedAboutBeforeThePreview) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "1001 : 1\n\nyes\n");

    // 1001 is above the limit of 1000 for a reduced number; the answer is still accepted.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "This ratio looks unusual: check the numbers.\n"
                         "After it you hold 1001.0000 units (1001 : 1 from 2023-01-15).\n"));
    EXPECT_TRUE(contains(result.mOut, "Answered in this run: 1\n"));
}

TEST(CliReportIntegrationTest, ACancelledRatioQuestionBlocksTheReport) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "Cancel\n");

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_TRUE(
        contains(result.mOut,
                 "Doh-KDVP errors: 1\n"
                 "  diagnostic-0001 corporate_action_ambiguous, XX0000000001 Synthetic "
                 "Share, 2023-01-15, history.csv row 3\n"
                 "    The question about the corporate action of this investment was "
                 "closed without an answer, so the sales of this investment cannot be reported. "
                 "No Doh-KDVP file was written.\n"));
    EXPECT_TRUE(
        contains(result.mOut,
                 "Open questions: 1\n"
                 "  request-0001 capital_gains_failure_resolution_required, 1 investment\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Answered in this run: 1\n"
                         "  XX0000000001 Synthetic Share, corporate action on 2023-01-15: "
                         "cancelled\n"));
}

TEST(CliReportIntegrationTest, ASplitWithNoInputBlocksAndListsTheQuestion) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--no-input",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "2 : 1\n\nyes\n");

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(contains(result.mOut, "Question"));
    EXPECT_TRUE(contains(result.mOut,
                         "Doh-KDVP warnings: 0\n"
                         "\n"
                         "Open questions: 1\n"
                         "  request-0001 corporate_action_ratio_required, XX0000000001 Synthetic "
                         "Share\n"
                         "  Run the command again in a terminal (without --no-input) to answer "
                         "them.\n"));
    EXPECT_EQ(folder.readOutput("summary_2025.txt"), result.mOut);
}

TEST(CliReportIntegrationTest, AnInputEndingInTheMiddleOfARatioLeavesTheQuestionOpen) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    // Each run ends at another step: after the ratio, after the date, before the preview answer.
    const auto afterRatio = run({"report",
                                 "--year",
                                 "2025",
                                 "--taxpayer",
                                 taxpayer,
                                 "--out",
                                 folder.outputDirectory(),
                                 "--trade-republic",
                                 history},
                                "2 : 1\n");
    const auto afterDate = run({"report",
                                "--year",
                                "2025",
                                "--taxpayer",
                                taxpayer,
                                "--out",
                                folder.outputDirectory(),
                                "--trade-republic",
                                history},
                               "2 : 1\n\n");
    const auto beforeAnything = run({"report",
                                     "--year",
                                     "2025",
                                     "--taxpayer",
                                     taxpayer,
                                     "--out",
                                     folder.outputDirectory(),
                                     "--trade-republic",
                                     history},
                                    "");

    EXPECT_EQ(afterRatio.mExitCode, kExitBlocked);
    EXPECT_TRUE(contains(afterRatio.mOut,
                         "2023-01-15:\n"
                         "Input ended: the open questions are listed in the summary.\n"));
    EXPECT_TRUE(contains(afterRatio.mOut, "Open questions: 1\n"));

    EXPECT_EQ(afterDate.mExitCode, kExitBlocked);
    EXPECT_TRUE(contains(afterDate.mOut,
                         "Is this right? (yes or no):\n"
                         "Input ended: the open questions are listed in the summary.\n"));
    EXPECT_TRUE(contains(afterDate.mOut, "Open questions: 1\n"));

    EXPECT_EQ(beforeAnything.mExitCode, kExitBlocked);
    EXPECT_TRUE(contains(beforeAnything.mOut,
                         "Ratio:\n"
                         "Input ended: the open questions are listed in the summary.\n"));
    EXPECT_TRUE(contains(beforeAnything.mOut, "Open questions: 1\n"));
}

TEST(CliReportIntegrationTest, TwoQuestionsAreAskedInRequestOrder) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Fund,XX0000000002,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Fund,XX0000000002,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,30,-300,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,20,200,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2025-03-20T09:00:00Z,2025-03-20,DEFAULT,TRADING,SELL,STOCK,Synthetic Fund,XX0000000002,-2,30,60,,,EUR,,,,,synthetic-sell-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "2 : 1\n\nyes\nno\n");

    // Requests are in source order: the split (row 3) before the loss sale (row 5). After the
    // first answer the run is calculated again, so the loss question is then request-0001. Both
    // answers are given, so both investments are listed.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "Question request-0001: a corporate action of XX0000000002 Synthetic "
                         "Fund on 2023-01-15\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Is this right? (yes or no):\n"
                         "\n"
                         "Question request-0001: the 30-day loss rule for XX0000000001 "
                         "Synthetic Share\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Investments with a sale in 2025: 2\n"
                         "  XX0000000001 Synthetic Share: listed, 1 sale, 10.0000 units\n"
                         "  XX0000000002 Synthetic Fund: listed, 1 sale, 2.0000 units\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Answered in this run: 2\n"
                         "  XX0000000002 Synthetic Fund, corporate action on 2023-01-15: 2 : 1 "
                         "from 2023-01-15, 2.0000 units after it\n"
                         "  XX0000000001 Synthetic Share, 30-day loss rule: no, not bought or "
                         "sold anywhere else (the open loss is deductible)\n"));
}

TEST(CliReportIntegrationTest, NoAnswerIsSavedAndTheNextRunAsksAgain) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,30,-300,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,20,200,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto answered = run({"report",
                               "--year",
                               "2025",
                               "--taxpayer",
                               taxpayer,
                               "--out",
                               folder.outputDirectory(),
                               "--trade-republic",
                               history},
                              "no\n");

    // Only the two output files, and the input folder has only what the test wrote.
    EXPECT_EQ(answered.mExitCode, kExitSuccess);
    EXPECT_EQ(folder.fileNames("out"),
              (std::vector<std::string>{"Doh-KDVP_2025.xml", "summary_2025.txt"}));
    EXPECT_EQ(folder.fileNames(""),
              (std::vector<std::string>{"history.csv", "out", "taxpayer.json"}));

    const auto again = run({"report",
                            "--year",
                            "2025",
                            "--taxpayer",
                            taxpayer,
                            "--no-input",
                            "--out",
                            folder.outputDirectory(),
                            "--trade-republic",
                            history});

    // The second run knows nothing of the first answer: the question is open again, the report
    // is blocked and the XML of the first run is kept.
    EXPECT_EQ(again.mExitCode, kExitBlocked);
    EXPECT_TRUE(contains(again.mOut,
                         "Open questions: 1\n"
                         "  request-0001 loss_eligibility_confirmation_required, XX0000000001 "
                         "Synthetic Share\n"));
    EXPECT_FALSE(contains(again.mOut, "Answered in this run"));
    EXPECT_EQ(folder.fileNames("out"),
              (std::vector<std::string>{"Doh-KDVP_2025.xml", "summary_2025.txt"}));
}

TEST(CliReportIntegrationTest, NoSplitAnswerIsSavedAndTheNextRunAsksAgain) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2022-01-10T09:00:00Z,2022-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-01-15T09:00:00Z,2023-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    // The ratio 2 : 1, an empty line for the broker's date, and yes to the preview.
    const auto answered = run({"report",
                               "--year",
                               "2025",
                               "--taxpayer",
                               taxpayer,
                               "--out",
                               folder.outputDirectory(),
                               "--trade-republic",
                               history},
                              "2 : 1\n\nyes\n");

    // Only the two output files, and the input folder has only what the test wrote.
    EXPECT_EQ(answered.mExitCode, kExitSuccess);
    EXPECT_EQ(folder.fileNames("out"),
              (std::vector<std::string>{"Doh-KDVP_2025.xml", "summary_2025.txt"}));
    EXPECT_EQ(folder.fileNames(""),
              (std::vector<std::string>{"history.csv", "out", "taxpayer.json"}));

    const auto again = run({"report",
                            "--year",
                            "2025",
                            "--taxpayer",
                            taxpayer,
                            "--no-input",
                            "--out",
                            folder.outputDirectory(),
                            "--trade-republic",
                            history});

    // The second run knows nothing of the first answer: the question is open again, the report
    // is blocked and the XML of the first run is kept.
    EXPECT_EQ(again.mExitCode, kExitBlocked);
    EXPECT_TRUE(contains(again.mOut,
                         "Open questions: 1\n"
                         "  request-0001 corporate_action_ratio_required, XX0000000001 "
                         "Synthetic Share\n"));
    EXPECT_FALSE(contains(again.mOut, "Answered in this run"));
    EXPECT_EQ(folder.fileNames("out"),
              (std::vector<std::string>{"Doh-KDVP_2025.xml", "summary_2025.txt"}));
}

TEST(CliReportIntegrationTest, ARunWithoutQuestionsAsksNothing) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,20,200,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "no\n");

    // A gain: 10 x 20 - 10 x 10 = +100, so no question, and the output is only the summary.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_EQ(folder.readOutput("summary_2025.txt"), result.mOut);
    EXPECT_FALSE(contains(result.mOut, "Question"));
    EXPECT_FALSE(contains(result.mOut, "Answered in this run"));
    EXPECT_FALSE(contains(result.mOut, "Open questions"));
}

TEST(CliReportIntegrationTest, ProfitableSaleWithABlockedLossMakingPortionIsTwoSaleRows) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-02-10T09:00:00Z,2025-02-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,40,-40,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "yes\n");

    // Portions: 30 - 10 = +20 and 30 - 40 = -10. The sale gains 10 overall. The sale empties the
    // holding, so the purchase of 2025-02-10 is no replacement (FURS example 14) and the loss
    // unit is open. The answer yes blocks it and not the profitable unit: two rows, the
    // profitable unit first.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): generated, written to Doh-KDVP_2025.xml\n"));
    EXPECT_TRUE(contains(result.mOut, "Answered in this run: 1\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: listed, 1 sale, 2.0000 units, 1.0000 "
                         "units with a loss blocked by the 30-day rule (F10 false)\n"));

    const auto xml = folder.readOutput("Doh-KDVP_2025.xml");

    EXPECT_TRUE(contains(xml, R"xml(            <Sale>
              <F6>2025-03-10</F6>
              <F7>1.0000</F7>
              <F9>30.0000</F9>
              <F10>true</F10>
            </Sale>
            <F8>1.0000</F8>
          </Row>
          <Row>
            <ID>3</ID>
            <Sale>
              <F6>2025-03-10</F6>
              <F7>1.0000</F7>
              <F9>30.0000</F9>
              <F10>false</F10>
            </Sale>
            <F8>0.0000</F8>
)xml"));
    expectValidForKdvpSchemas(xml);

    const auto fifoLists = fifoOverKdvpRows(xml);

    ASSERT_EQ(fifoLists.size(), 1U);

    const auto& fifoList = fifoLists.at(0);

    EXPECT_TRUE(fifoList.mProblems.empty());
    // F8: 1, 1 + 1 = 2, 2 - 1 = 1, 1 - 1 = 0.
    EXPECT_EQ(fifoList.mWrittenF8, (std::vector<std::string>{"1", "2", "1", "0"}));
    EXPECT_EQ(fifoList.mCountedF8, (std::vector<std::string>{"1", "2", "1", "0"}));
    // 1 x (30 - 10) = 20 and 1 x (30 - 40) = -10.
    EXPECT_EQ(fifoList.mSaleGains, (std::vector<std::string>{"20", "-10"}));
}

TEST(CliReportIntegrationTest, AnAdjustedUnitValueThatDoesNotFitBlocksTheReport) {
    // 1 unit bought at EUR 92,233,720,368 (just below the largest UnitPrice) and a 1 : 2 reverse
    // split: 0.5 units at EUR 184,467,440,736 each, which F4 cannot hold. The error names this
    // investment, so the exclusion question is asked first (answer fail: no Doh-KDVP). The sale is
    // a loss against that value, so the loss question follows; the answer no changes nothing.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,92233720368,-92233720368,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-01T09:00:00Z,2024-03-01,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,1,,,,,,,,,,synthetic-split-1,,,,)",
            R"(2024-04-02T09:00:00Z,2024-04-02,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-0.5,92233720368,46116860184,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "1 : 2\n\nyes\nfail\nno\n");

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: blocked "
                         "(corporate_action_unrepresentable)\n"
                         "    sale 2024-04-02, history.csv row 4\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "corporate_action_unrepresentable, XX0000000001 Synthetic Share, "
                         "2024-04-02, history.csv row 4\n"
                         "    After a split or reverse split the value of one unit of this "
                         "investment is too large for a Doh-KDVP row, so the sales of this "
                         "investment cannot be reported. No Doh-KDVP file was written.\n"));
}

TEST(CliReportIntegrationTest, ALossBlockedByAJanuaryPurchaseIsWritten) {
    // tax_rules.md: buy 100 in September 2023, sell 4 at a loss on 2024-12-20, buy 4 on
    // 2025-01-05. The January purchase blocks the whole loss, so the command needs no answer.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2023-09-01T09:00:00Z,2023-09-01,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,100,10,-1000,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-12-20T09:00:00Z,2024-12-20,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-4,8,32,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2025-01-05T09:00:00Z,2025-01-05,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,4,8,-32,,,EUR,,,,,synthetic-buy-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: listed, 1 sale, 4.0000 units, 4.0000 "
                         "units with a loss blocked by the 30-day rule (F10 false)\n"));
    EXPECT_TRUE(contains(result.mOut, "Doh-KDVP errors: 0\n"));

    const auto xml = folder.readOutput("Doh-KDVP_2024.xml");

    EXPECT_TRUE(contains(xml, "<F10>false</F10>"));
    EXPECT_FALSE(contains(xml, "<F1>2025-01-05</F1>"));
    expectValidForKdvpSchemas(xml);
}

/// An ECB rate file of 2025 with invented USD rates (1 EUR = rate USD), in the format of the ECB
/// Data Portal: row 2 is 2025-01-02, row 3 is 2025-01-03, row 4 is 2025-01-06, row 5 is
/// 2025-01-10, row 6 is 2025-03-10 and row 7 is 2025-12-31. The first and last days make the
/// file count as a whole year.
constexpr std::string_view kEcbUsd2025 =
    R"(KEY,FREQ,CURRENCY,CURRENCY_DENOM,EXR_TYPE,EXR_SUFFIX,TIME_PERIOD,OBS_VALUE,OBS_STATUS
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2025-01-02,1.25,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2025-01-03,1.25,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2025-01-06,1.25,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2025-01-10,1.25,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2025-03-10,1.1,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2025-12-31,1.2,A
)";

/// The same invented rates for the year 2015, which has no built-in rates: row 2 is 2015-01-02,
/// row 5 is 2015-01-10 and row 6 is 2015-03-10 (1.25, 1.25 and 1.1), the last row is 2015-12-31.
constexpr std::string_view kEcbUsd2015 =
    R"(KEY,FREQ,CURRENCY,CURRENCY_DENOM,EXR_TYPE,EXR_SUFFIX,TIME_PERIOD,OBS_VALUE,OBS_STATUS
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2015-01-02,1.25,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2015-01-03,1.25,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2015-01-06,1.25,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2015-01-10,1.25,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2015-03-10,1.1,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2015-12-31,1.2,A
)";

TEST(CliReportIntegrationTest, ForeignTradesAreConvertedAtTheEcbRateOfTheirOwnDay) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto rates = folder.writeText("rates.csv", kEcbUsd2025);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,30,-300,,,USD,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,33,330,,,USD,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--ecb-rates",
                             rates,
                             "--trade-republic",
                             history});

    // Purchase: USD 30 / 1.25 = EUR 24 per unit. Sale: USD 33 / 1.10 = EUR 30 per unit. The
    // gain is 10 x (30 - 24) = EUR 60. F4 x F3 = 24 x 10 = 240 is the basis: no rounding warning.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(result.mErr.empty());
    EXPECT_TRUE(contains(result.mOut,
                         "Official exchange rates used (ECB reference rates, 1 EUR = rate in the "
                         "currency):\n"
                         "  USD 2025-01-10: 1 EUR = 1.25000000 USD (rates.csv row 5)\n"
                         "  USD 2025-03-10: 1 EUR = 1.10000000 USD (rates.csv row 6)\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "ECB rate files: built-in 2016 to 2024; supplied: rates.csv (2025, "
                         "replaces the built-in year)\n"));
    EXPECT_TRUE(contains(result.mOut, "Doh-KDVP warnings: 0\n"));

    const auto xml = folder.readOutput("Doh-KDVP_2025.xml");

    EXPECT_TRUE(contains(xml,
                         "              <F1>2025-01-10</F1>\n"
                         "              <F2>B</F2>\n"
                         "              <F3>10.0000</F3>\n"
                         "              <F4>24.0000</F4>\n"));
    EXPECT_TRUE(contains(xml,
                         "              <F6>2025-03-10</F6>\n"
                         "              <F7>10.0000</F7>\n"
                         "              <F9>30.0000</F9>\n"
                         "              <F10>true</F10>\n"));
    expectValidForKdvpSchemas(xml);

    const auto fifoLists = fifoOverKdvpRows(xml);

    ASSERT_EQ(fifoLists.size(), 1U);
    EXPECT_TRUE(fifoLists.at(0).mProblems.empty());
    // 10 x 30 - 10 x 24 = 60.
    EXPECT_EQ(fifoLists.at(0).mSaleGains, (std::vector<std::string>{"60"}));
}

TEST(CliReportIntegrationTest, AForeignTradeUsesTheBuiltInRateWhenNoRateFileIsGiven) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,30,-300,,,USD,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,33,330,,,USD,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // ECB rates (USD per 1 EUR): 2025-01-10 is 1.0304 (row 7148 of the built-in file) and
    // 2025-03-10 is 1.0845 (row 7189). Purchase: USD 30 / 1.0304 = EUR 29.11490683 per unit.
    // Sale: USD 33 / 1.0845 = EUR 30.42876902 per unit (both rounded to 8 decimals).
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(result.mErr.empty());
    EXPECT_TRUE(contains(result.mOut, "ECB rate files: built-in 2016 to 2025\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Official exchange rates used (ECB reference rates, 1 EUR = rate in the "
                         "currency):\n"
                         "  USD 2025-01-10: 1 EUR = 1.03040000 USD (rates_2025.csv row 7148, "
                         "built-in)\n"
                         "  USD 2025-03-10: 1 EUR = 1.08450000 USD (rates_2025.csv row 7189, "
                         "built-in)\n"));
    EXPECT_TRUE(contains(result.mOut, "Doh-KDVP warnings: 0\n"));

    const auto xml = folder.readOutput("Doh-KDVP_2025.xml");

    EXPECT_TRUE(contains(xml, "<F4>29.11490683</F4>"));
    EXPECT_TRUE(contains(xml, "<F9>30.42876902</F9>"));
    expectValidForKdvpSchemas(xml);
}

TEST(CliReportIntegrationTest, ASuppliedFileOfAnotherYearIsListedAsSupplied) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto rates = folder.writeText("rates_2015.csv", kEcbUsd2015);
    const auto history = folder.writeCsv("history.csv", {});

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--ecb-rates",
                             rates,
                             "--trade-republic",
                             history});

    // 2015 is not built in, so the file is added and replaces nothing.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "ECB rate files: built-in 2016 to 2025; supplied: rates_2015.csv "
                         "(2015)\n"));
}

TEST(CliReportIntegrationTest, ASuppliedFileInTheMiddleOfTheBuiltInYearsSplitsTheirRange) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto rates = folder.writeText(
        "rates_2020.csv",
        R"(KEY,FREQ,CURRENCY,CURRENCY_DENOM,EXR_TYPE,EXR_SUFFIX,TIME_PERIOD,OBS_VALUE,OBS_STATUS
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2020-01-02,1.1,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2020-12-31,1.2,A
)");
    const auto history = folder.writeCsv("history.csv", {});

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--ecb-rates",
                             rates,
                             "--trade-republic",
                             history});

    // The built-in 2020 is replaced, so the built-in years in use are 2016 to 2019 and 2021 to
    // 2025.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "ECB rate files: built-in 2016 to 2019, 2021 to 2025; supplied: "
                         "rates_2020.csv (2020, replaces the built-in year)\n"));
}

TEST(CliReportIntegrationTest, NoReferenceFilesUseTheBuiltInReferenceData) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut, "Reference data: built-in (ib-edavki 22220f5)\n"));
}

TEST(CliReportIntegrationTest, ASuppliedReferenceFileIsListedAsSupplied) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});
    const auto payers = folder.writeText(
        "payers.csv",
        "isin,name,tax_number,address,country,instrument_kind,verified_on,isin_source,source,"
        "source_revision\n"
        "XX0000000010,Payer A,,1 Main Street,IE,,,issuer,manual,\n");

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--reference-files",
                             payers,
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(result.mErr.empty());
    EXPECT_TRUE(contains(result.mOut,
                         "Reference data: payers.csv supplied; relief_statements.csv, "
                         "broker_payers.csv built-in\n"));
}

TEST(CliReportIntegrationTest, ThreeSuppliedReferenceFilesAreAllListedAsSupplied) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});
    const auto payers = folder.writeText(
        "payers.csv",
        "isin,name,tax_number,address,country,instrument_kind,verified_on,isin_source,source,"
        "source_revision\n"
        "XX0000000010,Payer A,,1 Main Street,IE,,,issuer,manual,\n");
    const auto relief = folder.writeText("relief_statements.csv",
                                         "country,income,statement,source,source_revision\n"
                                         "BE,dividend,Treaty text,manual,\n");
    const auto broker =
        folder.writeText("broker_payers.csv",
                         "broker,code,name,tax_number,address,country,source,source_revision\n"
                         "IBKR,IB-X,Broker X,123,1 Main Street,GB,manual,\n");

    const auto result = run({"report",
                             "--reference-files",
                             payers,
                             relief,
                             broker,
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(
        result.mOut,
        "Reference data: payers.csv, relief_statements.csv, broker_payers.csv supplied\n"));
}

TEST(CliReportIntegrationTest, ABrokenReferenceFileFailsTheRunAndNamesFileAndRow) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});
    // Row 2 has an ISIN with a wrong check digit (XX0000000010 is the valid one).
    const auto payers = folder.writeText(
        "payers.csv",
        "isin,name,tax_number,address,country,instrument_kind,verified_on,isin_source,source,"
        "source_revision\n"
        "XX0000000011,Payer A,,1 Main Street,IE,,,issuer,manual,\n");

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--reference-files",
                             payers,
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mOut.empty());
    EXPECT_EQ(result.mErr,
              "taxbroker: the reference file payers.csv is not valid (row 2): The ISIN is not "
              "valid (format or check digit). The reference data was not loaded.\n"
              "Run 'taxbroker report --help' for the usage.\n");
    EXPECT_FALSE(std::filesystem::exists(folder.outputDirectory()));
}

TEST(CliReportIntegrationTest, AReferenceFileWithAnotherNameFailsTheRun) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});
    const auto payers = folder.writeText("payer.csv", "isin\n");

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--reference-files",
                             payers,
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mOut.empty());
    EXPECT_EQ(result.mErr,
              "taxbroker: The reference file "
              "payer.csv is not named payers.csv, relief_statements.csv or broker_payers.csv. "
              "The reference data was not loaded.\n"
              "Run 'taxbroker report --help' for the usage.\n");
    EXPECT_FALSE(std::filesystem::exists(folder.outputDirectory()));
}

TEST(CliReportIntegrationTest, ARateFromAnEarlierDayIsUsedWithAWarning) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto rates = folder.writeText("rates.csv", kEcbUsd2025);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            // 2025-01-11 is a Saturday: the last earlier ECB rate is the one of 2025-01-10.
            R"(2025-01-11T09:00:00Z,2025-01-11,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,30,-300,,,USD,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,33,330,,,USD,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--ecb-rates",
                             rates,
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut, "Doh-KDVP warnings: 0\n"));
    EXPECT_FALSE(contains(result.mOut, "official_rate_from_nearby_date"));
    EXPECT_TRUE(contains(result.mOut,
                         "  USD 2025-01-11: 1 EUR = 1.25000000 USD (rate of 2025-01-10) "
                         "(rates.csv row 5)\n"));
    EXPECT_TRUE(contains(folder.readOutput("Doh-KDVP_2025.xml"), "<F4>24.0000</F4>"));
}

/// An ECB rate file of 2024 with invented USD rates: row 2 is 2024-01-02, row 3 is 2024-06-10 and
/// row 4 is 2024-12-31. The first and last days make the file count as a whole year.
constexpr std::string_view kEcbUsd2024 =
    R"(KEY,FREQ,CURRENCY,CURRENCY_DENOM,EXR_TYPE,EXR_SUFFIX,TIME_PERIOD,OBS_VALUE,OBS_STATUS
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2024-01-02,1.2,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2024-06-10,1.2,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2024-12-31,1.2,A
)";

TEST(CliReportIntegrationTest, AnEarlierYearPurchaseUsesTheRateFileOfItsYear) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto rates2024 = folder.writeText("rates_2024.csv", kEcbUsd2024);
    const auto rates2025 = folder.writeText("rates_2025.csv", kEcbUsd2025);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-06-10T09:00:00Z,2024-06-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,30,-300,,,USD,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,33,330,,,USD,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--ecb-rates",
                             rates2024,
                             "--ecb-rates",
                             rates2025,
                             "--trade-republic",
                             history});

    // Purchase: USD 30 / 1.20 (rate of 2024-06-10) = EUR 25 per unit. Sale: USD 33 / 1.10 (rate
    // of 2025-03-10) = EUR 30 per unit. The gain is 10 x (30 - 25) = EUR 50.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(result.mErr.empty());
    EXPECT_TRUE(contains(result.mOut,
                         "  USD 2024-06-10: 1 EUR = 1.20000000 USD (rates_2024.csv row 3)\n"
                         "  USD 2025-03-10: 1 EUR = 1.10000000 USD (rates_2025.csv row 6)\n"));
    EXPECT_TRUE(contains(result.mOut, "Doh-KDVP warnings: 0\n"));

    const auto xml = folder.readOutput("Doh-KDVP_2025.xml");

    EXPECT_TRUE(contains(xml, "<F4>25.0000</F4>"));
    EXPECT_TRUE(contains(xml, "<F9>30.0000</F9>"));
    expectValidForKdvpSchemas(xml);

    const auto fifoLists = fifoOverKdvpRows(xml);

    ASSERT_EQ(fifoLists.size(), 1U);
    EXPECT_TRUE(fifoLists.at(0).mProblems.empty());
    EXPECT_EQ(fifoLists.at(0).mSaleGains, (std::vector<std::string>{"50"}));
}

TEST(CliReportIntegrationTest, AnEarlierYearPurchaseWithoutItsRateFileBlocksTheReport) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto rates2015 = folder.writeText("rates_2015.csv", kEcbUsd2015);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2014-06-10T09:00:00Z,2014-06-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,30,-300,,,USD,,,,,synthetic-buy-1,,,,)",
            R"(2015-03-10T09:00:00Z,2015-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,33,330,,,USD,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2015",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--ecb-rates",
                             rates2015,
                             "--trade-republic",
                             history});

    // The sale of 2015 has its rate, but the purchase of 2014 is part of FIFO and has none.
    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2015.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "  diagnostic-0001 missing_exchange_rate, XX0000000001 Synthetic Share, "
                         "2014-06-10, history.csv row 2\n"
                         "    There is no official exchange rate for USD on 2014-06-10, and the "
                         "ECB rate file for 2014 is not loaded."));
    // The summary says which file to load, right under the status line.
    EXPECT_TRUE(contains(result.mOut,
                         "  Capital gains (Doh-KDVP): blocked, no XML was written (see the errors "
                         "below)\n"
                         "  Dividends (Doh-Div): no data, no dividend to report in 2015\n"
                         "  Bank-deposit interest (Doh-DHO): no data, no bank-deposit interest to "
                         "report in 2015\n"
                         "  Other interest (Doh-Obr): no data, no cash interest or bond coupon to "
                         "report in 2015\n"
                         "  ECB rate files to load: 2014\n"));
}

TEST(CliReportIntegrationTest, TheSummaryListsEveryMissingRateFileYearAtOnce) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto rates2015 = folder.writeText("rates_2015.csv", kEcbUsd2015);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2013-06-12T09:00:00Z,2013-06-12,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,5,30,-150,,,USD,,,,,synthetic-buy-1,,,,)",
            R"(2014-06-10T09:00:00Z,2014-06-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,5,30,-150,,,USD,,,,,synthetic-buy-2,,,,)",
            R"(2015-03-10T09:00:00Z,2015-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,33,330,,,USD,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2015",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--ecb-rates",
                             rates2015,
                             "--trade-republic",
                             history});

    // FIFO stops at the purchase of 2013, so the error names 2013 only. The summary lists both
    // files that are not loaded, so one more run is enough.
    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2015.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "  Capital gains (Doh-KDVP): blocked, no XML was written (see the errors "
                         "below)\n"
                         "  Dividends (Doh-Div): no data, no dividend to report in 2015\n"
                         "  Bank-deposit interest (Doh-DHO): no data, no bank-deposit interest to "
                         "report in 2015\n"
                         "  Other interest (Doh-Obr): no data, no cash interest or bond coupon to "
                         "report in 2015\n"
                         "  ECB rate files to load: 2013, 2014\n"));
    EXPECT_TRUE(contains(result.mOut, "ECB rate file for 2013 is not loaded."));
    EXPECT_TRUE(contains(result.mOut, "official_rate_files_required"));
    EXPECT_TRUE(contains(result.mOut,
                         "The ECB rate files for 2013, 2014 are not loaded, but investments sold "
                         "in the year have trades that need rates from them."));
}

TEST(CliReportIntegrationTest, AnEurPurchaseAndAForeignSaleOfOneInvestmentShareOnePool) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto rates = folder.writeText("rates.csv", kEcbUsd2025);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,24,-240,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,33,330,,,USD,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--ecb-rates",
                             rates,
                             "--trade-republic",
                             history});

    // Purchase in EUR: EUR 24 per unit, no rate. Sale: USD 33 / 1.10 = EUR 30 per unit.
    // The gain is 10 x (30 - 24) = EUR 60.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(
        contains(result.mOut, "  USD 2025-03-10: 1 EUR = 1.10000000 USD (rates.csv row 6)\n"));
    EXPECT_FALSE(contains(result.mOut, "USD 2025-01-10"));

    const auto xml = folder.readOutput("Doh-KDVP_2025.xml");

    EXPECT_TRUE(contains(xml, "<F4>24.0000</F4>"));
    EXPECT_TRUE(contains(xml, "<F9>30.0000</F9>"));
    expectValidForKdvpSchemas(xml);

    const auto fifoLists = fifoOverKdvpRows(xml);

    ASSERT_EQ(fifoLists.size(), 1U);
    EXPECT_EQ(fifoLists.at(0).mSaleGains, (std::vector<std::string>{"60"}));
}

TEST(CliReportIntegrationTest, ForeignTradeWithoutAnEcbFileBlocksTheReportWithTheReason) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2015-01-10T09:00:00Z,2015-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,USD,,,,,synthetic-buy-1,,,,)",
            R"(2015-03-10T09:00:00Z,2015-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2015",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2015.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "  Capital gains (Doh-KDVP): blocked, no XML was written (see the errors "
                         "below)\n"
                         "  Dividends (Doh-Div): no data, no dividend to report in 2015\n"
                         "  Bank-deposit interest (Doh-DHO): no data, no bank-deposit interest to "
                         "report in 2015\n"
                         "  Other interest (Doh-Obr): no data, no cash interest or bond coupon to "
                         "report in 2015\n"
                         "  ECB rate files to load: 2015\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: blocked (missing_exchange_rate)\n"
                         "    sale 2015-03-10, history.csv row 3\n"));
    // The error points at the USD purchase, where FIFO stopped. The sale in EUR needs no rate.
    EXPECT_TRUE(contains(result.mOut,
                         "  diagnostic-0001 missing_exchange_rate, XX0000000001 Synthetic Share, "
                         "2015-01-10, history.csv row 2\n"
                         "    There is no official exchange rate for USD on 2015-01-10, and the "
                         "ECB rate file for 2015 is not loaded."));
    EXPECT_FALSE(contains(result.mOut, "Official exchange rates used"));
}

TEST(CliReportIntegrationTest, ARateFileThatEndsBeforeTheTradeDayBlocksTheReport) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    // The file ends on 2025-01-06, far from 31 December, so it does not vouch for 2025-01-10.
    const auto rates = folder.writeText(
        "rates.csv",
        R"(KEY,FREQ,CURRENCY,CURRENCY_DENOM,EXR_TYPE,EXR_SUFFIX,TIME_PERIOD,OBS_VALUE,OBS_STATUS
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2025-01-02,1.25,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2025-01-06,1.25,A
)");
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,USD,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--ecb-rates",
                             rates,
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "    There is no official exchange rate for USD on 2025-01-10: the "
                         "loaded ECB rate file ends on 2025-01-06."));
    EXPECT_TRUE(contains(result.mOut, "  ECB rate files to replace (they end too early): 2025\n"));
    EXPECT_FALSE(contains(result.mOut, "ECB rate files to load"));
}

TEST(CliReportIntegrationTest, AForeignInvestmentWithoutARateCanBeExcluded) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2015-01-10T09:00:00Z,2015-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2015-03-10T09:00:00Z,2015-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,20,200,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2015-01-10T09:00:00Z,2015-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Other,XX0000000002,1,10,-10,,,USD,,,,,synthetic-buy-2,,,,)",
            R"(2015-03-10T09:00:00Z,2015-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Other,XX0000000002,-1,30,30,,,EUR,,,,,synthetic-sell-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2015",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "exclude\n");

    // The USD investment has no rate and is left out; the EUR investment is written. The file
    // of 2015 is still listed: loading it brings the left-out investment back.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut, "  ECB rate files to load: 2015\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000002 Synthetic Other: excluded (missing_exchange_rate)\n"
                         "    sale 2015-03-10, history.csv row 5\n"));

    const auto xml = folder.readOutput("Doh-KDVP_2015.xml");

    EXPECT_TRUE(contains(xml, "<ISIN>XX0000000001</ISIN>"));
    EXPECT_FALSE(contains(xml, "XX0000000002"));
}

TEST(CliReportIntegrationTest, TheSupportReportFlagWritesTheFileNextToTheSummary) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--support-report",
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(result.mErr.empty());
    EXPECT_TRUE(result.mOut.ends_with("Support report: support_2024.json\n"));
    EXPECT_EQ(
        folder.fileNames("out"),
        (std::vector<std::string>{"Doh-KDVP_2024.xml", "summary_2024.txt", "support_2024.json"}));

    const std::string report = folder.readOutput("support_2024.json");

    EXPECT_TRUE(contains(report, "\"supportReportVersion\": 1,\n"));
    EXPECT_TRUE(contains(report, "\"year\": 2024,\n"));
    EXPECT_TRUE(contains(report, "\"files\": 1\n"));
    EXPECT_TRUE(contains(report, "\"capitalGains\": {\n        \"status\": \"generated\""));
    EXPECT_TRUE(report.ends_with("}\n"));

    // Nothing of the input: no file name, no folder, no name, no tax number.
    EXPECT_FALSE(contains(report, "history.csv"));
    EXPECT_FALSE(contains(report, "taxbroker_cli_synthetic_"));
    EXPECT_FALSE(contains(report, "Synthetic Share"));
    EXPECT_FALSE(contains(report, "12345679"));
}

TEST(CliReportIntegrationTest, WithoutTheSupportReportFlagNoSupportFileIsWritten) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_FALSE(contains(result.mOut, "Support report"));
    EXPECT_FALSE(folder.hasOutput("support_2024.json"));
}

TEST(CliReportIntegrationTest, TheSupportReportOfABlockedRunNamesTheCodeAndTheIsin) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    // A sale of XX0000000002 that was never bought: the history is incomplete.
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-04-02T09:00:00Z,2024-04-02,DEFAULT,TRADING,SELL,STOCK,Other Share,XX0000000002,-5,10,50,,,EUR,,,,,synthetic-sale-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--no-input",
                             "--support-report",
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(folder.hasOutput("summary_2024.txt"));
    EXPECT_TRUE(contains(result.mOut, "Support report: support_2024.json\n"));

    const std::string report = folder.readOutput("support_2024.json");

    EXPECT_TRUE(contains(report, "\"code\": \"incomplete_history\""));
    EXPECT_TRUE(contains(report, "\"isin\": \"XX0000000002\""));
    EXPECT_FALSE(contains(report, "Other Share"));
}

TEST(CliReportIntegrationTest, TheSupportReportFlagTwiceIsAUsageError) {
    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             "taxpayer.json",
                             "--out",
                             "out",
                             "--support-report",
                             "--support-report",
                             "--trade-republic",
                             "history.csv"});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mOut.empty());
    EXPECT_TRUE(result.mErr.starts_with("taxbroker: --support-report is given twice.\n"));
}

TEST(CliReportIntegrationTest, ASecondRunReplacesTheSupportReportAndLeavesNoOldFile) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
        });
    const std::vector<std::string> arguments{"report",
                                             "--year",
                                             "2024",
                                             "--taxpayer",
                                             taxpayer,
                                             "--out",
                                             folder.outputDirectory(),
                                             "--support-report",
                                             "--trade-republic",
                                             history};

    ASSERT_EQ(run(arguments).mExitCode, kExitSuccess);

    const std::string first = folder.readOutput("support_2024.json");

    ASSERT_EQ(run(arguments).mExitCode, kExitSuccess);

    // The same input gives the same bytes, and no .tmp or .old file stays.
    EXPECT_EQ(folder.readOutput("support_2024.json"), first);
    EXPECT_EQ(folder.fileNames("out"),
              (std::vector<std::string>{"summary_2024.txt", "support_2024.json"}));
}

TEST(CliReportIntegrationTest, AnInputFaultWithTheSupportReportFlagWritesOnlyTheSupportReport) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    // The columns after KEY and FREQ are missing.
    const auto rates = folder.writeText("rates.csv", "KEY,FREQ\n");
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--support-report",
                             "--ecb-rates",
                             rates,
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mErr.starts_with("taxbroker: the ECB rate file rates.csv is not valid"));
    EXPECT_EQ(result.mOut, "Support report: support_2025.json\n");
    EXPECT_EQ(folder.fileNames("out"), (std::vector<std::string>{"support_2025.json"}));

    const std::string report = folder.readOutput("support_2025.json");

    EXPECT_TRUE(contains(report, "\"inputFault\": {\n    \"kind\": \"rate_file\""));
    EXPECT_TRUE(contains(report, "\"ecbRateFiles\": 1"));
    EXPECT_FALSE(contains(report, "\"result\""));
    EXPECT_FALSE(contains(report, "rates.csv"));
}

TEST(CliReportIntegrationTest, ASupportReportThatCannotBeWrittenChangesNothing) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
        });
    // A folder where the support report should go.
    std::filesystem::create_directories(folder.outputDirectory() + "/support_2024.json");

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--support-report",
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mOut.empty());
    EXPECT_EQ(result.mErr, "taxbroker: support_2024.json cannot be written.\n");
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_FALSE(folder.hasOutput("summary_2024.txt"));
}

TEST(CliReportIntegrationTest, ATemporarySupportReportThatCannotBeWrittenChangesNothing) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
        });
    // A folder where the support report is written before it replaces an old one.
    std::filesystem::create_directories(folder.outputDirectory() + "/support_2024.json.tmp");

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--support-report",
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mOut.empty());
    EXPECT_EQ(result.mErr, "taxbroker: support_2024.json cannot be written.\n");
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml.tmp"));
    EXPECT_FALSE(folder.hasOutput("summary_2024.txt"));
    EXPECT_FALSE(folder.hasOutput("summary_2024.txt.tmp"));
    EXPECT_FALSE(folder.hasOutput("support_2024.json"));
}

TEST(CliReportIntegrationTest, AnInputFaultReportThatCannotBeWrittenKeepsTheFaultAndTheExitCode) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    // The columns after KEY and FREQ are missing.
    const auto rates = folder.writeText("rates.csv", "KEY,FREQ\n");
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
        });
    // A folder where the support report should go.
    std::filesystem::create_directories(folder.outputDirectory() + "/support_2025.json");

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--support-report",
                             "--ecb-rates",
                             rates,
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mOut.empty());
    EXPECT_TRUE(result.mErr.starts_with("taxbroker: the ECB rate file rates.csv is not valid"));
    EXPECT_TRUE(result.mErr.ends_with("taxbroker: support_2025.json cannot be written.\n"));
}

TEST(CliReportIntegrationTest, AnInputFaultReportInAFolderThatCannotBeCreatedIsRefused) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto rates = folder.writeText("rates.csv", "KEY,FREQ\n");
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
        });

    // The output folder would be inside a file.
    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             taxpayer + "/out",
                             "--support-report",
                             "--ecb-rates",
                             rates,
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mOut.empty());
    EXPECT_TRUE(result.mErr.ends_with("taxbroker: support_2025.json cannot be written.\n"));
}

TEST(CliReportIntegrationTest, AnInputFaultReportWithATemporaryFolderInTheWayIsRefused) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto rates = folder.writeText("rates.csv", "KEY,FREQ\n");
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
        });
    // A folder where the support report is written before it is moved into place.
    std::filesystem::create_directories(folder.outputDirectory() + "/support_2025.json.tmp");

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--support-report",
                             "--ecb-rates",
                             rates,
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mOut.empty());
    EXPECT_TRUE(result.mErr.ends_with("taxbroker: support_2025.json cannot be written.\n"));
    EXPECT_FALSE(folder.hasOutput("support_2025.json"));
}

TEST(CliReportIntegrationTest, AnEcbRateFileThatIsNotValidFailsTheRun) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    // The columns after KEY and FREQ are missing.
    const auto rates = folder.writeText("rates.csv", "KEY,FREQ\n");
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--ecb-rates",
                             rates,
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mOut.empty());
    EXPECT_TRUE(result.mErr.starts_with("taxbroker: the ECB rate file rates.csv is not valid"));
    EXPECT_FALSE(std::filesystem::exists(folder.outputDirectory()));
}

TEST(CliReportIntegrationTest, AnEcbRateFileWithABadRowNamesTheRow) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    // Row 3 has the status E (estimated) instead of A (normal value).
    const auto rates = folder.writeText(
        "rates.csv",
        R"(KEY,FREQ,CURRENCY,CURRENCY_DENOM,EXR_TYPE,EXR_SUFFIX,TIME_PERIOD,OBS_VALUE,OBS_STATUS
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2025-01-02,1.25,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2025-01-03,1.25,E
)");
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--ecb-rates",
                             rates,
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mOut.empty());
    EXPECT_TRUE(result.mErr.starts_with("taxbroker: the ECB rate file rates.csv is not valid "
                                        "(row 3): "));
    EXPECT_FALSE(std::filesystem::exists(folder.outputDirectory()));
}

TEST(CliReportIntegrationTest, ATinyShortageOfAForeignSaleIsReconciledAtTheConvertedPrice) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto rates = folder.writeText("rates.csv", kEcbUsd2025);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-02T09:00:00Z,2025-01-02,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,0.3333333340,30,-10,,,USD,,,,,synthetic-buy-1,,,,)",
            R"(2025-01-03T09:00:00Z,2025-01-03,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,0.3333333340,30,-10,,,USD,,,,,synthetic-buy-2,,,,)",
            R"(2025-01-06T09:00:00Z,2025-01-06,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,0.3333333340,30,-10,,,USD,,,,,synthetic-buy-3,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1.0000000000,36,36,,,USD,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--ecb-rates",
                             rates,
                             "--trade-republic",
                             history});

    // As in the EUR case: 3 x 0.333333334 = 1.000000002 units cover the sale of 1 unit, which is
    // reduced to the 0.99999999 units that are open. The removed 0.00000001 units are worth
    // 0.00000001 x EUR 32.72727273 (USD 36 / 1.10), far below EUR 0.01, so no question is asked.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_FALSE(contains(result.mOut, "Question request-"));
    EXPECT_TRUE(contains(result.mOut, "quantity_rounding_reconciled"));

    const auto xml = folder.readOutput("Doh-KDVP_2025.xml");

    EXPECT_TRUE(contains(xml, "<F7>0.99999999</F7>"));
    EXPECT_TRUE(contains(xml, "<F9>32.72727273</F9>"));
    expectValidForKdvpSchemas(xml);
}

TEST(CliReportIntegrationTest, RejectedTradeRowBlocksTheReport) {
    // The share alone would pass; the rejected row of another investment blocks the whole report.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            // shares is "one", not a number.
            R"(2025-02-10T09:00:00Z,2025-02-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Other Share,XX0000000002,one,10,-10,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): blocked, no XML was written (see the errors "
                         "below)\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: no problem, 1 sale, 1.0000 units\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Doh-KDVP errors: 1\n"
                         "  diagnostic-0001 invalid_value, history.csv row 3\n"));
}

TEST(CliReportIntegrationTest, ConflictingDuplicateBlocksTheReport) {
    // The same transaction ID with another price in the second file. The merger rejects both
    // copies, so FIFO never sees them; the share alone would pass.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto first = folder.writeCsv(
        "first.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-02-10T09:00:00Z,2025-02-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Other Share,XX0000000002,1,10,-10,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
        });
    const auto second = folder.writeCsv(
        "second.csv",
        {
            R"(2025-02-10T09:00:00Z,2025-02-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Other Share,XX0000000002,1,11,-11,,,EUR,,,,,synthetic-buy-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             first,
                             second});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): blocked, no XML was written (see the errors "
                         "below)\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: no problem, 1 sale, 1.0000 units\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Doh-KDVP errors: 1\n"
                         "  diagnostic-0001 conflicting_duplicate, XX0000000002 Synthetic Other "
                         "Share, 2025-02-10, first.csv row 3 (+1 more)\n"));
}

TEST(CliReportIntegrationTest, RejectedPrivateMarketRowIsListedApartAndDoesNotBlock) {
    // Private-market events are skipped, so a rejected one changes no form: the share is still
    // reported, and the error is listed apart.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
            // amount is "ten", not a number.
            R"(2024-06-02T09:00:00Z,2024-06-02,DEFAULT,CASH,PRIVATE_MARKET_BUY,PRIVATE_FUND,Synthetic Private Fund,XX0000000009,,,ten,,,EUR,,,,,synthetic-private-buy-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_FALSE(contains(folder.readOutput("Doh-KDVP_2024.xml"), "XX0000000009"));
    // The rejected row is not an event, so nothing is listed as skipped.
    EXPECT_EQ(result.mOut, R"(TaxBrokerReport 2024 (original return)
Input files: 1
  source-0001 history.csv
Reference data: built-in (ib-edavki 22220f5)
ECB rate files: built-in 2016 to 2025

Forms:
  Capital gains (Doh-KDVP): generated, written to Doh-KDVP_2024.xml
  Dividends (Doh-Div): no data, no dividend to report in 2024
  Bank-deposit interest (Doh-DHO): no data, no bank-deposit interest to report in 2024
  Other interest (Doh-Obr): no data, no cash interest or bond coupon to report in 2024

Investments with a sale in 2024: 1
  XX0000000001 Synthetic Share: listed, 1 sale, 10.0000 units

Units past the holding period (tax free, not in the XML): 0

Fees in 2024 (information only, not in any form): none
Benefits in 2024 (information only, not in any form): none

Approximate tax for 2024 (information only, FURS makes the real assessment):
  Capital gains: 49.00 EUR
  Total: 49.00 EUR

Private-market events skipped (only a cash amount, no units): 0

Doh-KDVP errors: 0

Doh-KDVP warnings: 0

Not about a form: 1
  diagnostic-0001 error invalid_value, history.csv row 4
    Field 'amount' has an invalid value in private-market row; the row was skipped.
)");
}

TEST(CliReportIntegrationTest, TaxpayerPostCodeOfFiveDigitsIsRefusedWithTheFieldNotTheValue) {
    // A Slovenian post code has four digits, from 1000 to 9999.
    const TemporaryCliFolder folder;
    const auto taxpayer =
        folder.writeText("taxpayer.json",
                         R"({"taxNumber": "12345679", "isResident": true, "postCode": "10000"})");
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    // The error names the field, never the value.
    EXPECT_EQ(result.mErr,
              "taxbroker: the taxpayer file taxpayer.json is not valid: \"postCode\" must be a "
              "text of four digits, from 1000 to 9999.\n"
              "Run 'taxbroker report --help' for the usage.\n");
}

TEST(CliReportIntegrationTest, BlockedRunKeepsAnOldXmlOfTheSameYearAndSaysSo) {
    // The purchase is in USD, so the FIFO pool stops and the report is blocked.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2015-01-10T09:00:00Z,2015-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,30,-300,,,USD,,,,,synthetic-buy-1,,,,)",
            R"(2015-03-10T09:00:00Z,2015-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,20,200,,,EUR,,,,,synthetic-sell-1,,,,)",
        });
    std::filesystem::create_directory(folder.outputDirectory());
    (void)folder.writeText("out/Doh-KDVP_2015.xml", "an old file of an earlier run");

    const auto result = run({"report",
                             "--year",
                             "2015",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // The blocked form leaves the file of the earlier run as it is, and the summary says so.
    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_EQ(folder.readOutput("Doh-KDVP_2015.xml"), "an old file of an earlier run");
    EXPECT_TRUE(contains(result.mOut,
                         "  Capital gains (Doh-KDVP): blocked, no XML was written (see the errors "
                         "below)\n"
                         "    Doh-KDVP_2015.xml in the output folder is from an earlier run, not "
                         "from this run.\n"
                         "  Dividends (Doh-Div): no data, no dividend to report in 2015\n"));
}

TEST(CliReportIntegrationTest, YearWithoutDataKeepsAnOldXmlOfTheSameYearAndSaysSo) {
    // Only a purchase in 2025, so no sale needs a form.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
        });
    std::filesystem::create_directory(folder.outputDirectory());
    (void)folder.writeText("out/Doh-KDVP_2025.xml", "an old file of an earlier run");

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_EQ(folder.readOutput("Doh-KDVP_2025.xml"), "an old file of an earlier run");
    EXPECT_TRUE(contains(result.mOut,
                         "  Capital gains (Doh-KDVP): no data, no sale in 2025 needs a Doh-KDVP "
                         "form\n"
                         "    Doh-KDVP_2025.xml in the output folder is from an earlier run, not "
                         "from this run.\n"));
}

TEST(CliReportIntegrationTest, GeneratedRunReplacesTheFilesOfAnEarlierRunAndKeepsOtherYears) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
        });
    std::filesystem::create_directory(folder.outputDirectory());
    (void)folder.writeText("out/Doh-KDVP_2024.xml", "an old file of an earlier run");
    (void)folder.writeText("out/summary_2024.txt", "an old summary of an earlier run");
    (void)folder.writeText("out/Doh-KDVP_2023.xml", "the file of another year");
    (void)folder.writeText("out/summary_2023.txt", "the summary of another year");

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(result.mErr.empty());
    // The generated form replaces its file, so the summary does not call it an earlier run's.
    EXPECT_FALSE(contains(result.mOut, "from an earlier run"));

    // The files of 2024 are this run's.
    EXPECT_TRUE(contains(folder.readOutput("Doh-KDVP_2024.xml"), "<F7>10.0000</F7>"));
    EXPECT_EQ(folder.readOutput("summary_2024.txt"), result.mOut);

    // The files of 2023 are not touched.
    EXPECT_EQ(folder.readOutput("Doh-KDVP_2023.xml"), "the file of another year");
    EXPECT_EQ(folder.readOutput("summary_2023.txt"), "the summary of another year");
}

TEST(CliReportIntegrationTest, TransactionInTwoOverlappingFilesIsCountedOnce) {
    // The sale is in both files with the same transaction ID and the same values.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto first = folder.writeCsv(
        "first.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
        });
    const auto second = folder.writeCsv(
        "second.csv",
        {
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             first,
                             second});

    // Counted twice, 20 units would be sold with 10 bought, and the report would be blocked.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_EQ(result.mOut, R"(TaxBrokerReport 2024 (original return)
Input files: 2
  source-0001 first.csv
  source-0002 second.csv
Reference data: built-in (ib-edavki 22220f5)
ECB rate files: built-in 2016 to 2025

Forms:
  Capital gains (Doh-KDVP): generated, written to Doh-KDVP_2024.xml
  Dividends (Doh-Div): no data, no dividend to report in 2024
  Bank-deposit interest (Doh-DHO): no data, no bank-deposit interest to report in 2024
  Other interest (Doh-Obr): no data, no cash interest or bond coupon to report in 2024

Investments with a sale in 2024: 1
  XX0000000001 Synthetic Share: listed, 1 sale, 10.0000 units

Units past the holding period (tax free, not in the XML): 0

Fees in 2024 (information only, not in any form): none
Benefits in 2024 (information only, not in any form): none

Approximate tax for 2024 (information only, FURS makes the real assessment):
  Capital gains: 49.00 EUR
  Total: 49.00 EUR

Private-market events skipped (only a cash amount, no units): 0

Doh-KDVP errors: 0

Doh-KDVP warnings: 0
)");

    const auto xml = folder.readOutput("Doh-KDVP_2024.xml");

    EXPECT_TRUE(contains(xml, "<F7>10.0000</F7>"));
    expectValidForKdvpSchemas(xml);
}

TEST(CliReportIntegrationTest, FileThatIsNotATradeRepublicExportBlocksTheReport) {
    // The share in the first file alone would pass.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
        });
    // 3 of the 23 columns: 15 required columns are missing.
    const auto other = folder.writeText("other.csv", "date,type,shares\n2024-01-10,BUY,1\n");

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history,
                             other});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    // The error names only the file, without a row or an investment. A file error blocks every
    // form, so it is listed under each.
    EXPECT_EQ(result.mOut, R"(TaxBrokerReport 2024 (original return)
Input files: 2
  source-0001 history.csv
  source-0002 other.csv
Reference data: built-in (ib-edavki 22220f5)
ECB rate files: built-in 2016 to 2025

Forms:
  Capital gains (Doh-KDVP): blocked, no XML was written (see the errors below)
  Dividends (Doh-Div): blocked, no XML was written (see the errors below)
  Bank-deposit interest (Doh-DHO): blocked, no XML was written (see the errors below)
  Other interest (Doh-Obr): blocked, no XML was written (see the errors below)

Investments with a sale in 2024: 1
  XX0000000001 Synthetic Share: no problem, 1 sale, 10.0000 units

Units past the holding period (tax free, not in the XML): 0

Fees in 2024 (information only, not in any form): none
Benefits in 2024 (information only, not in any form): none

Approximate tax for 2024 (information only, FURS makes the real assessment):
  Capital gains: no estimate (the form is not complete)
  Dividends: no estimate (the form is not complete)
  Bank-deposit interest: no estimate (the form is not complete)
  Other interest: no estimate (the form is not complete)
  Total: no estimate

Private-market events skipped (only a cash amount, no units): 0

Doh-KDVP errors: 1
  diagnostic-0001 invalid_header, other.csv
    The file is not a Trade Republic transaction export. Required columns are missing: 15 (datetime, category, asset_class, name, symbol, price, amount, fee, tax, currency, original_amount, original_currency, fx_rate, description, transaction_id). No rows were imported.

Doh-KDVP warnings: 0

Doh-Div errors: 1
  diagnostic-0001 invalid_header, other.csv
    The file is not a Trade Republic transaction export. Required columns are missing: 15 (datetime, category, asset_class, name, symbol, price, amount, fee, tax, currency, original_amount, original_currency, fx_rate, description, transaction_id). No rows were imported.

Doh-Div warnings: 0

Doh-DHO errors: 1
  diagnostic-0001 invalid_header, other.csv
    The file is not a Trade Republic transaction export. Required columns are missing: 15 (datetime, category, asset_class, name, symbol, price, amount, fee, tax, currency, original_amount, original_currency, fx_rate, description, transaction_id). No rows were imported.

Doh-DHO warnings: 0

Doh-Obr errors: 1
  diagnostic-0001 invalid_header, other.csv
    The file is not a Trade Republic transaction export. Required columns are missing: 15 (datetime, category, asset_class, name, symbol, price, amount, fee, tax, currency, original_amount, original_currency, fx_rate, description, transaction_id). No rows were imported.

Doh-Obr warnings: 0
)");
    EXPECT_EQ(folder.readOutput("summary_2024.txt"), result.mOut);
}

TEST(CliReportIntegrationTest, EmptyFileBlocksTheReport) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
        });
    // 0 bytes, not even the header.
    const auto empty = folder.writeText("empty.csv", "");

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history,
                             empty});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): blocked, no XML was written (see the errors "
                         "below)\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Doh-KDVP errors: 1\n"
                         "  diagnostic-0001 parse_error, empty.csv\n"
                         "    The CSV file could not be opened, or it is not in the expected "
                         "format of the broker's export.\n"));
}

TEST(CliReportIntegrationTest, SaleOn31DecemberIsInTheYearAndSaleOn1JanuaryIsNot) {
    // The 1 January sale is a loss (6 x 5 - 6 x 10 = -30); it would block the report if it were
    // in 2024.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-12-31T09:00:00Z,2024-12-31,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-4,30,120,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2025-01-01T09:00:00Z,2025-01-01,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-6,5,30,,,EUR,,,,,synthetic-sell-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "Investments with a sale in 2024: 1\n"
                         "  XX0000000001 Synthetic Share: listed, 1 sale, 4.0000 units\n"));
    EXPECT_TRUE(contains(result.mOut, "Doh-KDVP errors: 0\n"));

    const auto xml = folder.readOutput("Doh-KDVP_2024.xml");

    // Only the 4 units the 31 December sale uses are listed.
    EXPECT_TRUE(contains(xml, "<F3>4.0000</F3>"));
    EXPECT_TRUE(contains(xml, "<F6>2024-12-31</F6>"));
    EXPECT_TRUE(contains(xml, "<F7>4.0000</F7>"));
    EXPECT_FALSE(contains(xml, "2025-01-01"));
    expectValidForKdvpSchemas(xml);
}

TEST(CliReportIntegrationTest, SplitAfter31DecemberDoesNotBlockTheReport) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-4,30,120,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2025-01-15T09:00:00Z,2025-01-15,DEFAULT,CORPORATE_ACTION,SPLIT,STOCK,Synthetic Share,XX0000000001,6,,,,,,,,,,synthetic-split-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // Only corporate actions up to 31 December of the year block.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(
        contains(result.mOut, "  XX0000000001 Synthetic Share: listed, 1 sale, 4.0000 units\n"));
    EXPECT_TRUE(contains(result.mOut, "Doh-KDVP errors: 0\n"));
}

TEST(CliReportIntegrationTest, SaleOfAnEarlierYearUsesTheOldestPurchasesAndDoesNotBlock) {
    // 2023: 2 @ 30 and 2 @ 10 bought, 2 @ 20 sold. FIFO takes the 2 @ 30 for that sale (a loss
    // in 2023, not reported here), so the 2024 sale of 2 @ 40 uses the 2 @ 10.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2023-01-10T09:00:00Z,2023-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,2,30,-60,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2023-02-10T09:00:00Z,2023-02-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,2,10,-20,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2023-06-10T09:00:00Z,2023-06-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,20,40,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,40,80,,,EUR,,,,,synthetic-sell-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(
        contains(result.mOut, "  XX0000000001 Synthetic Share: listed, 1 sale, 2.0000 units\n"));
    EXPECT_TRUE(contains(result.mOut, "Doh-KDVP errors: 0\n"));

    const auto xml = folder.readOutput("Doh-KDVP_2024.xml");

    // One purchase row (2 @ 10 from 2023-02-10) and the sale; the 2023 sale has no row.
    EXPECT_TRUE(contains(xml,
                         "<F1>2023-02-10</F1>\n"
                         "              <F2>B</F2>\n"
                         "              <F3>2.0000</F3>\n"
                         "              <F4>10.0000</F4>\n"));
    EXPECT_FALSE(contains(xml, "2023-01-10"));
    EXPECT_FALSE(contains(xml, "2023-06-10"));
    expectValidForKdvpSchemas(xml);

    const auto fifoLists = fifoOverKdvpRows(xml);

    ASSERT_EQ(fifoLists.size(), 1U);
    // 2 x (40 - 10) = 60.
    EXPECT_EQ(fifoLists.at(0).mSaleGains, (std::vector<std::string>{"60"}));
}

TEST(CliReportIntegrationTest, ShareAndFundSalesGiveOneItemEach) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-01-11T09:00:00Z,2024-01-11,DEFAULT,TRADING,BUY,FUND,Synthetic Fund,XX0000000003,5,50,-250,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-04-10T09:00:00Z,2024-04-10,DEFAULT,TRADING,SELL,FUND,Synthetic Fund,XX0000000003,-5,60,300,,,EUR,,,,,synthetic-sell-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "Investments with a sale in 2024: 2\n"
                         "  XX0000000001 Synthetic Share: listed, 1 sale, 10.0000 units\n"
                         "  XX0000000003 Synthetic Fund: listed, 1 sale, 5.0000 units\n"));

    const auto xml = folder.readOutput("Doh-KDVP_2024.xml");

    // Items in ISIN order. IsFond is false for both for now (architecture.md).
    EXPECT_TRUE(contains(xml,
                         "<ItemID>1</ItemID>\n"
                         "        <InventoryListType>PLVP</InventoryListType>\n"
                         "        <Securities>\n"
                         "          <ISIN>XX0000000001</ISIN>\n"
                         "          <Name>Synthetic Share</Name>\n"
                         "          <IsFond>false</IsFond>\n"));
    EXPECT_TRUE(contains(xml,
                         "<ItemID>2</ItemID>\n"
                         "        <InventoryListType>PLVP</InventoryListType>\n"
                         "        <Securities>\n"
                         "          <ISIN>XX0000000003</ISIN>\n"
                         "          <Name>Synthetic Fund</Name>\n"
                         "          <IsFond>false</IsFond>\n"));
    expectValidForKdvpSchemas(xml);

    const auto fifoLists = fifoOverKdvpRows(xml);

    ASSERT_EQ(fifoLists.size(), 2U);
    // Share: 10 x (30 - 10) = 200. Fund: 5 x (60 - 50) = 50.
    EXPECT_EQ(fifoLists.at(0).mSaleGains, (std::vector<std::string>{"200"}));
    EXPECT_EQ(fifoLists.at(1).mSaleGains, (std::vector<std::string>{"50"}));
}

TEST(CliReportIntegrationTest, TwoPartlyBlockedSalesAreWrittenInFourSaleRows) {
    // Lots in FIFO order: 2 @ 10, 3 @ 40, 5 @ 10. The sale of 4 @ 20 uses 2 @ 10 (+20) and 2 @ 40
    // (-40); the sale of 6 @ 25 uses 1 @ 40 (-15) and 5 @ 10 (+75). No purchase lies within 30
    // days of a sale, so one question covers both sales; the answer yes blocks the loss units and
    // not the profitable ones: each sale is written as two rows.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,2,10,-20,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-01-11T09:00:00Z,2024-01-11,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,3,40,-120,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2024-01-12T09:00:00Z,2024-01-12,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,5,10,-50,,,EUR,,,,,synthetic-buy-3,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-4,20,80,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-05-10T09:00:00Z,2024-05-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-6,25,150,,,EUR,,,,,synthetic-sell-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "yes\n");

    // 2 + 2 + 1 + 5 = 10 listed units, of which 2 + 1 = 3 have a blocked loss.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: listed, 2 sales, 10.0000 units, 3.0000 "
                         "units with a loss blocked by the 30-day rule (F10 false)\n"));
    EXPECT_TRUE(result.mOut.ends_with(folder.readOutput("summary_2024.txt")));

    // Rows: the three purchases (F8 2, 5, 10), then sale 1 as 2 units with F10 true (F8 8) and
    // 2 units with F10 false (F8 6), then sale 2 as 1 unit with F10 false (F8 5) and 5 units with
    // F10 true (F8 0).
    const auto xml = folder.readOutput("Doh-KDVP_2024.xml");

    EXPECT_TRUE(contains(xml, R"xml(            <Sale>
              <F6>2024-03-10</F6>
              <F7>2.0000</F7>
              <F9>20.0000</F9>
              <F10>true</F10>
            </Sale>
            <F8>8.0000</F8>
          </Row>
          <Row>
            <ID>4</ID>
            <Sale>
              <F6>2024-03-10</F6>
              <F7>2.0000</F7>
              <F9>20.0000</F9>
              <F10>false</F10>
            </Sale>
            <F8>6.0000</F8>
          </Row>
          <Row>
            <ID>5</ID>
            <Sale>
              <F6>2024-05-10</F6>
              <F7>1.0000</F7>
              <F9>25.0000</F9>
              <F10>false</F10>
            </Sale>
            <F8>5.0000</F8>
          </Row>
          <Row>
            <ID>6</ID>
            <Sale>
              <F6>2024-05-10</F6>
              <F7>5.0000</F7>
              <F9>25.0000</F9>
              <F10>true</F10>
            </Sale>
            <F8>0.0000</F8>
)xml"));
    expectValidForKdvpSchemas(xml);
}

TEST(CliReportIntegrationTest, HelpExplainsTheCommand) {
    const auto general = run({"--help"});

    EXPECT_EQ(general.mExitCode, kExitSuccess);
    EXPECT_TRUE(general.mErr.empty());
    EXPECT_TRUE(contains(general.mOut,
                         "  taxbroker report --year YYYY --taxpayer FILE [--self-report] "
                         "[--no-input]\n"
                         "                   [--developer-export] [--support-report] "
                         "[--log-level LEVEL]\n"
                         "                   [--ecb-rates FILE...] [--reference-files "
                         "FILE...] --out DIR\n"
                         "                   [--trade-republic FILE...] [--ibkr FILE...]\n"));

    const auto report = run({"report", "--help"});

    EXPECT_EQ(report.mExitCode, kExitSuccess);
    EXPECT_TRUE(report.mErr.empty());
    EXPECT_TRUE(contains(report.mOut, "  --self-report      Write a self-report (samoprijava)"));
    EXPECT_TRUE(contains(report.mOut,
                         "  --ecb-rates FILE...\n                     ECB reference-rate files"));
    EXPECT_TRUE(contains(report.mOut,
                         "  --log-level LEVEL  How much the log file holds for this run: error "
                         "(the default), warn, info\n"));
    EXPECT_TRUE(contains(report.mOut, "  --trade-republic FILE...\n"));
    EXPECT_TRUE(contains(report.mOut, "  --ibkr FILE...     One or more Interactive Brokers"));
    EXPECT_TRUE(contains(report.mOut, "  --reference-files FILE...\n"));
    EXPECT_TRUE(contains(report.mOut,
                         "Foreign currencies:\n"
                         "  The unit price of a trade in another currency is converted to EUR at "
                         "the official rate of\n"));
    EXPECT_TRUE(contains(report.mOut,
                         "  --no-input         Ask no questions: an open question blocks its "
                         "form (see\n"));
    EXPECT_TRUE(contains(report.mOut,
                         "Questions:\n"
                         "  Some cases need your answer. The command asks in the terminal, one "
                         "question at a time,\n"));
    EXPECT_TRUE(contains(report.mOut,
                         "lists them. The answers are used only in this run and are never saved, "
                         "so the next run\n  asks again.\n"));
    EXPECT_TRUE(contains(report.mOut, "    \"taxNumber\": \"12345679\",\n"));
    EXPECT_TRUE(contains(report.mOut,
                         "  - Private-market events (Trade Republic types "
                         "PRIVATE_MARKET_BUY and\n"
                         "    PRIVATE_MARKET_SELL) have only a cash amount"));
    EXPECT_TRUE(contains(report.mOut,
                         "  - Bonus credits (Trade Republic types BENEFITS_SAVEBACK, STOCKPERK, "
                         "BONUS and\n"
                         "    REFERRAL) are information only. They are in no form and never "
                         "change a purchase value.\n"));
    EXPECT_TRUE(contains(report.mOut,
                         "  - Bond maturities and their corrections (Trade Republic "
                         "FINAL_MATURITY,\n"
                         "    FINAL_MATURITY_CANCELLED and REDEMPTION rows) are information "
                         "only. Bond sales and\n"
                         "    maturities are in no form; the summary adds them up per bond.\n"));
    EXPECT_TRUE(
        contains(report.mOut,
                 "Left out by a tax rule (not in the XML, listed under \"Excluded items\" in "
                 "the summary,\n"
                 "without a warning):\n"
                 "  - Bonds: debt securities are no capital gain. Only their interest is "
                 "reported (Doh-Obr).\n"
                 "    The summary shows the units bought, sold and matured in the year.\n"
                 "  - Crypto assets: they are not part of Doh-KDVP. Check whether a "
                 "separate crypto return\n"
                 "    applies to you.\n"));
    EXPECT_TRUE(contains(report.mOut,
                         "  - An asset class that is missing, not recognized or differs between "
                         "rows (the question\n"
                         "    names the labels in the files): capital: report the investment as "
                         "shares or fund\n"
                         "    units. exclude: leave it out of the reports; the summary lists it "
                         "under \"Excluded\n"
                         "    items\" and you report it yourself if it is taxable. This question "
                         "comes first.\n"));
    EXPECT_TRUE(contains(report.mOut, "  - is a private fund or a derivative;\n"));
    EXPECT_TRUE(contains(report.mOut,
                         "when the asset class\nquestion of an investment with a row up to 31 "
                         "December is open or cancelled (sold in the\nyear or not)"));
    EXPECT_TRUE(contains(report.mOut,
                         "It is also blocked when a file cannot be read, when a trade or "
                         "corporate-action row of\nany file is rejected"));
    EXPECT_TRUE(contains(report.mOut,
                         "or split rows of two brokers at most 10 days apart that are not one "
                         "split. An answered\n"
                         "    split is applied;\n"));
    EXPECT_TRUE(contains(report.mOut,
                         "A private-market row that cannot be read is listed with\n"
                         "    its error, but it does not block the report. A row that has units "
                         "or a price gets\n"
                         "    one more warning, because those units are not used.\n"));
    EXPECT_TRUE(contains(report.mOut,
                         "  0  Every form was written, or has no data.\n"
                         "  1  At least one form is blocked: its errors and open questions are in "
                         "the summary. The\n"
                         "     other forms are still written.\n"));
    EXPECT_TRUE(contains(report.mOut,
                         "  Doh-KDVP_YYYY.xml, Doh-Div_YYYY.xml, Doh-DHO_YYYY.xml, "
                         "Doh-Obr_YYYY.xml\n"
                         "                     One file per form, written only when that form "
                         "could be made in\n"
                         "                     full. A form without data has no file.\n"));
    EXPECT_TRUE(contains(report.mOut,
                         "  A form that is not made leaves the file of an earlier run as it "
                         "is; the summary says\n"
                         "  so, so it is never mistaken for this run's result.\n"));
    EXPECT_TRUE(contains(report.mOut,
                         "  While it writes, the command uses the names <file>.tmp and <file>.old "
                         "in DIR, and may\n"
                         "  replace files with those names.\n"));
}

TEST(CliReportIntegrationTest, NoArgumentsPrintTheHelpAsAnError) {
    const auto result = run({});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mOut.empty());
    EXPECT_TRUE(contains(result.mErr, "Run 'taxbroker report --help' for the details.\n"));
}

TEST(CliReportIntegrationTest, ShortHelpOptionPrintsTheGeneralHelp) {
    const auto result = run({"-h"});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(result.mErr.empty());
    EXPECT_TRUE(contains(result.mOut, "Run 'taxbroker report --help' for the details.\n"));
}

TEST(CliReportIntegrationTest, HelpCommandPrintsTheGeneralHelp) {
    const auto result = run({"help"});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(result.mErr.empty());
    EXPECT_TRUE(contains(result.mOut, "Run 'taxbroker report --help' for the details.\n"));
}

TEST(CliReportIntegrationTest, ShortHelpOptionOfReportPrintsTheReportHelp) {
    const auto result = run({"report", "-h"});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(result.mErr.empty());
    EXPECT_TRUE(contains(result.mOut, "  -h, --help         Show this help.\n"));
}

TEST(CliReportIntegrationTest, HelpAfterOtherOptionsPrintsTheReportHelpAndRunsNothing) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history,
                             "--help"});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(result.mErr.empty());
    EXPECT_TRUE(contains(result.mOut, "  -h, --help         Show this help.\n"));
    EXPECT_FALSE(std::filesystem::exists(folder.outputDirectory()));
}

TEST(CliReportIntegrationTest, UnknownCommandFails) {
    const auto result = run({"reprot"});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: unknown command reprot.\nRun 'taxbroker --help' for the commands.\n");
}

TEST(CliReportIntegrationTest, CsvPathAsTheCommandPrintsOnlyItsFileName) {
    // `report` was forgotten: the folders of the path are never printed.
    const auto result = run({"/home/synthetic/exports/export.csv"});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: unknown command export.csv.\nRun 'taxbroker --help' for the commands.\n");
}

TEST(CliReportIntegrationTest, MissingYearFails) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});

    const auto result = run({"report",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mOut.empty());
    EXPECT_EQ(result.mErr,
              "taxbroker: --year is missing.\nRun 'taxbroker report --help' for the usage.\n");
    EXPECT_FALSE(std::filesystem::exists(folder.outputDirectory()));
}

TEST(CliReportIntegrationTest, YearBefore2000Fails) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});

    const auto result = run({"report",
                             "--year",
                             "1999",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: --year must be a year from 2000 to 9999.\n"
              "Run 'taxbroker report --help' for the usage.\n");
}

TEST(CliReportIntegrationTest, YearGivenTwiceFails) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: --year is given twice.\nRun 'taxbroker report --help' for the usage.\n");
}

TEST(CliReportIntegrationTest, OptionWithoutValueFails) {
    const auto result = run({"report", "--year"});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: --year needs a value.\nRun 'taxbroker report --help' for the usage.\n");
}

TEST(CliReportIntegrationTest, UnknownOptionFails) {
    const auto result = run({"report", "--yaer", "--trade-republic", "2024"});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: Unknown option --yaer.\nRun 'taxbroker report --help' for the usage.\n");
}

TEST(CliReportIntegrationTest, OptionWithAnEqualsSignPrintsNoValue) {
    // Values follow their option after a space; the folder after "=" is never printed.
    const auto result = run({"report", "--out=/home/synthetic/reports"});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(
        result.mErr,
        "taxbroker: Unknown option --out=...\nRun 'taxbroker report --help' for the usage.\n");
}

TEST(CliReportIntegrationTest, MissingTaxpayerOptionFails) {
    const TemporaryCliFolder folder;
    const auto history = folder.writeCsv("history.csv", {});

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: --taxpayer is missing.\nRun 'taxbroker report --help' for the usage.\n");
}

TEST(CliReportIntegrationTest, MissingOutputOptionFails) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});

    const auto result =
        run({"report", "--year", "2024", "--taxpayer", taxpayer, "--trade-republic", history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: --out is missing.\nRun 'taxbroker report --help' for the usage.\n");
}

TEST(CliReportIntegrationTest, NoBrokerFileFails) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);

    const auto result = run(
        {"report", "--year", "2024", "--taxpayer", taxpayer, "--out", folder.outputDirectory()});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: Give at least one broker file (--trade-republic or --ibkr).\n"
              "Run 'taxbroker report --help' for the usage.\n");
}

TEST(CliReportIntegrationTest, CsvThatDoesNotExistFails) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             folder.outputDirectory() + "/../missing.csv"});

    // Only the file name is printed, never the folder.
    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: The CSV file missing.csv does not exist or is not a file.\n"
              "Run 'taxbroker report --help' for the usage.\n");
    EXPECT_FALSE(std::filesystem::exists(folder.outputDirectory()));
}

TEST(CliReportIntegrationTest, TaxpayerFileThatDoesNotExistFails) {
    const TemporaryCliFolder folder;
    const auto history = folder.writeCsv("history.csv", {});

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             folder.outputDirectory() + "/../taxpayer.json",
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: The taxpayer file taxpayer.json does not exist or is not a file.\n"
              "Run 'taxbroker report --help' for the usage.\n");
}

TEST(CliReportIntegrationTest, InvalidTaxpayerFileFails) {
    const TemporaryCliFolder folder;
    const auto taxpayer =
        folder.writeText("taxpayer.json",
                         R"({"taxNumber": "12345679", "isResident": true, "filingType": "S"})");
    const auto history = folder.writeCsv("history.csv", {});

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: the taxpayer file taxpayer.json is not valid: \"filingType\" is not "
              "read from the taxpayer file: the report is an original return, or a self-report "
              "with --self-report.\n"
              "Run 'taxbroker report --help' for the usage.\n");
    EXPECT_FALSE(std::filesystem::exists(folder.outputDirectory()));
}

TEST(CliReportIntegrationTest, OutputPathThatIsAFileFails) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             history,
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: --out must be a folder, not a file.\n"
              "Run 'taxbroker report --help' for the usage.\n");
}

TEST(CliReportIntegrationTest, YearWithAPlusSignFails) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});

    const auto result = run({"report",
                             "--year",
                             "+2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: --year must be a year from 2000 to 9999.\n"
              "Run 'taxbroker report --help' for the usage.\n");
}

TEST(CliReportIntegrationTest, YearWithLettersAfterTheDigitsFails) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});

    const auto result = run({"report",
                             "--year",
                             "2024x",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: --year must be a year from 2000 to 9999.\n"
              "Run 'taxbroker report --help' for the usage.\n");
}

TEST(CliReportIntegrationTest, YearAfter9999Fails) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});

    const auto result = run({"report",
                             "--year",
                             "10000",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: --year must be a year from 2000 to 9999.\n"
              "Run 'taxbroker report --help' for the usage.\n");
}

TEST(CliReportIntegrationTest, Year2000IsAcceptedAndAFileWithOnlyTheHeaderGivesNoData) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});

    const auto result = run({"report",
                             "--year",
                             "2000",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(result.mErr.empty());
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2000.xml"));
    EXPECT_EQ(result.mOut, R"(TaxBrokerReport 2000 (original return)
Input files: 1
  source-0001 history.csv
Reference data: built-in (ib-edavki 22220f5)
ECB rate files: built-in 2016 to 2025

Forms:
  Capital gains (Doh-KDVP): no data, no sale in 2000 needs a Doh-KDVP form
  Dividends (Doh-Div): no data, no dividend to report in 2000
  Bank-deposit interest (Doh-DHO): no data, no bank-deposit interest to report in 2000
  Other interest (Doh-Obr): no data, no cash interest or bond coupon to report in 2000

Investments with a sale in 2000: 0

Units past the holding period (tax free, not in the XML): 0

Fees in 2000 (information only, not in any form): none
Benefits in 2000 (information only, not in any form): none

Approximate tax for 2000 (information only, FURS makes the real assessment): none

Private-market events skipped (only a cash amount, no units): 0

Doh-KDVP errors: 0

Doh-KDVP warnings: 0
)");
}

TEST(CliReportIntegrationTest, Year9999IsAccepted) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});

    const auto result = run({"report",
                             "--year",
                             "9999",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(result.mErr.empty());
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): no data, no sale in 9999 needs a Doh-KDVP "
                         "form\n"));
    EXPECT_TRUE(folder.hasOutput("summary_9999.txt"));
}

TEST(CliReportIntegrationTest, TaxpayerGivenTwiceFails) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(
        result.mErr,
        "taxbroker: --taxpayer is given twice.\nRun 'taxbroker report --help' for the usage.\n");
}

TEST(CliReportIntegrationTest, OutputGivenTwiceFails) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: --out is given twice.\nRun 'taxbroker report --help' for the usage.\n");
    EXPECT_FALSE(std::filesystem::exists(folder.outputDirectory()));
}

TEST(CliReportIntegrationTest, CsvPathThatIsAFolderFails) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    std::filesystem::create_directory(folder.outputDirectory());

    // The output folder is given as the CSV.
    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             folder.outputDirectory()});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: The CSV file out does not exist or is not a file.\n"
              "Run 'taxbroker report --help' for the usage.\n");
}

TEST(CliReportIntegrationTest, TaxpayerPathThatIsAFolderFails) {
    const TemporaryCliFolder folder;
    const auto history = folder.writeCsv("history.csv", {});
    std::filesystem::create_directory(folder.outputDirectory());

    // The output folder is given as the taxpayer file.
    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             folder.outputDirectory(),
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: The taxpayer file out does not exist or is not a file.\n"
              "Run 'taxbroker report --help' for the usage.\n");
}

TEST(CliReportIntegrationTest, OptionsMayFollowTheCsvPath) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--trade-republic",
                             history,
                             "--out",
                             folder.outputDirectory(),
                             "--self-report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(result.mErr.empty());
    EXPECT_TRUE(contains(result.mOut,
                         "TaxBrokerReport 2024 (self-report)\n"
                         "The income forms are always original returns.\n"
                         "Input files: 1\n"
                         "  source-0001 history.csv\n"));
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));
}

TEST(CliReportIntegrationTest, MissingOutputFolderIsCreatedWithItsParentFolders) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    // Neither out nor out/2024 nor out/2024/report exists yet.
    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory() + "/2024/report",
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(folder.hasOutput("2024/report/Doh-KDVP_2024.xml"));
    EXPECT_TRUE(folder.hasOutput("2024/report/summary_2024.txt"));
}

TEST(CliReportIntegrationTest, SaleOfOnlyLongHeldUnitsGivesNoDataAndListsThem) {
    // Sale in 2025, so 15 years: both units from 2005 are past the holding period and tax free.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2005-04-01T09:00:00Z,2005-04-01,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,2,10,-20,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-06-02T09:00:00Z,2025-06-02,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_EQ(result.mOut, R"(TaxBrokerReport 2025 (original return)
Input files: 1
  source-0001 history.csv
Reference data: built-in (ib-edavki 22220f5)
ECB rate files: built-in 2016 to 2025

Forms:
  Capital gains (Doh-KDVP): no data, no sale in 2025 needs a Doh-KDVP form
  Dividends (Doh-Div): no data, no dividend to report in 2025
  Bank-deposit interest (Doh-DHO): no data, no bank-deposit interest to report in 2025
  Other interest (Doh-Obr): no data, no cash interest or bond coupon to report in 2025

Investments with a sale in 2025: 1
  XX0000000001 Synthetic Share: only units past the holding period, not in the XML

Units past the holding period (tax free, not in the XML): 1
  XX0000000001 Synthetic Share: sale 2025-06-02, 2.0000 units

Fees in 2025 (information only, not in any form): none
Benefits in 2025 (information only, not in any form): none

Approximate tax for 2025 (information only, FURS makes the real assessment): none

Private-market events skipped (only a cash amount, no units): 0

Doh-KDVP errors: 0

Doh-KDVP warnings: 0
)");
}

TEST(CliReportIntegrationTest, ARejectedDividendRowBlocksOnlyDohDiv) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
            // amount is "ten", not a number.
            R"(2024-04-01T09:00:00Z,2024-04-01,DEFAULT,CASH,DIVIDEND,STOCK,Synthetic Share,XX0000000001,,,ten,,,EUR,,,,,synthetic-dividend-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // The error affects Doh-Div only: Doh-KDVP is still generated, Doh-Div is blocked (exit 1).
    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_FALSE(folder.hasOutput("Doh-Div_2024.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "  Capital gains (Doh-KDVP): generated, written to Doh-KDVP_2024.xml\n"
                         "  Dividends (Doh-Div): blocked, no XML was written (see the errors "
                         "below)\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Doh-KDVP errors: 0\n\nDoh-KDVP warnings: 0\n\n"
                         "Doh-Div errors: 1\n"
                         "  diagnostic-0001 invalid_value, history.csv row 4\n"));
}

TEST(CliReportIntegrationTest, ADividendWarningIsListedUnderDohDivAndTheFormIsWritten) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
            // name is blank.
            R"(2024-04-01T09:00:00Z,2024-04-01,DEFAULT,CASH,DIVIDEND,STOCK,,XX0000000001,,,10,,,EUR,,,,,synthetic-dividend-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // The warnings affect Doh-Div only, and Doh-Div is written with its one row.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(folder.hasOutput("Doh-Div_2024.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "  Dividends (Doh-Div): generated, 1 row, written to Doh-Div_2024.xml\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Doh-KDVP errors: 0\n\nDoh-KDVP warnings: 0\n\n"
                         "Doh-Div errors: 0\n\n"
                         "Doh-Div warnings: 2\n"
                         "  diagnostic-0001 missing_field, history.csv row 4\n"));
    // The dividend stage adds its own warning: XX0000000001 is not in the reference files.
    EXPECT_TRUE(contains(result.mOut,
                         "  diagnostic-0002 dividend_payer_not_found, XX0000000001, "
                         "2024-04-01, history.csv row 4\n"));
}

TEST(CliReportIntegrationTest, AnOptionEndsAFileListAndIsReadAsAnOption) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history,
                             "--self-report"});

    // "--self-report" ends the list of history.csv, so it is the option and not a CSV path.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(result.mErr.empty());
    EXPECT_EQ(result.mOut.rfind("TaxBrokerReport 2024 (self-report)\n", 0), 0U);
}

TEST(CliReportIntegrationTest, SelfReportGivenTwiceFails) {
    const auto result = run({"report", "--self-report", "--self-report"});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_EQ(result.mErr,
              "taxbroker: --self-report is given twice.\n"
              "Run 'taxbroker report --help' for the usage.\n");
}

TEST(CliReportIntegrationTest, OutputFolderThatCannotBeCreatedFails) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv("history.csv", {});

    // The output folder would be inside a file.
    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             taxpayer + "/out",
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mOut.empty());
    EXPECT_EQ(result.mErr, "taxbroker: the output folder cannot be created.\n");
}

TEST(CliReportIntegrationTest, XmlThatCannotBeWrittenFails) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
        });
    // A folder where the XML file should go.
    std::filesystem::create_directories(folder.outputDirectory() + "/Doh-KDVP_2024.xml");

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mOut.empty());
    EXPECT_EQ(result.mErr, "taxbroker: Doh-KDVP_2024.xml cannot be written.\n");
    EXPECT_FALSE(folder.hasOutput("summary_2024.txt"));
}

TEST(CliReportIntegrationTest, SummaryThatCannotBeWrittenFails) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
        });
    // A folder where the summary file should go.
    std::filesystem::create_directories(folder.outputDirectory() + "/summary_2025.txt");

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mOut.empty());
    EXPECT_EQ(result.mErr, "taxbroker: summary_2025.txt cannot be written.\n");
}

TEST(CliReportIntegrationTest, SummaryThatCannotBeWrittenInAGeneratedYearWritesNoXml) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
        });
    // A folder where the summary file should go.
    std::filesystem::create_directories(folder.outputDirectory() + "/summary_2024.txt");

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // The XML could be written, but exit 2 means nothing was written.
    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mOut.empty());
    EXPECT_EQ(result.mErr, "taxbroker: summary_2024.txt cannot be written.\n");
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml.tmp"));
}

TEST(CliReportIntegrationTest, SummaryThatCannotBeWrittenKeepsTheOldXmlOfABlockedYear) {
    // Buy 10 @ 30, sell 10 @ 20: a loss whose question --no-input leaves open, so the year is
    // blocked.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,30,-300,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,20,200,,,EUR,,,,,synthetic-sell-1,,,,)",
        });
    std::filesystem::create_directory(folder.outputDirectory());
    (void)folder.writeText("out/Doh-KDVP_2025.xml", "an old file of an earlier run");
    // A folder where the summary file should go.
    std::filesystem::create_directory(folder.outputDirectory() + "/summary_2025.txt");

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--no-input",
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // A blocked run deletes the old XML, but not when it fails with exit 2.
    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mOut.empty());
    EXPECT_EQ(result.mErr, "taxbroker: summary_2025.txt cannot be written.\n");
    EXPECT_EQ(folder.readOutput("Doh-KDVP_2025.xml"), "an old file of an earlier run");
}

TEST(CliReportIntegrationTest, TemporarySummaryThatCannotBeWrittenChangesNothing) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
        });
    std::filesystem::create_directory(folder.outputDirectory());
    (void)folder.writeText("out/Doh-KDVP_2024.xml", "an old file of an earlier run");
    (void)folder.writeText("out/summary_2024.txt", "an old summary of an earlier run");
    // A folder where the summary is written before it replaces the old one.
    std::filesystem::create_directory(folder.outputDirectory() + "/summary_2024.txt.tmp");

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mOut.empty());
    EXPECT_EQ(result.mErr, "taxbroker: summary_2024.txt cannot be written.\n");

    // The files of the earlier run are unchanged, and the new XML's temporary file is deleted.
    EXPECT_EQ(folder.readOutput("Doh-KDVP_2024.xml"), "an old file of an earlier run");
    EXPECT_EQ(folder.readOutput("summary_2024.txt"), "an old summary of an earlier run");
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml.tmp"));
    // The folder in the way was not made by the run, so it stays.
    EXPECT_TRUE(folder.hasOutput("summary_2024.txt.tmp"));
}

TEST(CliReportIntegrationTest, TemporaryXmlThatCannotBeWrittenChangesNothing) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
        });
    // A folder where the XML is written before it replaces an old one.
    std::filesystem::create_directories(folder.outputDirectory() + "/Doh-KDVP_2024.xml.tmp");

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitFailure);
    EXPECT_TRUE(result.mOut.empty());
    EXPECT_EQ(result.mErr, "taxbroker: Doh-KDVP_2024.xml cannot be written.\n");
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_FALSE(folder.hasOutput("summary_2024.txt"));
    EXPECT_FALSE(folder.hasOutput("summary_2024.txt.tmp"));
}

// Excluding failed investments

/// XX0000000001 is fine (1 unit bought at EUR 10 and sold at EUR 30). XX0000000002 sells 2 units
/// of 1 bought: incomplete history, row 5.
std::string twoInvestmentsHistory(const TemporaryCliFolder& aFolder) {
    return aFolder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Other,XX0000000002,1,10,-10,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Other,XX0000000002,-2,30,60,,,EUR,,,,,synthetic-sell-2,,,,)",
        });
}

TEST(CliReportIntegrationTest, ExcludingAFailedInvestmentWritesTheRestWithoutIt) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = twoInvestmentsHistory(folder);

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "exclude\n");

    // 2 units sold, 1 bought: XX0000000002 is left out as a whole, with its purchase.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    ASSERT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_EQ(result.mOut,
              R"(Question request-0001: Doh-KDVP cannot include 1 investment:
  XX0000000002 Synthetic Other: incomplete_history
  exclude: write Doh-KDVP without every investment listed here; they are not in the
  XML, and the summary lists them. fail: write no Doh-KDVP. cancel: no answer, and no
  Doh-KDVP.
Your answer (exclude, fail or cancel):

TaxBrokerReport 2024 (original return)
Input files: 1
  source-0001 history.csv
Reference data: built-in (ib-edavki 22220f5)
ECB rate files: built-in 2016 to 2025

Forms:
  Capital gains (Doh-KDVP): generated without 1 excluded investment, written to Doh-KDVP_2024.xml
  Dividends (Doh-Div): no data, no dividend to report in 2024
  Bank-deposit interest (Doh-DHO): no data, no bank-deposit interest to report in 2024
  Other interest (Doh-Obr): no data, no cash interest or bond coupon to report in 2024

Investments with a sale in 2024: 2
  XX0000000001 Synthetic Share: listed, 1 sale, 1.0000 units
  XX0000000002 Synthetic Other: excluded (incomplete_history)
    sale 2024-03-10, history.csv row 5

Excluded investments (not in the XML): 1
  XX0000000002 Synthetic Other: incomplete_history

Units past the holding period (tax free, not in the XML): 0

Fees in 2024 (information only, not in any form): none
Benefits in 2024 (information only, not in any form): none

Approximate tax for 2024 (information only, FURS makes the real assessment):
  Capital gains: 4.90 EUR (probably no tax to pay: FURS does not assess a tax of 10 EUR or less)
  Total: 0.00 EUR

Private-market events skipped (only a cash amount, no units): 0

Doh-KDVP errors: 1
  diagnostic-0001 incomplete_history, XX0000000002 Synthetic Other, 2024-03-10, history.csv row 5
    Earlier purchase history is missing: this sale needs more units than the earlier purchases left. Add the older or missing statements.
    Resolved by your answer: the investment is left out of the XML.

Doh-KDVP warnings: 0

Answered in this run: 1
  1 failed investment: leave the failed investments out
)");
    EXPECT_TRUE(result.mOut.ends_with(folder.readOutput("summary_2024.txt")));

    // Only XX0000000001 is in the XML: its purchase of 1 unit at EUR 10 and its sale at EUR 30.
    const auto xml = folder.readOutput("Doh-KDVP_2024.xml");

    EXPECT_TRUE(contains(xml, R"xml(            <Purchase>
              <F1>2024-01-10</F1>
              <F2>B</F2>
              <F3>1.0000</F3>
              <F4>10.0000</F4>
              <F5>0.0000</F5>
            </Purchase>
            <F8>1.0000</F8>
)xml"));
    EXPECT_TRUE(contains(xml, R"xml(            <Sale>
              <F6>2024-03-10</F6>
              <F7>1.0000</F7>
              <F9>30.0000</F9>
              <F10>true</F10>
            </Sale>
            <F8>0.0000</F8>
)xml"));
    EXPECT_FALSE(contains(xml, "XX0000000002"));
    EXPECT_FALSE(contains(xml, "Synthetic Other"));
    expectValidForKdvpSchemas(xml);

    const auto fifoLists = fifoOverKdvpRows(xml);

    ASSERT_EQ(fifoLists.size(), 1U);
    EXPECT_TRUE(fifoLists.at(0).mProblems.empty());
    // 30 - 10 = 20.
    EXPECT_EQ(fifoLists.at(0).mSaleGains, (std::vector<std::string>{"20"}));
}

TEST(CliReportIntegrationTest, FailingTheReportWritesNoXml) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = twoInvestmentsHistory(folder);

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "fail\n");

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): blocked, no XML was written (see the errors "
                         "below)\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000002 Synthetic Other: blocked (incomplete_history)\n"
                         "    sale 2024-03-10, history.csv row 5\n"));
    EXPECT_FALSE(contains(result.mOut, "Excluded investments"));
    EXPECT_FALSE(contains(result.mOut, "Open questions"));
    EXPECT_TRUE(contains(result.mOut,
                         "Answered in this run: 1\n"
                         "  1 failed investment: block the report\n"));
}

TEST(CliReportIntegrationTest, CancellingTheExclusionQuestionWritesNoXml) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = twoInvestmentsHistory(folder);

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "cancel\n");

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_FALSE(contains(result.mOut, "Open questions"));
    EXPECT_TRUE(
        contains(result.mOut, "  XX0000000002 Synthetic Other: blocked (incomplete_history)\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Answered in this run: 1\n"
                         "  1 failed investment: cancelled\n"));
}

TEST(CliReportIntegrationTest, NoInputLeavesTheExclusionQuestionOpen) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = twoInvestmentsHistory(folder);

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--no-input",
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_FALSE(contains(result.mOut, "Question request-0001"));
    EXPECT_TRUE(contains(result.mOut,
                         "Open questions: 1\n"
                         "  request-0001 capital_gains_failure_resolution_required, 1 "
                         "investment\n"
                         "  Run the command again in a terminal (without --no-input) to answer "
                         "them.\n"));
}

std::string readTestData(std::string_view aFolder, std::string_view aName);

/// XX0000000001: 0.6 units bought in 2022, 0.25 sold in 2023, a sale of 0.5 in 2024 that is 0.15
/// units short, 1 unit bought and 0.2 sold. Its rows are those of `developer_export.csv`.
std::string developerExportHistory(const TemporaryCliFolder& aFolder) {
    return aFolder.writeCsv(
        "history.csv",
        {
            R"(2022-03-01T09:00:00Z,2022-03-01,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,0.6,100,-60,,,EUR,,,,,synthetic-buy-2022,,,,)",
            R"(2023-08-01T09:00:00Z,2023-08-01,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-0.25,110,27.5,,,EUR,,,,,synthetic-sell-2023,,,,)",
            R"(2024-05-01T09:00:00Z,2024-05-01,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-0.5,120,60,,,EUR,,,,,synthetic-sell-short,,,,)",
            R"(2024-09-01T09:00:00Z,2024-09-01,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,90,-90,,,EUR,,,,,synthetic-buy-2024,,,,)",
            R"(2024-10-01T09:00:00Z,2024-10-01,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-0.2,95,19,,,EUR,,,,,synthetic-sell-after,,,,)",
        });
}

TEST(CliReportIntegrationTest, TheDeveloperExportWritesAnUnsafeFileAfterOneConfirmation) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = developerExportHistory(folder);

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--developer-export",
                             "--trade-republic",
                             history},
                            "developer\nconfirm\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(result.mErr.empty());

    // The file has its own name; the normal name is not written.
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2024_UNSAFE.xml"));
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));

    // Rows: 0.35 units open at the short sale, the short sale in full without F10 (F8 0.35 - 0.5 =
    // -0.15), the purchase of 1 (F8 0.85) and the sale of 0.2 (F8 0.65).
    const auto xml = folder.readOutput("Doh-KDVP_2024_UNSAFE.xml");

    EXPECT_EQ(xml, readTestData("cli", "Doh-KDVP_2024_developer.golden.xml"));
    expectValidForKdvpSchemas(xml);

    // One combined question, then the three steps without asking again.
    EXPECT_TRUE(contains(result.mOut,
                         "Your answer (exclude, fail, developer or cancel):\n"
                         "Developer export (UNSAFE): the purchase history is missing for 1 "
                         "investment:\n"
                         "  XX0000000001 Synthetic Share: incomplete_history\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  Capital gains (Doh-KDVP): generated, UNSAFE, written to "
                         "Doh-KDVP_2024_UNSAFE.xml\n"
                         "    UNSAFE, the purchase history is missing: XX0000000001 Synthetic "
                         "Share\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Answered in this run: 4\n"
                         "  1 failed investment: write an unsafe export (developer mode)\n"
                         "  developer export, step 1 of 3, 1 failed investment: confirmed\n"
                         "  developer export, step 2 of 3, 1 failed investment: confirmed\n"
                         "  developer export, step 3 of 3, 1 failed investment: confirmed\n"));
}

TEST(CliReportIntegrationTest, CancellingTheDeveloperConfirmationAsksTheChoiceAgain) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = developerExportHistory(folder);

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--developer-export",
                             "--trade-republic",
                             history},
                            "developer\ncancel\nfail\n");

    // The cancel wrote nothing and recorded nothing; the failure choice is asked again.
    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024_UNSAFE.xml"));
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Your answer (confirm or cancel):\n"
                         "Your answer (exclude, fail, developer or cancel):\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Answered in this run: 1\n"
                         "  1 failed investment: block the report\n"));
}

TEST(CliReportIntegrationTest, WithoutTheDeveloperFlagTheChoiceHasNoDeveloperWord) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = developerExportHistory(folder);

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "developer\nfail\n");

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_TRUE(contains(result.mOut,
                         "Your answer (exclude, fail or cancel):\n"
                         "Answer exclude, fail or cancel.\n"));
    EXPECT_FALSE(contains(result.mOut, "developer: write an unsafe"));
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024_UNSAFE.xml"));
}

TEST(CliReportIntegrationTest, NoExclusionIsSavedAndTheNextRunAsksAgain) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = twoInvestmentsHistory(folder);
    const std::vector<std::string> arguments{"report",
                                             "--year",
                                             "2024",
                                             "--taxpayer",
                                             taxpayer,
                                             "--out",
                                             folder.outputDirectory(),
                                             "--trade-republic",
                                             history};

    EXPECT_EQ(run(arguments, "exclude\n").mExitCode, kExitSuccess);
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));

    // The second run has no answer, so the XML of the first run is kept and named as old.
    auto again = arguments;

    again.insert(again.begin() + 7, "--no-input");

    const auto second = run(again);

    EXPECT_EQ(second.mExitCode, kExitBlocked);
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(contains(second.mOut,
                         "    Doh-KDVP_2024.xml in the output folder is from an earlier run, not "
                         "from this run.\n"));
    EXPECT_TRUE(contains(second.mOut, "Open questions: 1\n"));
    EXPECT_FALSE(contains(second.mOut, "Answered in this run"));
}

TEST(CliReportIntegrationTest, ExcludingEveryInvestmentWithASaleGivesNoData) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Other,XX0000000002,1,10,-10,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Other,XX0000000002,-2,30,60,,,EUR,,,,,synthetic-sell-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "exclude\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): no data, nothing is left to report after the "
                         "excluded investments\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Excluded investments (not in the XML): 1\n"
                         "  XX0000000002 Synthetic Other: incomplete_history\n"));
}

TEST(CliReportIntegrationTest, AnExcludedInvestmentAndOnlyLongHeldUnitsGiveNoData) {
    // XX0000000001 sells 2 units bought in 2005: past the 15-year holding period, so no row.
    // XX0000000002 sells 2 after buying 1 (incomplete history) and is excluded. Nothing is left
    // to list, although XX0000000001 has a sale in 2025 and is not excluded.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2005-04-01T09:00:00Z,2005-04-01,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,2,10,-20,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-06-02T09:00:00Z,2025-06-02,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Other,XX0000000002,1,10,-10,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Other,XX0000000002,-2,30,60,,,EUR,,,,,synthetic-sell-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "exclude\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): no data, nothing is left to report after the "
                         "excluded investments\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000001 Synthetic Share: only units past the holding period, not "
                         "in the XML\n"
                         "  XX0000000002 Synthetic Other: excluded (incomplete_history)\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Units past the holding period (tax free, not in the XML): 1\n"
                         "  XX0000000001 Synthetic Share: sale 2025-06-02, 2.0000 units\n"));
}

TEST(CliReportIntegrationTest, OnlyTheErrorOfTheExcludedInvestmentIsResolvedAmongWarnings) {
    // The exclusion marks the error it resolves by its position among the diagnostics. Warnings
    // of a private fund come before and after the incomplete history of XX0000000002, so a
    // wrong position marks a warning instead: the error then still blocks and no XML is written.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Other,XX0000000002,1,10,-10,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Other,XX0000000002,-2,30,60,,,EUR,,,,,synthetic-sell-2,,,,)",
            R"(2024-02-01T09:00:00Z,2024-02-01,DEFAULT,CASH,PRIVATE_MARKET_BUY,PRIVATE_FUND,Synthetic Private Fund,XX0000000009,,,-100,,,EUR,,,,,synthetic-private-buy-1,,,,)",
            R"(2024-11-15T09:00:00Z,2024-11-15,DEFAULT,CASH,PRIVATE_MARKET_SELL,PRIVATE_FUND,Synthetic Private Fund,XX0000000009,,,150,,,EUR,,,,,synthetic-private-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "exclude\n");

    // Only the incomplete history is resolved; both private-fund warnings stay as they are.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): generated without 1 excluded investment, "
                         "written to Doh-KDVP_2024.xml\n"));
    EXPECT_TRUE(contains(result.mOut, R"(Doh-KDVP errors: 1
  diagnostic-0001 incomplete_history, XX0000000002 Synthetic Other, 2024-03-10, history.csv row 5
    Earlier purchase history is missing: this sale needs more units than the earlier purchases left. Add the older or missing statements.
    Resolved by your answer: the investment is left out of the XML.

Doh-KDVP warnings: 2
  diagnostic-0002 unsupported_tax_treatment, XX0000000009 Synthetic Private Fund, 2024-02-01, history.csv row 6
    Private-market events have only a cash amount, without units or a price, so they are skipped and are not in the Doh-KDVP report. Check whether you have to report them yourself.
  diagnostic-0003 unsupported_tax_treatment, XX0000000009 Synthetic Private Fund, 2024-11-15, history.csv row 7
    Private-market events have only a cash amount, without units or a price, so they are skipped and are not in the Doh-KDVP report. Check whether you have to report them yourself.
)"));
    EXPECT_FALSE(contains(folder.readOutput("Doh-KDVP_2024.xml"), "XX0000000002"));
}

TEST(CliReportIntegrationTest, ARetainedLossIsAskedBeforeTheExclusionQuestion) {
    // XX0000000001 sells 1 unit bought at EUR 30 for EUR 10, a loss that the files cannot decide,
    // so it is asked first; the exclusion question of XX0000000002 comes after it.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,30,-30,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1,10,10,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Other,XX0000000002,1,10,-10,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Other,XX0000000002,-2,30,60,,,EUR,,,,,synthetic-sell-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "no\nexclude\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    ASSERT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));
    // The loss sale is on row 3, before row 5 of the exclusion question, so it has request-0001;
    // after its answer, the exclusion question is the only one left.
    EXPECT_TRUE(result.mOut.starts_with(
        "Question request-0001: the 30-day loss rule for XX0000000001 Synthetic Share\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Question request-0001: Doh-KDVP cannot include 1 investment:\n"
                         "  XX0000000002 Synthetic Other: incomplete_history\n"));
    EXPECT_TRUE(contains(result.mOut, "Answered in this run: 2\n"));

    // The answer no: the loss of XX0000000001 is deductible (F10 true).
    const auto xml = folder.readOutput("Doh-KDVP_2024.xml");

    EXPECT_TRUE(contains(xml, R"xml(            <Sale>
              <F6>2024-03-10</F6>
              <F7>1.0000</F7>
              <F9>10.0000</F9>
              <F10>true</F10>
            </Sale>)xml"));
    EXPECT_FALSE(contains(xml, "XX0000000002"));
}

TEST(CliReportIntegrationTest, AnExcludedPrivateFundIsNeverAskedItsLossQuestion) {
    // The private-fund sale at a loss (bought at 30, sold at 10) could have a loss question of
    // its own, but the private-fund class is not supported, so its error is listed. The exclusion
    // question comes first because it lists XX0000000005, and excluding it drops the loss question,
    // so only one answer is typed. XX0000000001 stays.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,PRIVATE_FUND,Synthetic Private Fund,XX0000000005,1,30,-30,,,EUR,,,,,synthetic-buy-5,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,PRIVATE_FUND,Synthetic Private Fund,XX0000000005,-1,10,10,,,EUR,,,,,synthetic-sell-5,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "exclude\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    ASSERT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(
        contains(result.mOut,
                 "  XX0000000005 Synthetic Private Fund: excluded (unsupported_tax_treatment)\n"));
    EXPECT_TRUE(
        result.mOut.starts_with("Question request-0001: Doh-KDVP cannot include 1 investment:\n"));
    EXPECT_FALSE(contains(result.mOut, "the 30-day loss rule"));
    EXPECT_TRUE(contains(result.mOut, "Answered in this run: 1\n"));
    EXPECT_TRUE(contains(result.mOut, "Capital gains (Doh-KDVP): generated without 1 excluded "));
    EXPECT_FALSE(contains(folder.readOutput("Doh-KDVP_2024.xml"), "XX0000000005"));
}

TEST(CliReportIntegrationTest, AFileErrorSuppressesTheExclusionQuestion) {
    // A sale row with an invalid price is rejected: a row error that no exclusion solves.
    // XX0000000002 has incomplete history, but it is not offered.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto purchases = folder.writeCsv(
        "purchases.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Other,XX0000000002,1,10,-10,,,EUR,,,,,synthetic-buy-2,,,,)",
        });
    const auto sales = folder.writeCsv(
        "sales.csv",
        {
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Other,XX0000000002,-2,30,60,,,EUR,,,,,synthetic-sell-2,,,,)",
            // The price is not a number.
            R"(2024-03-11T09:00:00Z,2024-03-11,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1,abc,30,,,EUR,,,,,synthetic-sell-3,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             purchases,
                             sales},
                            "exclude\n");

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_FALSE(contains(result.mOut, "Question request-0001"));
    EXPECT_FALSE(contains(result.mOut, "Open questions"));
    EXPECT_FALSE(contains(result.mOut, "Answered in this run"));
    EXPECT_TRUE(
        contains(result.mOut, "  XX0000000002 Synthetic Other: blocked (incomplete_history)\n"));
}

TEST(CliReportIntegrationTest, AnUnknownClassAnsweredCapitalWritesTheInvestment) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,,Synthetic Share,XX0000000001,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "capital\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    ASSERT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(contains(folder.readOutput("Doh-KDVP_2024.xml"), "XX0000000001"));
    EXPECT_TRUE(result.mOut.starts_with(
        "Question request-0001: the asset class of XX0000000001 Synthetic Share is missing, not "
        "recognized or differs between rows (class in the files: (blank)).\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Answered in this run: 1\n"
                         "  XX0000000001 Synthetic Share, asset class: report it as shares or "
                         "fund units (Doh-KDVP)\n"));
    EXPECT_FALSE(contains(result.mOut, "Excluded items"));
}

TEST(CliReportIntegrationTest, AnUnknownClassAnsweredExcludeLeavesItOutAsAUserChoice) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,,Synthetic Mystery,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,,Synthetic Mystery,XX0000000001,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-01-11T09:00:00Z,2024-01-11,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000002,1,10,-10,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2024-03-11T09:00:00Z,2024-03-11,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000002,-1,30,30,,,EUR,,,,,synthetic-sell-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "exclude\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    ASSERT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(contains(folder.readOutput("Doh-KDVP_2024.xml"), "XX0000000002"));
    EXPECT_FALSE(contains(folder.readOutput("Doh-KDVP_2024.xml"), "XX0000000001"));
    EXPECT_TRUE(contains(result.mOut,
                         "Investments with a sale in 2024: 1\n"
                         "  XX0000000002 Synthetic Share: listed, 1 sale, 1.0000 units\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Excluded items (left out of the reports, not in the XML): 1\n"
                         "  XX0000000001 Synthetic Mystery: unknown class, your choice\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  diagnostic-0003 tax_category_not_reported, XX0000000001 Synthetic "
                         "Mystery, 2024-01-10, history.csv row 2 (+1 more)\n"));
}

TEST(CliReportIntegrationTest, ATradeWithoutAnIsinGetsNoClassificationQuestion) {
    // The parser rejects the first row (blank ISIN), so there is no instrument to classify: the
    // parser error blocks, and no classification question is asked.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,,Synthetic Mystery,,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_FALSE(contains(result.mOut, "tax_classification_required"));
    EXPECT_FALSE(contains(result.mOut, "Excluded items"));
    EXPECT_TRUE(contains(result.mOut, "missing_field"));
}

TEST(CliReportIntegrationTest, CancellingTheClassQuestionIsNotAnExclusion) {
    // Cancel leaves a blocking error, which the exclusion question lists; only its answer
    // leaves the investment out of the XML.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,,Synthetic Mystery,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,,Synthetic Mystery,XX0000000001,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-01-11T09:00:00Z,2024-01-11,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000002,1,10,-10,,,EUR,,,,,synthetic-buy-2,,,,)",
            R"(2024-03-11T09:00:00Z,2024-03-11,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000002,-1,30,30,,,EUR,,,,,synthetic-sell-2,,,,)",
        });

    const auto cancelled = run({"report",
                                "--year",
                                "2024",
                                "--taxpayer",
                                taxpayer,
                                "--out",
                                folder.outputDirectory(),
                                "--trade-republic",
                                history},
                               "cancel\n");

    // The input ends at the exclusion question: it stays open and nothing is written.
    EXPECT_EQ(cancelled.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(contains(cancelled.mOut,
                         "Question request-0001: Doh-KDVP cannot include 1 investment:\n"
                         "  XX0000000001 Synthetic Mystery: tax_classification_unknown\n"));
    EXPECT_FALSE(contains(cancelled.mOut, "Excluded items"));

    const auto excluded = run({"report",
                               "--year",
                               "2024",
                               "--taxpayer",
                               taxpayer,
                               "--out",
                               folder.outputDirectory(),
                               "--trade-republic",
                               history},
                              "cancel\nexclude\n");

    EXPECT_EQ(excluded.mExitCode, kExitSuccess);
    ASSERT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_FALSE(contains(folder.readOutput("Doh-KDVP_2024.xml"), "XX0000000001"));
    EXPECT_TRUE(contains(excluded.mOut,
                         "Excluded investments (not in the XML): 1\n"
                         "  XX0000000001 Synthetic Mystery: tax_classification_unknown\n"));
}

TEST(CliReportIntegrationTest, ABondIsLeftOutWithItsUnitsAndMaturity) {
    // A bond bought in 2025 (1000 units), matured on 2025-08-14, cancelled and booked again:
    // 1000 out, 1000 back, 1000 out is 1000 matured. The share sale is still written.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-02-03T09:00:00Z,2025-02-03,DEFAULT,TRADING,BUY,BOND,Synthetic Bond,XS0000000001,1000,1,-1000,,,EUR,,,,,synthetic-bond-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2025-08-14T15:01:00.000Z,2025-08-14,DEFAULT,CORPORATE_ACTION,FINAL_MATURITY,BOND,Synthetic Bond,XS0000000001,-1000,,,,,,,,,FINAL_MATURITY XS0000000001,synthetic-bond-maturity-001,,,,)",
            R"(2025-08-21T09:00:00.000Z,2025-08-14,DEFAULT,CORPORATE_ACTION,FINAL_MATURITY_CANCELLED,BOND,Synthetic Bond,XS0000000001,1000,,,,,,,,,FINAL_MATURITY XS0000000001,synthetic-bond-cancel-001,,,,)",
            R"(2025-08-21T09:02:00.000Z,2025-08-14,DEFAULT,CORPORATE_ACTION,FINAL_MATURITY,BOND,Synthetic Bond,XS0000000001,-1000,,,,,,,,,FINAL_MATURITY XS0000000001,synthetic-bond-maturity-002,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // The bond matured in the year asks its type, so Doh-Obr is blocked without an answer.
    EXPECT_EQ(result.mExitCode, kExitBlocked);
    ASSERT_TRUE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_FALSE(contains(folder.readOutput("Doh-KDVP_2025.xml"), "XS0000000001"));
    EXPECT_TRUE(contains(result.mOut,
                         "Excluded items (left out of the reports, not in the XML): 1\n"
                         "  XS0000000001 Synthetic Bond: bond, tax rule: debt security, only its "
                         "interest is taxable; bought 1000.0000, sold 0.0000, matured 1000.0000 "
                         "units, maturity 2025-08-14\n"));
}

TEST(CliReportIntegrationTest, ACryptoSaleWithTooFewUnitsAndASplitRowIsNoErrorOrQuestion) {
    // The crypto sale needs 2 units but 1 was bought, and a split row follows 5 days later. Only
    // an investment in Doh-KDVP stops its pool there or asks the ratio; crypto is left out by a
    // tax rule, so the share sale is written and no question is asked.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,CRYPTO,Synthetic Coin,XX0000000005,1,10,-10,,,EUR,,,,,synthetic-buy-5,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-1,30,30,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,CRYPTO,Synthetic Coin,XX0000000005,-2,30,60,,,EUR,,,,,synthetic-sell-5,,,,)",
            R"(2024-03-15T09:00:00Z,2024-03-15,DEFAULT,CORPORATE_ACTION,SPLIT,CRYPTO,Synthetic Coin,XX0000000005,1,,,,,,,,,,synthetic-split-5,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    ASSERT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_FALSE(contains(folder.readOutput("Doh-KDVP_2024.xml"), "XX0000000005"));
    EXPECT_FALSE(contains(result.mOut, "Question request"));
    EXPECT_FALSE(contains(result.mOut, "incomplete_history"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000005 Synthetic Coin: crypto, tax rule: crypto is not part of "
                         "Doh-KDVP; check whether a separate crypto return applies to you\n"));
}

TEST(CliReportIntegrationTest, ABuyOnlyCryptoYearStillHasNoSaleToReport) {
    // Crypto is left out and listed, but it was only bought in 2024: no sale needs a form.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,CRYPTO,Synthetic Coin,XX0000000005,1,10,-10,,,EUR,,,,,synthetic-buy-5,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Capital gains (Doh-KDVP): no data, no sale in 2024 needs a Doh-KDVP "
                         "form\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "  XX0000000005 Synthetic Coin: crypto, tax rule: crypto is not part of "
                         "Doh-KDVP; check whether a separate crypto return applies to you\n"));
}

TEST(CliReportIntegrationTest, HelpExplainsTheExclusionQuestion) {
    const auto report = run({"report", "--help"});

    EXPECT_EQ(report.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(report.mOut,
                         "  - Investments you could leave out: when each problem that blocks "
                         "the report is tied to a\n"
                         "    single investment sold in the year (one or several, for example "
                         "earlier purchases are\n"
                         "    missing), the command asks one question that lists them all. "
                         "exclude: write Doh-KDVP\n"
                         "    without them; they are not in the XML and the summary lists them. "
                         "fail: write no\n"
                         "    Doh-KDVP. A problem with a file, a row, the year or the XML is not "
                         "solved this way. It\n"
                         "    comes after the questions of other investments and before those of "
                         "the listed ones,\n"
                         "    which exclude drops.\n"));
}

TEST(CliReportIntegrationTest, TheTerminalAsksTheDohDivFailureQuestion) {
    // The share sale makes Doh-KDVP. XX0000000001 pays a dividend in RUB, which has no official
    // rate after March 2022 in the built-in rates; XX0000000002 pays EUR 10.00.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-01-10T09:00:00Z,2024-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000009,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000009,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2024-04-01T09:00:00Z,2024-04-01,DEFAULT,CASH,DIVIDEND,STOCK,Synthetic Share A,XX0000000001,,,9,,,EUR,1000,RUB,0.009000,,synthetic-dividend-1,,,,)",
            R"(2024-04-02T09:00:00Z,2024-04-02,DEFAULT,CASH,DIVIDEND,STOCK,Synthetic Share B,XX0000000002,,,10,,,EUR,,,,,synthetic-dividend-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "exclude\n");

    // Doh-Div has no XML yet, so the exit code and the file are about Doh-KDVP only.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Question request-0001: Doh-Div cannot include 1 investment:\n"
                         "  XX0000000001 Synthetic Share A: "));
    EXPECT_TRUE(contains(result.mOut, "Answered in this run: 1\n"));
    EXPECT_TRUE(contains(result.mOut, "leave the failed investments out"));
    EXPECT_FALSE(contains(result.mOut, "Open questions"));
}

TEST(CliReportIntegrationTest, TheTerminalAsksTheBondTypeOfAMaturedBond) {
    // A bond bought on 2025-02-03 (1000 units) and matured on 2025-08-14.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-02-03T09:00:00Z,2025-02-03,DEFAULT,TRADING,BUY,BOND,Synthetic Bond,XS0000000001,1000,1,-1000,,,EUR,,,,,synthetic-bond-buy-1,,,,)",
            R"(2025-08-14T15:01:00.000Z,2025-08-14,DEFAULT,CORPORATE_ACTION,FINAL_MATURITY,BOND,Synthetic Bond,XS0000000001,-1000,,,,,,,,,FINAL_MATURITY XS0000000001,synthetic-bond-maturity-001,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "ordinary\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "Question request-0001: the type of the bond XS0000000001 Synthetic "
                         "Bond: sold 0.0000 and matured 1000.0000 units in the year (maturity "
                         "2025-08-14).\n"));
    EXPECT_TRUE(contains(result.mOut, "Answered in this run: 1\n"));
    EXPECT_TRUE(contains(result.mOut, "bond type: an ordinary bond"));
    EXPECT_FALSE(contains(result.mOut, "Open questions"));
}

TEST(CliReportIntegrationTest, NoInputListsTheBondTypeQuestionOpenAndBlocksDohObr) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-02-03T09:00:00Z,2025-02-03,DEFAULT,TRADING,BUY,BOND,Synthetic Bond,XS0000000001,1000,1,-1000,,,EUR,,,,,synthetic-bond-buy-1,,,,)",
            R"(2025-08-14T15:01:00.000Z,2025-08-14,DEFAULT,CORPORATE_ACTION,FINAL_MATURITY,BOND,Synthetic Bond,XS0000000001,-1000,,,,,,,,,FINAL_MATURITY XS0000000001,synthetic-bond-maturity-001,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--no-input",
                             "--trade-republic",
                             history});

    // The open question is about Doh-Obr, which is blocked without an answer: exit 1.
    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_TRUE(contains(result.mOut,
                         "  Other interest (Doh-Obr): blocked, no XML was written (see the errors "
                         "below)\n"));
    EXPECT_FALSE(contains(result.mOut, "Question request-0001"));
    EXPECT_TRUE(contains(result.mOut,
                         "Open questions: 1\n"
                         "  request-0001 income_details_required, XS0000000001 Synthetic Bond\n"));
}

TEST(CliReportIntegrationTest, TheTerminalAsksTheDepositInterestAllowance) {
    // Trade Republic is a bank from 6 December 2023, so this EUR 2.00 is deposit interest.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-06-01T10:00:00Z,2024-06-01,DEFAULT,CASH,INTEREST_PAYMENT,,,,,,2.00,,,EUR,,,,Synthetic interest,synthetic-interest-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "yes\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "Question request-0001: the bank-deposit interest imported for 2024 is "
                         "EUR 2.00, not above the EUR 1,000 allowance.\n"));
    EXPECT_TRUE(
        contains(result.mOut, "bank-deposit interest 2024: above EUR 1,000 with the other banks"));
    EXPECT_FALSE(contains(result.mOut, "Open questions"));
}

TEST(CliReportIntegrationTest, ATaxedCashInterestWithoutATreatyTextAsksNothing) {
    // Trade Republic is a broker before 6 December 2023, so this is cash interest of Doh-Obr; its
    // payer is the broker's company in DE, and the export has EUR 0.20 tax. The built-in reference
    // files have no `cash_interest` text for DE: no claim and no question, even with input open.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2023-11-01T10:00:00Z,2023-11-01,DEFAULT,CASH,INTEREST_PAYMENT,,,,,,1.23,,-0.20,EUR,,,,Synthetic broker interest,synthetic-interest-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2023",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_FALSE(contains(result.mOut, "Question request-0001"));
    EXPECT_FALSE(contains(result.mOut, "Open questions"));
    EXPECT_FALSE(contains(folder.readOutput("Doh-Obr_2023.xml"), "ReliefStatement"));
}

TEST(CliReportIntegrationTest, ASuppliedBondCouponTextClaimsATaxedCouponWithoutAQuestion) {
    // The bond is bought on 2023-01-10 and kept, so there is no bond type question. The coupon of
    // EUR 25.00 has EUR 3.00 tax and its issuer is in US. The supplied relief file has a
    // bond_coupon text for US, so the coupon is claimed with it: nothing is asked.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto payers = folder.writeText(
        "payers.csv",
        "isin,name,tax_number,address,country,instrument_kind,verified_on,isin_source,source,"
        "source_revision\n"
        "XX0000000010,Synthetic Issuer US,TAX-U,1 Main Street,US,bond,,issuer,manual,\n");
    const auto relief = folder.writeText("relief_statements.csv",
                                         "country,income,statement,source,source_revision\n"
                                         "US,bond_coupon,2. odstavek 11. člena,manual,\n");
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2023-01-10T10:00:00Z,2023-01-10,DEFAULT,TRADING,BUY,BOND,Synthetic Bond US,XX0000000010,1000,1,-1000,,,EUR,,,,,synthetic-bond-buy-1,,,,)",
            R"(2023-03-14T10:00:00Z,2023-03-14,DEFAULT,CASH,INTEREST_PAYMENT,BOND,Synthetic Bond US,XX0000000010,,,25.00,,-3.00,EUR,,,,Synthetic bond interest,synthetic-coupon-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2023",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--no-input",
                             "--reference-files",
                             payers,
                             relief,
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_FALSE(contains(result.mOut, "Question request-0001"));
    EXPECT_FALSE(contains(result.mOut, "Open questions"));
    EXPECT_FALSE(contains(result.mOut, "interest treaty claim"));
}

TEST(CliReportIntegrationTest, TheTerminalAsksWhichOfTwoReferenceRowsIsThePayer) {
    // The supplied payers.csv has two rows with different facts for XX0000000010 (a reference ISIN
    // needs a valid check digit).
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto payers = folder.writeText(
        "payers.csv",
        "isin,name,tax_number,address,country,instrument_kind,verified_on,isin_source,source,"
        "source_revision\n"
        "XX0000000010,Payer X,TAX-X,1 Main Street,DE,,,issuer,manual,\n"
        "XX0000000010,Payer Y,TAX-Y,2 Main Street,FR,,,issuer,manual,\n");
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-04-01T09:00:00Z,2024-04-01,DEFAULT,CASH,DIVIDEND,STOCK,Synthetic Share A,XX0000000010,,,10,,,EUR,,,,,synthetic-dividend-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--reference-files",
                             payers,
                             "--trade-republic",
                             history},
                            "2\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "Question request-0001: the payer of XX0000000010 Synthetic Share A has "
                         "several reference rows that differ:\n"
                         "  1: Payer X, 1 Main Street, DE\n"
                         "  2: Payer Y, 2 Main Street, FR\n"));
    EXPECT_TRUE(contains(result.mOut, "payer: payer row 2"));
    EXPECT_FALSE(contains(result.mOut, "Open questions"));
}

TEST(CliReportIntegrationTest, TheTerminalAsksWhatAnInterestPaymentOfUnknownTypeIs) {
    // An interest payment of an instrument with the class STOCK has an unclear type.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-03-10T09:00:00Z,2024-03-10,DEFAULT,CASH,INTEREST_PAYMENT,STOCK,Synthetic Payer,XX0000000001,,,12,,,EUR,,,,Synthetic interest,synthetic-interest-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "broker_cash_interest\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "Question request-0001: the interest payment of XX0000000001 Synthetic "
                         "Payer on 2024-03-10, 12.00 EUR, has a type that is missing, not "
                         "recognized or\n"));
    EXPECT_TRUE(contains(result.mOut, "interest on broker cash (Doh-Obr)"));
    EXPECT_FALSE(contains(result.mOut, "Open questions"));
}

TEST(CliReportIntegrationTest, ATaxedDividendOfACountryWithATreatyTextAsksNoTreatyQuestion) {
    // The payer is in BE, which has a treaty text in the built-in reference files, so the claim is
    // made without a question. The tax column of Trade Republic is negative (EUR -1.50 is a
    // foreign tax of EUR 1.50).
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto payers = folder.writeText(
        "payers.csv",
        "isin,name,tax_number,address,country,instrument_kind,verified_on,isin_source,source,"
        "source_revision\n"
        "XX0000000010,Payer X,TAX-X,1 Main Street,BE,,,issuer,manual,\n");
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-04-01T09:00:00Z,2024-04-01,DEFAULT,CASH,DIVIDEND,STOCK,Synthetic Share A,XX0000000010,,,10,,-1.5,EUR,,,,,synthetic-dividend-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--reference-files",
                             payers,
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_FALSE(contains(result.mOut, "treaty relief on the dividends"));
    EXPECT_FALSE(contains(result.mOut, "Open questions"));
}

TEST(CliReportIntegrationTest, TheTerminalAsksForATreatyTextOfACountryWithoutOne) {
    // The built-in reference files have no treaty text for SE, so the user is asked for one.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto payers = folder.writeText(
        "payers.csv",
        "isin,name,tax_number,address,country,instrument_kind,verified_on,isin_source,source,"
        "source_revision\n"
        "XX0000000010,Payer X,TAX-X,1 Main Street,SE,,,issuer,manual,\n");
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-04-01T09:00:00Z,2024-04-01,DEFAULT,CASH,DIVIDEND,STOCK,Synthetic Share A,XX0000000010,,,10,,-1.5,EUR,,,,,synthetic-dividend-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--reference-files",
                             payers,
                             "--trade-republic",
                             history},
                            "other\nArt. 10(2)\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "Question request-0001: treaty relief on the dividends from SE in 2024\n"
                         "  Foreign tax was withheld on 1 investment: XX0000000010\n"
                         "  The reference files have no treaty text for this country.\n"));
    EXPECT_TRUE(contains(result.mOut, "SE, treaty claim: treaty relief claimed: Art. 10(2)"));
    EXPECT_FALSE(contains(result.mOut, "Open questions"));
}

TEST(CliReportIntegrationTest, WithoutInputAnOpenTreatyQuestionIsListedAndMakesNoClaim) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto payers = folder.writeText(
        "payers.csv",
        "isin,name,tax_number,address,country,instrument_kind,verified_on,isin_source,source,"
        "source_revision\n"
        "XX0000000010,Payer X,TAX-X,1 Main Street,SE,,,issuer,manual,\n");
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2024-04-01T09:00:00Z,2024-04-01,DEFAULT,CASH,DIVIDEND,STOCK,Synthetic Share A,XX0000000010,,,10,,-1.5,EUR,,,,,synthetic-dividend-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--reference-files",
                             payers,
                             "--no-input",
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "Open questions: 1\n"
                         "  request-0001 income_details_required, treaty claim for SE\n"));
}

// Income forms

/// A file of the test data folder, such as a golden XML file or the full synthetic taxpayer.
std::string readTestData(std::string_view aFolder, std::string_view aName) {
    const auto path =
        std::filesystem::path{__FILE__}.parent_path().parent_path() / "test_data" / aFolder / aName;
    std::ifstream input{path, std::ios::binary};

    if (!input.is_open())
    {
        throw std::runtime_error{"Unable to open the test data file " + std::string{aName}};
    }

    return std::string{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
}

/// The rates of the income golden files (USD per 1 EUR), as an ECB file of 2025. The first and
/// the last day make the file count as a whole year.
constexpr std::string_view kEcbIncome2025 =
    R"(KEY,FREQ,CURRENCY,CURRENCY_DENOM,EXR_TYPE,EXR_SUFFIX,TIME_PERIOD,OBS_VALUE,OBS_STATUS
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2025-01-02,1.25,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2025-02-14,1.25,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2025-03-14,1.25,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2025-05-15,1.28,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2025-08-14,1.28,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2025-12-31,1.28,A
)";

TEST(CliReportIntegrationTest, TheIncomeFormsMatchTheGoldenFiles2025) {
    // The rows of the golden files of `tests/test_data/income/` (their README has the arithmetic):
    // five dividends, three Trade Republic interest payments (EUR 1.00 in all) and the bond
    // fixture with its two coupons of USD 20.00. USD per 1 EUR: 1.25 on 2025-02-14 and
    // 2025-03-14, 1.28 on 2025-05-15 and 2025-08-14.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", readTestData("cli", "taxpayer.json"));
    const auto rates = folder.writeText("rates.csv", kEcbIncome2025);
    const auto bondFixture = std::filesystem::path{__FILE__}.parent_path().parent_path() /
                             "test_data" / "csv" / "traderepublic_bond_maturity_fixture.csv";
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-03-14T09:00:00Z,2025-03-14,DEFAULT,CASH,DIVIDEND,STOCK,Apple Inc,US0378331005,,,10.02,,,EUR,12.53,USD,0.800000,,synthetic-dividend-1,,,,)",
            R"(2025-05-15T09:00:00Z,2025-05-15,DEFAULT,CASH,DIVIDEND,STOCK,Johnson & Johnson,US4781601046,,,15.63,,-2.40,EUR,20.00,USD,0.781250,,synthetic-dividend-2,,,,)",
            R"(2025-06-20T09:00:00Z,2025-06-20,DEFAULT,CASH,DIVIDEND,STOCK,Synthetic Fund,XX0000000010,,,5.00,,,EUR,,,,,synthetic-dividend-3,,,,)",
            R"(2025-07-01T09:00:00Z,2025-07-01,DEFAULT,CASH,DIVIDEND,STOCK,Krka d.d.,SI0031102120,,,3.00,,,EUR,,,,,synthetic-dividend-4,,,,)",
            R"(2025-09-10T09:00:00Z,2025-09-10,DEFAULT,CASH,DIVIDEND,STOCK,Banco Bradesco SA,US0594603039,,,4.00,,,EUR,,,,,synthetic-dividend-5,,,,)",
            R"(2025-01-31T10:00:00Z,2025-01-31,DEFAULT,CASH,INTEREST_PAYMENT,,,,,,0.33,,,EUR,,,,Synthetic bank interest,synthetic-interest-1,,,,)",
            R"(2025-02-28T10:00:00Z,2025-02-28,DEFAULT,CASH,INTEREST_PAYMENT,,,,,,0.33,,,EUR,,,,Synthetic bank interest,synthetic-interest-2,,,,)",
            R"(2025-03-31T10:00:00Z,2025-03-31,DEFAULT,CASH,INTEREST_PAYMENT,,,,,,0.34,,,EUR,,,,Synthetic bank interest,synthetic-interest-3,,,,)",
        });

    // Answers: the allowance question (EUR 1.00 is at most EUR 1,000) and the type of the bond
    // that matured in 2025.
    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--ecb-rates",
                             rates,
                             "--trade-republic",
                             history,
                             bondFixture.string()},
                            "yes\nordinary\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(result.mErr.empty());
    EXPECT_EQ(folder.readOutput("Doh-Div_2025.xml"),
              readTestData("income", "Doh-Div_2025.golden.xml"));
    EXPECT_EQ(folder.readOutput("Doh-DHO_2025.xml"),
              readTestData("income", "Doh-DHO_2025.golden.xml"));
    EXPECT_EQ(folder.readOutput("Doh-Obr_2025.xml"),
              readTestData("income", "Doh-Obr_2025.golden.xml"));
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "Forms:\n"
                         "  Capital gains (Doh-KDVP): no data, no sale in 2025 needs a Doh-KDVP "
                         "form\n"
                         "  Dividends (Doh-Div): generated, 4 rows, written to Doh-Div_2025.xml\n"
                         "  Bank-deposit interest (Doh-DHO): generated, 1 row, written to "
                         "Doh-DHO_2025.xml\n"
                         "  Other interest (Doh-Obr): generated, 2 rows, written to "
                         "Doh-Obr_2025.xml\n"));
}

TEST(CliReportIntegrationTest, ADividendWithoutAnEcbRateBlocksOnlyDohDiv) {
    // 2026 has no built-in rates and no file is given. The share is bought and sold in EUR, so
    // Doh-KDVP does not need a rate; the dividend of USD 10.00 does.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2026-01-10T09:00:00Z,2026-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2026-03-10T09:00:00Z,2026-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2026-03-02T09:00:00Z,2026-03-02,DEFAULT,CASH,DIVIDEND,STOCK,Synthetic Dollar Share,XX0000000002,,,8.00,,,EUR,10.00,USD,0.800000,,synthetic-dividend-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2026",
                             "--taxpayer",
                             taxpayer,
                             "--no-input",
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // Doh-KDVP is written, Doh-Div is blocked: exit 1.
    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2026.xml"));
    EXPECT_FALSE(folder.hasOutput("Doh-Div_2026.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "  Capital gains (Doh-KDVP): generated, written to Doh-KDVP_2026.xml\n"
                         "  Dividends (Doh-Div): blocked, no XML was written (see the errors "
                         "below)\n"
                         "  Bank-deposit interest (Doh-DHO): no data, no bank-deposit interest to "
                         "report in 2026\n"
                         "  Other interest (Doh-Obr): no data, no cash interest or bond coupon to "
                         "report in 2026\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Doh-Div errors: 1\n"
                         "  diagnostic-0001 missing_exchange_rate, XX0000000002 Synthetic Dollar "
                         "Share, 2026-03-02, history.csv row 4\n"
                         "    There is no official exchange rate for USD on 2026-03-02, and the "
                         "ECB rate file for 2026 is not loaded."));
    // The income error names its own year, so the summary says which file to load.
    EXPECT_TRUE(contains(result.mOut, "  ECB rate files to load: 2026\n"));
}

/// An ECB file of the running year downloaded in November: it ends on 2026-11-10, far from 31
/// December, so it vouches only for the days up to its last day.
constexpr std::string_view kEcbUsd2026UntilNovember =
    R"(KEY,FREQ,CURRENCY,CURRENCY_DENOM,EXR_TYPE,EXR_SUFFIX,TIME_PERIOD,OBS_VALUE,OBS_STATUS
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2026-01-02,1.25,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2026-03-02,1.25,A
EXR.D.USD.EUR.SP00.A,D,USD,EUR,SP00,A,2026-11-10,1.25,A
)";

TEST(CliReportIntegrationTest, APartial2026EcbFileConvertsADividendBeforeItsLastDay) {
    // USD 10.00 on 2026-03-02 at USD 1.25 per EUR is EUR 8.00 (10.00 / 1.25).
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto rates = folder.writeText("rates.csv", kEcbUsd2026UntilNovember);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2026-03-02T09:00:00Z,2026-03-02,DEFAULT,CASH,DIVIDEND,STOCK,Synthetic Dollar Share,XX0000000002,,,8.00,,,EUR,10.00,USD,0.800000,,synthetic-dividend-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2026",
                             "--taxpayer",
                             taxpayer,
                             "--no-input",
                             "--out",
                             folder.outputDirectory(),
                             "--ecb-rates",
                             rates,
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(folder.readOutput("Doh-Div_2026.xml"), "<Value>8.00</Value>"));
    EXPECT_FALSE(contains(result.mOut, "missing_exchange_rate"));
    EXPECT_FALSE(contains(result.mOut, "official_rate_file_incomplete"));
    EXPECT_FALSE(contains(result.mOut, "ECB rate files to"));
}

TEST(CliReportIntegrationTest, APartial2026EcbFileBlocksADividendAfterItsLastDay) {
    // The file ends on 2026-11-10, so it cannot tell whether 2026-11-12 had a rate.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto rates = folder.writeText("rates.csv", kEcbUsd2026UntilNovember);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2026-11-12T09:00:00Z,2026-11-12,DEFAULT,CASH,DIVIDEND,STOCK,Synthetic Dollar Share,XX0000000002,,,8.00,,,EUR,10.00,USD,0.800000,,synthetic-dividend-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2026",
                             "--taxpayer",
                             taxpayer,
                             "--no-input",
                             "--out",
                             folder.outputDirectory(),
                             "--ecb-rates",
                             rates,
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-Div_2026.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "  Dividends (Doh-Div): blocked, no XML was written (see the errors "
                         "below)\n"));
    EXPECT_TRUE(contains(result.mOut, "Doh-Div errors: 1\n"));
    EXPECT_TRUE(contains(result.mOut, "missing_exchange_rate"));
    EXPECT_TRUE(contains(result.mOut, "2026-11-12"));
    EXPECT_TRUE(contains(result.mOut, "2026-11-10"));
    EXPECT_TRUE(contains(result.mOut, "  ECB rate files to replace (they end too early): 2026\n"));
}

TEST(CliReportIntegrationTest, DepositInterestAnsweredAtMostTheAllowanceWritesNoDohDho) {
    // Trade Republic is a bank from 6 December 2023, so this EUR 1.00 is deposit interest. The
    // user answers no: all banks together are at most EUR 1,000, so there is nothing to file.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-04-01T10:00:00Z,2025-04-01,DEFAULT,CASH,INTEREST_PAYMENT,,,,,,1.00,,,EUR,,,,Synthetic bank interest,synthetic-interest-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "no\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_FALSE(folder.hasOutput("Doh-DHO_2025.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "  Bank-deposit interest (Doh-DHO): no data, not needed, your deposit "
                         "interest of all banks is at most EUR 1,000\n"));
}

TEST(CliReportIntegrationTest, WithoutInputDohDhoIsStillWrittenAndTheQuestionStaysListed) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2025-04-01T10:00:00Z,2025-04-01,DEFAULT,CASH,INTEREST_PAYMENT,,,,,,1.00,,,EUR,,,,Synthetic bank interest,synthetic-interest-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--no-input",
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // The imported interest is EUR 1.00 and the allowance question is open: Doh-DHO is made from
    // the imported interest, with the reminder to add the other banks, and nothing is blocked.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_TRUE(
        contains(folder.readOutput("Doh-DHO_2025.xml"), "<InterestEarned>1.00</InterestEarned>"));
    EXPECT_TRUE(contains(result.mOut,
                         "  Bank-deposit interest (Doh-DHO): generated, 1 row, written to "
                         "Doh-DHO_2025.xml\n"));
    EXPECT_TRUE(contains(result.mOut, "Doh-DHO warnings: 1\n"));
    EXPECT_TRUE(contains(result.mOut, "deposit_interest_add_other_banks"));
    EXPECT_TRUE(contains(result.mOut,
                         "Open questions: 1\n"
                         "  request-0001 deposit_interest_total_required, bank-deposit "
                         "interest\n"));
}

TEST(CliReportIntegrationTest, ADividendWithAnUnknownPayerIsWrittenWithAWarning) {
    // The ISIN is not in the reference files: the row has no payer facts and a warning tells the
    // user to complete them in eDavki.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-06-20T09:00:00Z,2025-06-20,DEFAULT,CASH,DIVIDEND,STOCK,Synthetic Fund,XX0000000009,,,5.00,,,EUR,,,,,synthetic-dividend-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "  Dividends (Doh-Div): generated, 1 row, written to Doh-Div_2025.xml\n"));
    EXPECT_TRUE(contains(folder.readOutput("Doh-Div_2025.xml"), "<Value>5.00</Value>"));
    EXPECT_TRUE(contains(result.mOut,
                         "Doh-Div warnings: 1\n"
                         "  diagnostic-0001 dividend_payer_not_found, XX0000000009 Synthetic Fund, "
                         "2025-06-20, history.csv row 2\n"));
}

TEST(CliReportIntegrationTest, AnExcludedCouponIsinLeavesDohObrWrittenFromTheOtherBond) {
    // Bond A pays USD 20.00 on 2025-06-10, and the ECB file has no rate within 4 days of that
    // day, so the coupon fails. Bond B pays EUR 10.00. The user leaves bond A out.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto rates = folder.writeText("rates.csv", kEcbUsd2025);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-06-10T10:00:00Z,2025-06-10,DEFAULT,CASH,INTEREST_PAYMENT,BOND,Synthetic Bond A,XS0000000001,,,16.00,,,EUR,20.00,USD,0.800000,Interest payment,synthetic-coupon-1,,,,)",
            R"(2025-03-10T10:00:00Z,2025-03-10,DEFAULT,CASH,INTEREST_PAYMENT,BOND,Synthetic Bond B,XS0000000002,,,10.00,,,EUR,,,,Interest payment,synthetic-coupon-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--ecb-rates",
                             rates,
                             "--trade-republic",
                             history},
                            "exclude\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "  Other interest (Doh-Obr): generated without 1 excluded investment, 1 "
                         "row, written to Doh-Obr_2025.xml\n"));
    EXPECT_TRUE(contains(result.mOut,
                         "Excluded investments (not in Doh-Obr): 1\n"
                         "  XS0000000001 Synthetic Bond A: missing_exchange_rate\n"));

    const auto xml = folder.readOutput("Doh-Obr_2025.xml");

    EXPECT_TRUE(contains(xml, "<Value>10.00</Value>"));
    EXPECT_FALSE(contains(xml, "16.00"));
}

TEST(CliReportIntegrationTest, AnExcludedBrokerLeavesDohObrWrittenFromTheCoupons) {
    // The Trade Republic interest of 2023-02-01 is before 6 December 2023, so it is cash interest
    // of Doh-Obr, in a currency (HRK) that the euro replaced on 2023-01-01: no rate exists. The
    // user leaves the broker's cash interest out; the EUR coupon stays.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2023-02-01T10:00:00Z,2023-02-01,DEFAULT,CASH,INTEREST_PAYMENT,,,,,,1.33,,,EUR,10.00,HRK,0.133000,Synthetic broker interest,synthetic-interest-1,,,,)",
            R"(2023-03-10T10:00:00Z,2023-03-10,DEFAULT,CASH,INTEREST_PAYMENT,BOND,Synthetic Bond B,XS0000000002,,,10.00,,,EUR,,,,Interest payment,synthetic-coupon-2,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2023",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "exclude\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut,
                         "  Other interest (Doh-Obr): generated without 1 excluded broker, 1 row, "
                         "written to Doh-Obr_2023.xml\n"));
    EXPECT_TRUE(contains(result.mOut, "Excluded brokers (not in Doh-Obr): Trade Republic\n"));
    EXPECT_TRUE(
        contains(result.mOut,
                 "    Resolved by your answer: the cash interest of this broker is left out "
                 "of the XML.\n"));
    EXPECT_FALSE(contains(result.mOut, "the investment is left out of the XML"));
    EXPECT_TRUE(contains(folder.readOutput("Doh-Obr_2023.xml"), "<Value>10.00</Value>"));
}

TEST(CliReportIntegrationTest, ExcludingTheOnlyBrokerLeavesDohObrWithNoData) {
    // The only Doh-Obr payment is the HRK cash interest of 2023-02-01 that has no rate (HRK was
    // replaced by the euro on 2023-01-01). Leaving the broker out leaves nothing to report.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2023-02-01T10:00:00Z,2023-02-01,DEFAULT,CASH,INTEREST_PAYMENT,,,,,,1.33,,,EUR,10.00,HRK,0.133000,Synthetic broker interest,synthetic-interest-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2023",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history},
                            "exclude\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_FALSE(folder.hasOutput("Doh-Obr_2023.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "  Other interest (Doh-Obr): no data, nothing is left to report after "
                         "the excluded brokers\n"));
}

TEST(CliReportIntegrationTest, IncompleteHistoryBlocksDohKdvpAndKeepsTheDividendOfTheSameIsin) {
    // 2 units are sold and 1 was bought, so Doh-KDVP is blocked. The EUR 10.00 dividend of the
    // same ISIN is not affected.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,1,10,-10,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-2,30,60,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2025-04-01T09:00:00Z,2025-04-01,DEFAULT,CASH,DIVIDEND,STOCK,Synthetic Share,XX0000000001,,,10.00,,,EUR,,,,,synthetic-dividend-1,,,,)",
        });

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--no-input",
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_TRUE(contains(folder.readOutput("Doh-Div_2025.xml"), "<Value>10.00</Value>"));
    EXPECT_TRUE(contains(result.mOut,
                         "  Capital gains (Doh-KDVP): blocked, no XML was written (see the errors "
                         "below)\n"
                         "  Dividends (Doh-Div): generated, 1 row, written to Doh-Div_2025.xml\n"));
}

TEST(CliReportIntegrationTest, ABlockedDohDivKeepsTheOldFileAndSaysSo) {
    // The dividend amount is "ten", not a number: the row is rejected and Doh-Div is blocked.
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-01-10T09:00:00Z,2025-01-10,DEFAULT,TRADING,BUY,STOCK,Synthetic Share,XX0000000001,10,10,-100,,,EUR,,,,,synthetic-buy-1,,,,)",
            R"(2025-03-10T09:00:00Z,2025-03-10,DEFAULT,TRADING,SELL,STOCK,Synthetic Share,XX0000000001,-10,30,300,,,EUR,,,,,synthetic-sell-1,,,,)",
            R"(2025-04-01T09:00:00Z,2025-04-01,DEFAULT,CASH,DIVIDEND,STOCK,Synthetic Share,XX0000000001,,,ten,,,EUR,,,,,synthetic-dividend-1,,,,)",
        });
    std::filesystem::create_directory(folder.outputDirectory());
    (void)folder.writeText("out/Doh-Div_2025.xml", "old");

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_EQ(folder.readOutput("Doh-Div_2025.xml"), "old");
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2025.xml"));
    EXPECT_TRUE(contains(result.mOut,
                         "  Dividends (Doh-Div): blocked, no XML was written (see the errors "
                         "below)\n"
                         "    Doh-Div_2025.xml in the output folder is from an earlier run, not "
                         "from this run.\n"));
}

TEST(CliReportIntegrationTest, AGeneratedDohDivReplacesTheOldFile) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const auto history = folder.writeCsv(
        "history.csv",
        {
            R"(2025-04-01T09:00:00Z,2025-04-01,DEFAULT,CASH,DIVIDEND,STOCK,Synthetic Share,XX0000000001,,,10.00,,,EUR,,,,,synthetic-dividend-1,,,,)",
        });
    std::filesystem::create_directory(folder.outputDirectory());
    (void)folder.writeText("out/Doh-Div_2025.xml", "old");

    const auto result = run({"report",
                             "--year",
                             "2025",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--trade-republic",
                             history});

    // The new file replaces the old one, and no temporary file is left.
    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(folder.readOutput("Doh-Div_2025.xml"), "<Value>10.00</Value>"));
    EXPECT_FALSE(contains(result.mOut, "from an earlier run"));
    EXPECT_EQ(folder.fileNames("out"),
              (std::vector<std::string>{"Doh-Div_2025.xml", "summary_2025.txt"}));
}

// Interactive Brokers files (Flex Query XML), all synthetic.

TEST(CliReportIntegrationTest, TheCliReadsAnIbkrFileWithoutAnyTradeRepublicFile) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    // A buy of 10 at EUR 10.00 with a commission of EUR 1.00 and a sale of 10 at EUR 12.00 in
    // 2024. The commission is informational and never changes a FURS value.
    const auto flexQuery =
        folder.writeText("flex.xml",
                         R"xml(<FlexQueryResponse queryName="synthetic" type="AF">
  <FlexStatements count="1">
    <FlexStatement accountId="U0000000">
      <AccountInformation accountId="U0000000" ibEntity="IB-IE"/>
      <Trades>
        <Trade transactionID="synthetic-1" levelOfDetail="EXECUTION" transactionType="ExchTrade" assetCategory="STK" subCategory="COMMON" description="Synthetic Share" isin="XX0000000001" currency="EUR" tradeDate="20240110" dateTime="20240110;040000" buySell="BUY" quantity="10" tradePrice="10" proceeds="-100" ibCommission="-1" ibCommissionCurrency="EUR" taxes="0" notes="" multiplier="1"/>
        <Trade transactionID="synthetic-2" levelOfDetail="EXECUTION" transactionType="ExchTrade" assetCategory="STK" subCategory="COMMON" description="Synthetic Share" isin="XX0000000001" currency="EUR" tradeDate="20240310" dateTime="20240310;040000" buySell="SELL" quantity="-10" tradePrice="12" proceeds="120" ibCommission="0" ibCommissionCurrency="EUR" taxes="0" notes="" multiplier="1"/>
      </Trades>
    </FlexStatement>
  </FlexStatements>
</FlexQueryResponse>
)xml");

    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--ibkr",
                             flexQuery});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(result.mErr.empty());
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));

    const std::string xml = folder.readOutput("Doh-KDVP_2024.xml");

    // One purchase row (10 at 10.0000) and one sale row (10 at 12.0000): the gain is
    // 10 x 12 - 10 x 10 = EUR 20.00.
    EXPECT_TRUE(contains(xml, "<ISIN>XX0000000001</ISIN>"));
    EXPECT_TRUE(contains(xml, "<F4>10.0000</F4>"));
    EXPECT_TRUE(contains(xml, "<F9>12.0000</F9>"));
    EXPECT_TRUE(contains(xml, "<F10>true</F10>"));
}

TEST(CliReportIntegrationTest, ATakeoverForCashInAnIbkrFileIsReportedAsASale) {
    const TemporaryCliFolder folder;
    const std::string taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    // 10 units bought at EUR 10.00 on 2024-01-10 and taken over for EUR 120 on 2024-03-10: a sale
    // of 10 units at EUR 12.00, gain EUR 20.00.
    const std::string flexQuery =
        folder.writeText("flex.xml",
                         R"xml(<FlexQueryResponse queryName="synthetic" type="AF">
  <FlexStatements count="1">
    <FlexStatement accountId="U0000000">
      <AccountInformation accountId="U0000000" ibEntity="IB-IE"/>
      <Trades>
        <Trade transactionID="synthetic-1" levelOfDetail="EXECUTION" transactionType="ExchTrade" assetCategory="STK" subCategory="COMMON" description="Synthetic Share" isin="XX0000000001" currency="EUR" tradeDate="20240110" dateTime="20240110;040000" buySell="BUY" quantity="10" tradePrice="10" proceeds="-100" ibCommission="0" ibCommissionCurrency="EUR" taxes="0" notes="" multiplier="1"/>
      </Trades>
      <CorporateActions>
        <CorporateAction transactionID="synthetic-2" actionID="M1" type="TC" assetCategory="STK" description="Synthetic Share" isin="XX0000000001" currency="EUR" dateTime="20240310;202500" quantity="-10" proceeds="120" value="120"/>
      </CorporateActions>
    </FlexStatement>
  </FlexStatements>
</FlexQueryResponse>
)xml");

    const CliRun result = run({"report",
                               "--year",
                               "2024",
                               "--taxpayer",
                               taxpayer,
                               "--out",
                               folder.outputDirectory(),
                               "--ibkr",
                               flexQuery});

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));

    const std::string xml = folder.readOutput("Doh-KDVP_2024.xml");

    EXPECT_TRUE(contains(xml, "<ISIN>XX0000000001</ISIN>"));
    EXPECT_TRUE(contains(xml, "<F4>10.0000</F4>"));
    EXPECT_TRUE(contains(xml, "<F9>12.0000</F9>")); // EUR 120 / 10 units
    EXPECT_TRUE(contains(xml, "<F10>true</F10>"));
    // The warning names the date of the broker's row.
    EXPECT_TRUE(contains(result.mOut, "2024-03-10"));
}

TEST(CliReportIntegrationTest, AnIsinChangeIsAskedInTheTerminalAndCarriesTheLots) {
    const TemporaryCliFolder folder;
    const std::string taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    // 20 units of XX0000000134 bought at EUR 15.00 on 2023-03-01, the ISIN changes to
    // XX0000000135 on 2024-03-04, and the 20 units are sold at EUR 18.00 on 2025-03-03.
    const std::string flexQuery =
        folder.writeText("flex.xml",
                         R"xml(<FlexQueryResponse queryName="synthetic" type="AF">
  <FlexStatements count="1">
    <FlexStatement accountId="U0000000">
      <AccountInformation accountId="U0000000" ibEntity="IB-IE"/>
      <Trades>
        <Trade transactionID="synthetic-1" levelOfDetail="EXECUTION" transactionType="ExchTrade" assetCategory="STK" subCategory="COMMON" description="Old Synthetic Share" isin="XX0000000134" currency="EUR" tradeDate="20230301" dateTime="20230301;040000" buySell="BUY" quantity="20" tradePrice="15" proceeds="-300" ibCommission="0" ibCommissionCurrency="EUR" taxes="0" notes="" multiplier="1"/>
        <Trade transactionID="synthetic-2" levelOfDetail="EXECUTION" transactionType="ExchTrade" assetCategory="STK" subCategory="COMMON" description="New Synthetic Share" isin="XX0000000135" currency="EUR" tradeDate="20250303" dateTime="20250303;040000" buySell="SELL" quantity="-20" tradePrice="18" proceeds="360" ibCommission="0" ibCommissionCurrency="EUR" taxes="0" notes="" multiplier="1"/>
      </Trades>
      <CorporateActions>
        <CorporateAction transactionID="synthetic-3" actionID="C1" type="IC" assetCategory="STK" description="Old Synthetic Share" isin="XX0000000134" currency="EUR" dateTime="20240304;202500" quantity="-20" proceeds="0" value="0"/>
        <CorporateAction transactionID="synthetic-4" actionID="C1" type="IC" assetCategory="STK" description="New Synthetic Share" isin="XX0000000135" currency="EUR" dateTime="20240304;202500" quantity="20" proceeds="0" value="0"/>
      </CorporateActions>
    </FlexStatement>
  </FlexStatements>
</FlexQueryResponse>
)xml");
    const std::vector<std::string> arguments{"report",
                                             "--year",
                                             "2025",
                                             "--taxpayer",
                                             taxpayer,
                                             "--out",
                                             folder.outputDirectory(),
                                             "--ibkr",
                                             flexQuery};

    // yes (same company), 1 : 1, and an empty line for the date of the rows (2024-03-04).
    const CliRun result = run(arguments, "yes\n1 : 1\n\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut, "changed to XX0000000135"));
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2025.xml"));

    const std::string xml = folder.readOutput("Doh-KDVP_2025.xml");

    EXPECT_TRUE(contains(xml, "<ISIN>XX0000000135</ISIN>"));
    EXPECT_TRUE(contains(xml, "<F4>15.0000</F4>"));
    EXPECT_TRUE(contains(xml, "<F9>18.0000</F9>"));
    EXPECT_FALSE(contains(xml, "XX0000000134"));
}

TEST(CliReportIntegrationTest, AnIsinChangeWithoutInputStaysOpenAndBlocks) {
    const TemporaryCliFolder folder;
    const std::string taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const std::string flexQuery =
        folder.writeText("flex.xml",
                         R"xml(<FlexQueryResponse queryName="synthetic" type="AF">
  <FlexStatements count="1">
    <FlexStatement accountId="U0000000">
      <AccountInformation accountId="U0000000" ibEntity="IB-IE"/>
      <Trades>
        <Trade transactionID="synthetic-1" levelOfDetail="EXECUTION" transactionType="ExchTrade" assetCategory="STK" subCategory="COMMON" description="Old Synthetic Share" isin="XX0000000134" currency="EUR" tradeDate="20230301" dateTime="20230301;040000" buySell="BUY" quantity="20" tradePrice="15" proceeds="-300" ibCommission="0" ibCommissionCurrency="EUR" taxes="0" notes="" multiplier="1"/>
        <Trade transactionID="synthetic-2" levelOfDetail="EXECUTION" transactionType="ExchTrade" assetCategory="STK" subCategory="COMMON" description="New Synthetic Share" isin="XX0000000135" currency="EUR" tradeDate="20250303" dateTime="20250303;040000" buySell="SELL" quantity="-20" tradePrice="18" proceeds="360" ibCommission="0" ibCommissionCurrency="EUR" taxes="0" notes="" multiplier="1"/>
      </Trades>
      <CorporateActions>
        <CorporateAction transactionID="synthetic-3" actionID="C1" type="IC" assetCategory="STK" description="Old Synthetic Share" isin="XX0000000134" currency="EUR" dateTime="20240304;202500" quantity="-20" proceeds="0" value="0"/>
        <CorporateAction transactionID="synthetic-4" actionID="C1" type="IC" assetCategory="STK" description="New Synthetic Share" isin="XX0000000135" currency="EUR" dateTime="20240304;202500" quantity="20" proceeds="0" value="0"/>
      </CorporateActions>
    </FlexStatement>
  </FlexStatements>
</FlexQueryResponse>
)xml");

    const CliRun result = run({"report",
                               "--year",
                               "2025",
                               "--taxpayer",
                               taxpayer,
                               "--out",
                               folder.outputDirectory(),
                               "--no-input",
                               "--ibkr",
                               flexQuery});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_TRUE(contains(result.mOut, "corporate_action_isin_change_required"));
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2025.xml"));
}

TEST(CliReportIntegrationTest, AStockMergerIsAskedInTheTerminalAndSellsTheOldShares) {
    const TemporaryCliFolder folder;
    const std::string taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    // 10 units of XX0000000136 bought at EUR 40.00 on 2023-03-01 become 4 units of XX0000000137 on
    // 2024-06-03; the rows give the market value EUR 520. XX0000000137 was held before (1 unit), so
    // its class is known.
    const std::string flexQuery =
        folder.writeText("flex.xml",
                         R"xml(<FlexQueryResponse queryName="synthetic" type="AF">
  <FlexStatements count="1">
    <FlexStatement accountId="U0000000">
      <AccountInformation accountId="U0000000" ibEntity="IB-IE"/>
      <Trades>
        <Trade transactionID="synthetic-1" levelOfDetail="EXECUTION" transactionType="ExchTrade" assetCategory="STK" subCategory="COMMON" description="Synthetic Merged Share" isin="XX0000000136" currency="EUR" tradeDate="20230301" dateTime="20230301;040000" buySell="BUY" quantity="10" tradePrice="40" proceeds="-400" ibCommission="0" ibCommissionCurrency="EUR" taxes="0" notes="" multiplier="1"/>
        <Trade transactionID="synthetic-2" levelOfDetail="EXECUTION" transactionType="ExchTrade" assetCategory="STK" subCategory="COMMON" description="Synthetic Acquirer" isin="XX0000000137" currency="EUR" tradeDate="20230502" dateTime="20230502;040000" buySell="BUY" quantity="1" tradePrice="100" proceeds="-100" ibCommission="0" ibCommissionCurrency="EUR" taxes="0" notes="" multiplier="1"/>
      </Trades>
      <CorporateActions>
        <CorporateAction transactionID="synthetic-3" actionID="M1" type="TC" assetCategory="STK" description="Synthetic Merged Share" isin="XX0000000136" currency="EUR" dateTime="20240603;202500" quantity="-10" proceeds="0" value="0"/>
        <CorporateAction transactionID="synthetic-4" actionID="M1" type="TC" assetCategory="STK" description="Synthetic Acquirer" isin="XX0000000137" currency="EUR" dateTime="20240603;202500" quantity="4" proceeds="0" value="520"/>
      </CorporateActions>
    </FlexStatement>
  </FlexStatements>
</FlexQueryResponse>
)xml");
    const std::vector<std::string> arguments{"report",
                                             "--year",
                                             "2024",
                                             "--taxpayer",
                                             taxpayer,
                                             "--out",
                                             folder.outputDirectory(),
                                             "--ibkr",
                                             flexQuery};

    // taxable, an empty line for the value of the rows (EUR 520) and an empty line for the date.
    const CliRun result = run(arguments, "taxable\n\n\n");

    EXPECT_EQ(result.mExitCode, kExitSuccess);
    EXPECT_TRUE(contains(result.mOut, "exchanged for shares of Synthetic Acquirer"));
    EXPECT_TRUE(folder.hasOutput("Doh-KDVP_2024.xml"));

    const std::string xml = folder.readOutput("Doh-KDVP_2024.xml");

    EXPECT_TRUE(contains(xml, "<ISIN>XX0000000136</ISIN>"));
    EXPECT_TRUE(contains(xml, "<F4>40.0000</F4>"));
    EXPECT_TRUE(contains(xml, "<F9>52.0000</F9>")); // EUR 520 / 10 units
    EXPECT_FALSE(contains(xml, "XX0000000137"));
}

TEST(CliReportIntegrationTest, AStockMergerWithoutInputStaysOpenAndBlocks) {
    const TemporaryCliFolder folder;
    const std::string taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    const std::string flexQuery =
        folder.writeText("flex.xml",
                         R"xml(<FlexQueryResponse queryName="synthetic" type="AF">
  <FlexStatements count="1">
    <FlexStatement accountId="U0000000">
      <AccountInformation accountId="U0000000" ibEntity="IB-IE"/>
      <Trades>
        <Trade transactionID="synthetic-1" levelOfDetail="EXECUTION" transactionType="ExchTrade" assetCategory="STK" subCategory="COMMON" description="Synthetic Merged Share" isin="XX0000000136" currency="EUR" tradeDate="20230301" dateTime="20230301;040000" buySell="BUY" quantity="10" tradePrice="40" proceeds="-400" ibCommission="0" ibCommissionCurrency="EUR" taxes="0" notes="" multiplier="1"/>
        <Trade transactionID="synthetic-2" levelOfDetail="EXECUTION" transactionType="ExchTrade" assetCategory="STK" subCategory="COMMON" description="Synthetic Acquirer" isin="XX0000000137" currency="EUR" tradeDate="20230502" dateTime="20230502;040000" buySell="BUY" quantity="1" tradePrice="100" proceeds="-100" ibCommission="0" ibCommissionCurrency="EUR" taxes="0" notes="" multiplier="1"/>
      </Trades>
      <CorporateActions>
        <CorporateAction transactionID="synthetic-3" actionID="M1" type="TC" assetCategory="STK" description="Synthetic Merged Share" isin="XX0000000136" currency="EUR" dateTime="20240603;202500" quantity="-10" proceeds="0" value="0"/>
        <CorporateAction transactionID="synthetic-4" actionID="M1" type="TC" assetCategory="STK" description="Synthetic Acquirer" isin="XX0000000137" currency="EUR" dateTime="20240603;202500" quantity="4" proceeds="0" value="520"/>
      </CorporateActions>
    </FlexStatement>
  </FlexStatements>
</FlexQueryResponse>
)xml");

    const CliRun result = run({"report",
                               "--year",
                               "2024",
                               "--taxpayer",
                               taxpayer,
                               "--out",
                               folder.outputDirectory(),
                               "--no-input",
                               "--ibkr",
                               flexQuery});

    EXPECT_EQ(result.mExitCode, kExitBlocked);
    EXPECT_TRUE(contains(result.mOut, "corporate_action_stock_merger_required"));
    EXPECT_FALSE(folder.hasOutput("Doh-KDVP_2024.xml"));
}

TEST(CliReportIntegrationTest, TheCliPutsTheTradeRepublicFilesBeforeTheIbkrFiles) {
    const TemporaryCliFolder folder;
    const auto taxpayer = folder.writeText("taxpayer.json", kTaxpayer);
    // A sale that was never bought in each file: XX0000000003 on Trade Republic, XX0000000002 on
    // Interactive Brokers. The ISIN order is the reverse of the source order.
    const auto history = folder.writeCsv(
        "a.csv",
        {
            R"(2024-04-02T09:00:00Z,2024-04-02,DEFAULT,TRADING,SELL,STOCK,Other Share,XX0000000003,-5,10,50,,,EUR,,,,,synthetic-sale-3,,,,)",
        });
    const auto flexQuery =
        folder.writeText("b.xml",
                         R"xml(<FlexQueryResponse queryName="synthetic" type="AF">
  <FlexStatements count="1">
    <FlexStatement accountId="U0000000">
      <AccountInformation accountId="U0000000" ibEntity="IB-IE"/>
      <Trades>
        <Trade transactionID="synthetic-ib-sale" levelOfDetail="EXECUTION" transactionType="ExchTrade" assetCategory="STK" subCategory="COMMON" description="Third Share" isin="XX0000000002" currency="EUR" tradeDate="20240402" dateTime="20240402;040000" buySell="SELL" quantity="-5" tradePrice="10" proceeds="50" ibCommission="0" ibCommissionCurrency="EUR" taxes="0" notes="" multiplier="1"/>
      </Trades>
    </FlexStatement>
  </FlexStatements>
</FlexQueryResponse>
)xml");

    // The Interactive Brokers option is first on the command line, but its file is source 2.
    const auto result = run({"report",
                             "--year",
                             "2024",
                             "--taxpayer",
                             taxpayer,
                             "--out",
                             folder.outputDirectory(),
                             "--support-report",
                             "--no-input",
                             "--ibkr",
                             flexQuery,
                             "--trade-republic",
                             history});

    EXPECT_EQ(result.mExitCode, kExitBlocked);

    const std::string report = folder.readOutput("support_2024.json");

    // A diagnostic lists its "isin" before its "sources", so the first "source" after an ISIN of
    // the diagnostics list is the source of that ISIN's sale.
    const auto diagnostics = report.find("\"diagnostics\"");

    ASSERT_NE(diagnostics, std::string::npos);

    const auto trSale = report.find("\"isin\": \"XX0000000003\"", diagnostics);
    const auto ibkrSale = report.find("\"isin\": \"XX0000000002\"", diagnostics);

    ASSERT_NE(trSale, std::string::npos);
    ASSERT_NE(ibkrSale, std::string::npos);

    // The Trade Republic sale is source 1 and the Interactive Brokers sale is source 2,
    // although --ibkr came first on the command line.
    EXPECT_EQ(report.compare(report.find("\"source\": ", trSale), 11, "\"source\": 1"), 0);
    EXPECT_EQ(report.compare(report.find("\"source\": ", ibkrSale), 11, "\"source\": 2"), 0);
    EXPECT_FALSE(contains(report, "a.csv"));
    EXPECT_FALSE(contains(report, "b.xml"));
}

} // namespace
