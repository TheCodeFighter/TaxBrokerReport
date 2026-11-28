#include "taxbroker/input_file.hpp"

#include "../support/large_allocation_hook.hpp"
#include "../support/windows_junction.hpp"

#include "taxbroker/environment.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <variant>

namespace {

using namespace taxbroker;

/// A path under the system temp directory that no other test of this run uses.
std::filesystem::path uniquePath(const std::string& aName) {
    static std::atomic<unsigned> counter{0};

    // The name is UTF-8 text, so a test can use a letter such as c with a caron on every platform.
    return std::filesystem::temp_directory_path() /
           pathFromUtf8(
               "taxbroker_input_file_" +
               std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "_" +
               std::to_string(counter++) + "_" + aName);
}

void writeFile(const std::filesystem::path& aPath, const std::string& aContent) {
    std::ofstream output{aPath, std::ios::binary | std::ios::trunc};

    output << aContent;
}

void removeFile(const std::filesystem::path& aPath) {
    std::error_code ignored;

    std::filesystem::remove_all(aPath, ignored);
}

TEST(InputFileTest, ReadsTheBytesAndTheFileNameOfAFile) {
    const auto path = uniquePath("rates.csv");

    writeFile(path, "a,b\n1,2\n");

    const auto read = readInputFile(path);

    removeFile(path);

    ASSERT_TRUE(std::holds_alternative<InputFile>(read));
    EXPECT_EQ(std::get<InputFile>(read).mContent, "a,b\n1,2\n");
    EXPECT_EQ(std::get<InputFile>(read).mName, utf8FromPath(path.filename()));
}

TEST(InputFileTest, ReadsAnEmptyFileAsEmptyContent) {
    const auto path = uniquePath("empty.csv");

    writeFile(path, "");

    const auto read = readInputFile(path);

    removeFile(path);

    ASSERT_TRUE(std::holds_alternative<InputFile>(read));
    EXPECT_TRUE(std::get<InputFile>(read).mContent.empty());
}

TEST(InputFileTest, AMissingFileIsUnreadable) {
    const auto read = readInputFile(uniquePath("missing.csv"));

    ASSERT_TRUE(std::holds_alternative<InputFileFault>(read));
    EXPECT_EQ(std::get<InputFileFault>(read), InputFileFault::Unreadable);
}

TEST(InputFileTest, AFolderIsUnreadable) {
    const auto path = uniquePath("folder.csv");

    std::filesystem::create_directories(path);

    const auto read = readInputFile(path);

    removeFile(path);

    ASSERT_TRUE(std::holds_alternative<InputFileFault>(read));
    EXPECT_EQ(std::get<InputFileFault>(read), InputFileFault::Unreadable);
}

TEST(InputFileTest, AFileWithANonAsciiNameIsReadAndNamedInUtf8) {
    // "davčni.csv": the letter č is the two bytes C4 8D.
    const auto folder = uniquePath("utf8_name");
    std::filesystem::create_directories(folder);
    const auto path = folder / pathFromUtf8("dav\xC4\x8Dni.csv");

    writeFile(path, "a\n");

    const auto read = readInputFile(path);

    removeFile(folder);

    ASSERT_TRUE(std::holds_alternative<InputFile>(read));
    EXPECT_EQ(std::get<InputFile>(read).mContent, "a\n");
    EXPECT_EQ(std::get<InputFile>(read).mName, "dav\xC4\x8Dni.csv");
}

TEST(InputFileTest, AFullWidthQuoteInTheNameComesBackByteForByte) {
    // U+FF02 (EF BC 82) in the middle of the name. The ANSI code page maps it to a plain quote
    // ("best fit"), which Windows does not allow in a file name.
    const auto folder = uniquePath("utf8_quote");
    std::filesystem::create_directories(folder);
    const auto path = folder / pathFromUtf8("a\xEF\xBC\x82"
                                            "b.csv");

    writeFile(path, "a\n");

    const auto read = readInputFile(path);

    removeFile(folder);

    ASSERT_TRUE(std::holds_alternative<InputFile>(read));
    EXPECT_EQ(std::get<InputFile>(read).mName,
              "a\xEF\xBC\x82"
              "b.csv");
}

TEST(InputFileTest, ALinkToARegularFileIsReadUnderTheNameOfTheLink) {
    const auto target = uniquePath("target.csv");
    const auto link = uniquePath("link.csv");

    writeFile(target, "x,y\n");

    std::error_code error;
    std::filesystem::create_symlink(target, link, error);

    if (error)
    {
        removeFile(target);
        GTEST_SKIP() << "the runner may not make symbolic links (needs the right to make links)";
    }

    const auto read = readInputFile(link);

    removeFile(link);
    removeFile(target);

    // A user who links an export expects it to work; only the private files refuse links.
    ASSERT_TRUE(std::holds_alternative<InputFile>(read));
    EXPECT_EQ(std::get<InputFile>(read).mContent, "x,y\n");
    EXPECT_EQ(std::get<InputFile>(read).mName, utf8FromPath(link.filename()));
}

TEST(InputFileTest, ALinkToAFolderIsUnreadable) {
    const auto folder = uniquePath("folder");
    const auto link = uniquePath("folder_link");

    std::filesystem::create_directories(folder);

    std::error_code error;
    std::filesystem::create_directory_symlink(folder, link, error);

    if (error)
    {
        removeFile(folder);
        GTEST_SKIP() << "the runner may not make symbolic links (needs the right to make links)";
    }

    const auto read = readInputFile(link);

    removeFile(link);
    removeFile(folder);

    ASSERT_TRUE(std::holds_alternative<InputFileFault>(read));
    EXPECT_EQ(std::get<InputFileFault>(read), InputFileFault::Unreadable);
}

TEST(InputFileTest, ALinkToAMissingTargetIsUnreadable) {
    const auto missing = uniquePath("missing_target.csv");
    const auto link = uniquePath("dangling_link.csv");

    std::error_code error;
    std::filesystem::create_symlink(missing, link, error);

    if (error)
    {
        GTEST_SKIP() << "the runner may not make symbolic links (needs the right to make links)";
    }

    const auto read = readInputFile(link);

    removeFile(link);

    ASSERT_TRUE(std::holds_alternative<InputFileFault>(read));
    EXPECT_EQ(std::get<InputFileFault>(read), InputFileFault::Unreadable);
}

#if defined(_WIN32)

TEST(InputFileTest, AJunctionToAFolderIsUnreadable) {
    const auto folder = uniquePath("junction_target");
    const auto junction = uniquePath("junction");

    std::filesystem::create_directories(folder);

    // A junction needs no right, so this test is never skipped.
    ASSERT_TRUE(test::makeJunction(junction, folder));

    const auto read = readInputFile(junction);

    // remove deletes the junction itself and not the folder it points to.
    std::filesystem::remove(junction);
    removeFile(folder);

    ASSERT_TRUE(std::holds_alternative<InputFileFault>(read));
    EXPECT_EQ(std::get<InputFileFault>(read), InputFileFault::Unreadable);
}

#endif

TEST(InputFileTest, AnEmptyPathIsUnreadable) {
    const auto read = readInputFile(std::filesystem::path{});

    ASSERT_TRUE(std::holds_alternative<InputFileFault>(read));
    EXPECT_EQ(std::get<InputFileFault>(read), InputFileFault::Unreadable);
}

TEST(InputFileTest, AFileOverTheLimitIsTooLargeAndAFileOfTheLimitIsRead) {
    const auto path = uniquePath("limit.csv");

    writeFile(path, "0123456789");

    const auto atLimit = readInputFile(path, 10);

    ASSERT_TRUE(std::holds_alternative<InputFile>(atLimit));
    EXPECT_EQ(std::get<InputFile>(atLimit).mContent, "0123456789");

    const auto overLimit = readInputFile(path, 9);

    removeFile(path);

    ASSERT_TRUE(std::holds_alternative<InputFileFault>(overLimit));
    EXPECT_EQ(std::get<InputFileFault>(overLimit), InputFileFault::TooLarge);
}

TEST(InputFileTest, TheRealLimitIs100Megabytes) {
    EXPECT_EQ(kMaxInputFileBytes, 104'857'600U);
    EXPECT_EQ(inputFileLimitMegabytes(kMaxInputFileBytes), 100U);
    EXPECT_EQ(inputFileLimitMegabytes(1'000), 0U);
}

TEST(InputFileTest, RunningOutOfMemoryIsAFault) {
    SKIP_IF_ALLOCATION_HOOK_IS_UNAVAILABLE();
    const auto path = uniquePath("memory.csv");

    writeFile(path, std::string(test::kLargeAllocationBytes, 'x'));

    std::variant<InputFile, InputFileFault> read;

    {
        const test::ScopedAllocationFailure failure;

        read = readInputFile(path);
    }

    removeFile(path);

    ASSERT_TRUE(std::holds_alternative<InputFileFault>(read));
    EXPECT_EQ(std::get<InputFileFault>(read), InputFileFault::OutOfMemory);
}

TEST(InputFileTest, AFileCutShortByTheAllocationHookIsUnreadable) {
    SKIP_IF_ALLOCATION_HOOK_IS_UNAVAILABLE();
    const auto path = uniquePath("shrinking.csv");

    writeFile(path, std::string(test::kLargeAllocationBytes, 'x'));

    std::variant<InputFile, InputFileFault> read;

    {
        // The memory for the bytes is taken after the size was taken and before they are read;
        // the file is cut to 4 bytes there.
        const test::ScopedLargeAllocationHook hook{
            [&path] { std::filesystem::resize_file(path, 4); }};

        read = readInputFile(path);
    }

    removeFile(path);

    ASSERT_TRUE(std::holds_alternative<InputFileFault>(read));
    EXPECT_EQ(std::get<InputFileFault>(read), InputFileFault::Unreadable);
}

TEST(InputFileTest, AnUnreadableFaultHasNoSharedMessage) {
    EXPECT_THROW((void)inputFileFaultMessage(InputFileFault::Unreadable, "test", 0),
                 std::logic_error);
    EXPECT_THROW((void)inputFileFaultDiagnostic(InputFileFault::Unreadable, "a.csv", "test", 0),
                 std::logic_error);
}

TEST(InputFileTest, TheMessagesOfTheTwoSharedFaultsHaveTheirKeysAndCodes) {
    const auto tooLarge = inputFileFaultDiagnostic(InputFileFault::TooLarge, "a.csv", "test", 4);
    const auto outOfMemory =
        inputFileFaultDiagnostic(InputFileFault::OutOfMemory, "b.csv", "test", 5);

    EXPECT_EQ(tooLarge.mCode, DiagnosticCode::InputFileTooLarge);
    EXPECT_EQ(tooLarge.mMessageKey, MessageKey::InputFileTooLarge);
    EXPECT_EQ(tooLarge.mSourceFile, "a.csv");
    EXPECT_EQ(tooLarge.mMessageParams, (std::vector<MessageParam>{numberParam("limitMb", 100)}));
    EXPECT_EQ(outOfMemory.mCode, DiagnosticCode::InputFileOutOfMemory);
    EXPECT_EQ(outOfMemory.mMessageKey, MessageKey::InputFileOutOfMemory);
    EXPECT_EQ(outOfMemory.mSourceFile, "b.csv");
    EXPECT_TRUE(outOfMemory.mMessageParams.empty());
}

} // namespace
