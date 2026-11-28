#include "app_window.hpp"

#include "state_folder.hpp"

#include "taxbroker/environment.hpp"
#include "taxbroker/logging.hpp"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <system_error>
#include <utility>

#if defined(_WIN32)
#include <windows.h>

#include <shlwapi.h>

#include <cwchar>
#include <cwctype>
#elif defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace taxbroker {

namespace {

constexpr std::string_view kHexDigits = "0123456789ABCDEF";

/// True for the bytes that stay as they are in the path of a file URL.
bool isUrlSafe(const char aChar) {
    return (aChar >= 'A' && aChar <= 'Z') || (aChar >= 'a' && aChar <= 'z') ||
           (aChar >= '0' && aChar <= '9') || aChar == '-' || aChar == '.' || aChar == '_' ||
           aChar == '~' || aChar == '/';
}

} // namespace

std::string fileUrlFromPath(const std::filesystem::path& aFile) {
    if (!aFile.is_absolute())
    {
        throw std::invalid_argument("the path of a file URL must be absolute");
    }

    std::string text = utf8FromPath(aFile);
    std::string path;
    path.reserve(text.size() + 8);

#if defined(_WIN32)
    std::replace(text.begin(), text.end(), '\\', '/');

    // `C:/x` becomes `/C:/x`; the colon of the drive stays.
    const bool hasDrive = text.size() >= 2 && text[1] == ':';

    if (hasDrive)
    {
        path.push_back('/');
    }
#else
    const bool hasDrive = false;
#endif

    for (std::size_t index = 0; index < text.size(); ++index)
    {
        const char character = text[index];

        if (isUrlSafe(character) || (hasDrive && index == 1))
        {
            path.push_back(character);

            continue;
        }

        const unsigned char byte = static_cast<unsigned char>(character);

        path.push_back('%');
        path.push_back(kHexDigits[byte >> 4]);
        path.push_back(kHexDigits[byte & 0x0F]);
    }

    return "file://" + path;
}

std::vector<std::string> appWindowArguments(const std::string_view aFileUrl,
                                            const std::filesystem::path& aProfile) {
    return {"--app=" + std::string(aFileUrl),
            "--user-data-dir=" + utf8FromPath(aProfile),
            "--no-first-run",
            "--no-default-browser-check"};
}

std::vector<std::string> withDefaultFirst(const std::vector<std::string>& aList,
                                          const std::vector<std::string>& aDefaults) {
    std::vector<std::string> result;
    result.reserve(aList.size());

    // The defaults that are in the list, in the order of the defaults.
    std::copy_if(aDefaults.begin(),
                 aDefaults.end(),
                 std::back_inserter(result),
                 [&aList](const std::string& aName) {
                     return std::find(aList.begin(), aList.end(), aName) != aList.end();
                 });

    // Then the rest of the list, in its order.
    const std::vector<std::string> moved = result;

    std::copy_if(aList.begin(),
                 aList.end(),
                 std::back_inserter(result),
                 [&moved](const std::string& aName) {
                     return std::find(moved.begin(), moved.end(), aName) == moved.end();
                 });

    return result;
}

std::vector<std::string> programNamesForDesktopId(std::string_view aDesktopId) {
    while (!aDesktopId.empty() && (aDesktopId.back() == '\n' || aDesktopId.back() == '\r'))
    {
        aDesktopId.remove_suffix(1);
    }

    if (aDesktopId == "google-chrome.desktop")
    {
        return {"google-chrome-stable", "google-chrome"};
    }

    if (aDesktopId == "microsoft-edge.desktop")
    {
        return {"microsoft-edge-stable", "microsoft-edge"};
    }

    if (aDesktopId == "brave-browser.desktop")
    {
        return {"brave-browser"};
    }

    if (aDesktopId == "chromium.desktop")
    {
        return {"chromium"};
    }

    return {};
}

bool isSnapPath(const std::filesystem::path& aProgram) {
    const std::string text = utf8FromPath(aProgram);

    // A command in `/snap/bin` is a link to `/usr/bin/snap`, so its real path is that program.
    return text.rfind("/snap/", 0) == 0 || text == "/usr/bin/snap";
}

std::vector<std::string> linuxBrowserNames() {
    return {"google-chrome-stable",
            "google-chrome",
            "microsoft-edge-stable",
            "microsoft-edge",
            "brave-browser",
            "chromium"};
}

#if defined(__linux__)

namespace {

/// The folders of `PATH`: an empty or relative entry is skipped.
std::vector<std::filesystem::path> pathFolders(const EnvLookup& aEnv) {
    std::vector<std::filesystem::path> folders;
    const std::optional<std::string> value = aEnv("PATH");

    if (!value.has_value())
    {
        return folders;
    }

    std::size_t start = 0;

    while (start <= value->size())
    {
        std::size_t end = value->find(':', start);

        if (end == std::string::npos)
        {
            end = value->size();
        }

        const std::filesystem::path folder = pathFromUtf8(value->substr(start, end - start));

        if (folder.is_absolute())
        {
            folders.push_back(folder);
        }

        start = end + 1;
    }

    return folders;
}

/// The first regular executable file of that name in the folders, or nothing.
std::optional<std::filesystem::path>
findInFolders(const std::vector<std::filesystem::path>& aFolders, const std::string& aName) {
    for (const std::filesystem::path& folder : aFolders)
    {
        const std::filesystem::path candidate = folder / aName;
        std::error_code error;

        if (std::filesystem::is_regular_file(candidate, error) && !error &&
            ::access(candidate.c_str(), X_OK) == 0)
        {
            return candidate;
        }
    }

    return std::nullopt;
}

/// The program names of the user's default browser, from `xdg-settings`; empty when there is no
/// answer or it is not a Chromium browser.
std::vector<std::string> linuxDefaultBrowserNames(const EnvLookup& aEnv) {
    const std::optional<std::filesystem::path> program =
        findInFolders(pathFolders(aEnv), "xdg-settings");

    if (!program.has_value())
    {
        return {};
    }

    const std::optional<std::string> output = runProgramForOutput(*program,
                                                                  {"get", "default-web-browser"},
                                                                  std::chrono::milliseconds{2000},
                                                                  256);

    if (!output.has_value())
    {
        return {};
    }

    return programNamesForDesktopId(*output);
}

} // namespace

std::optional<std::filesystem::path> findAppBrowser(const EnvLookup& aEnv,
                                                    const std::vector<std::string>& aNames) {
    const std::vector<std::filesystem::path> folders = pathFolders(aEnv);

    for (const std::string& name : aNames)
    {
        // A name in an earlier folder that is a snap program does not hide the same name later.
        for (const std::filesystem::path& folder : folders)
        {
            const std::optional<std::filesystem::path> candidate = findInFolders({folder}, name);

            if (!candidate.has_value())
            {
                continue;
            }

            std::error_code error;
            const std::filesystem::path real = std::filesystem::canonical(*candidate, error);

            if (error || isSnapPath(real))
            {
                continue;
            }

            return *candidate;
        }
    }

    return std::nullopt;
}

std::optional<std::string> linuxWindowAppId(const std::filesystem::path& aBrowser,
                                            const std::filesystem::path& aLaunchFile) {
    const std::string name = utf8FromPath(aBrowser.filename());
    std::string prefix;

    // The prefix of the browser's own windows. Edge is measured; the others follow Chromium's
    // rule and are unconfirmed (a wrong id only leaves the generic icon).
    if (name == "google-chrome-stable" || name == "google-chrome")
    {
        prefix = "chrome";
    }
    else if (name == "microsoft-edge-stable" || name == "microsoft-edge")
    {
        prefix = "msedge";
    }
    else if (name == "brave-browser")
    {
        prefix = "brave";
    }
    else if (name == "chromium")
    {
        prefix = "chromium";
    }
    else
    {
        return std::nullopt;
    }

    if (!aLaunchFile.is_absolute())
    {
        return std::nullopt;
    }

    std::string path = utf8FromPath(aLaunchFile);

    for (char& character : path)
    {
        if (character == '/')
        {
            character = '_';
        }
        else if (!((character >= 'A' && character <= 'Z') ||
                   (character >= 'a' && character <= 'z') ||
                   (character >= '0' && character <= '9') || character == '.' || character == '_' ||
                   character == '-'))
        {
            // A character that the browser may write differently: no guess.
            return std::nullopt;
        }
    }

    return prefix + "-_" + path + "-Default";
}

std::string linuxWindowDesktopEntry(const std::string_view aAppId) {
    return "[Desktop Entry]\n"
           "Type=Application\n"
           "Name=TaxBrokerReport\n"
           "Icon=taxbroker\n"
           "NoDisplay=true\n"
           "StartupWMClass=" +
           std::string(aAppId) + "\n";
}

namespace {

/// Writes `<data home>/applications/<app id>.desktop` when it is missing or different, so the
/// desktop shows the app's icon on the window (it takes the icon of a window from a file of the
/// window's `app_id`, never from the page). A failure is ignored: the window then has the generic
/// icon.
void writeWindowDesktopEntry(const EnvLookup& aEnv,
                             const std::filesystem::path& aBrowser,
                             const std::filesystem::path& aLaunchFile) {
    const std::optional<std::string> appId = linuxWindowAppId(aBrowser, aLaunchFile);

    if (!appId.has_value())
    {
        return;
    }

    // `linuxDataFolder` is `<data home>/taxbroker`; the entry goes beside it, in the user's own
    // `applications` folder.
    const std::filesystem::path folder = linuxDataFolder(aEnv).parent_path() / "applications";
    const std::filesystem::path file = folder / (*appId + ".desktop");
    const std::string text = linuxWindowDesktopEntry(*appId);

    std::ifstream existing(file, std::ios::binary);
    const std::string current((std::istreambuf_iterator<char>(existing)),
                              std::istreambuf_iterator<char>());

    if (existing.is_open() && current == text)
    {
        return;
    }

    std::filesystem::create_directories(folder);
    std::ofstream(file, std::ios::binary | std::ios::trunc) << text;
}

BrowserOpener
makeLinuxOpener(const EnvLookup& aEnv, std::filesystem::path aProfile, BrowserOpener aFallback) {
    return [aEnv, profile = std::move(aProfile), fallback = std::move(aFallback)](
               const std::filesystem::path& aFile) {
        try
        {
            const std::vector<std::string> names =
                withDefaultFirst(linuxBrowserNames(), linuxDefaultBrowserNames(aEnv));
            const std::optional<std::filesystem::path> browser = findAppBrowser(aEnv, names);

            if (browser.has_value())
            {
                makePrivateFolder(profile);

                try
                { writeWindowDesktopEntry(aEnv, *browser, aFile); } catch (const std::exception&)
                {
                    // No icon file (a bad HOME, a read-only folder): the window still opens.
                }

                if (spawnProgram(*browser, appWindowArguments(fileUrlFromPath(aFile), profile)))
                {
                    LOG_INFO("The app window was started");

                    return true;
                }
            }
        } catch (const std::exception&)
        {
            // The text may name a folder: only the fallback line below is logged.
        }

        LOG_INFO("No browser with an app window was found; opening a browser tab");

        return fallback(aFile);
    };
}

} // namespace

BrowserOpener makeAppWindowOpener(const EnvLookup& aEnv,
                                  std::filesystem::path aProfile,
                                  BrowserOpener aFallback) {
    return makeLinuxOpener(aEnv, std::move(aProfile), std::move(aFallback));
}

#endif

#if defined(_WIN32)

namespace {

/// The file of an `App Paths` entry under one registry root, or nothing.
std::optional<std::filesystem::path> registryProgram(const HKEY aRoot, const std::wstring& aExe) {
    const std::wstring key = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\" + aExe;
    DWORD bytes = 0;

    if (::RegGetValueW(aRoot, key.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, nullptr, &bytes) !=
            ERROR_SUCCESS ||
        bytes < sizeof(wchar_t))
    {
        return std::nullopt;
    }

    std::wstring value(bytes / sizeof(wchar_t), L'\0');

    if (::RegGetValueW(aRoot, key.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, value.data(), &bytes) !=
        ERROR_SUCCESS)
    {
        return std::nullopt;
    }

    // The size includes the end character.
    value.resize(wcsnlen(value.c_str(), value.size()));

    // Some installers write the path in quotes.
    if (value.size() >= 2 && value.front() == L'"' && value.back() == L'"')
    {
        value = value.substr(1, value.size() - 2);
    }

    const std::filesystem::path program(value);
    std::error_code error;

    if (program.is_absolute() && std::filesystem::is_regular_file(program, error) && !error)
    {
        return program;
    }

    return std::nullopt;
}

/// The program of the default browser for `http` when it is one of the three, or nothing.
std::optional<std::filesystem::path> windowsDefaultBrowser() {
    DWORD size = 0;
    const HRESULT first =
        ::AssocQueryStringW(ASSOCF_NONE, ASSOCSTR_EXECUTABLE, L"http", L"open", nullptr, &size);

    if ((first != S_FALSE && FAILED(first)) || size == 0)
    {
        return std::nullopt;
    }

    std::wstring value(size, L'\0');

    if (FAILED(::AssocQueryStringW(ASSOCF_NONE,
                                   ASSOCSTR_EXECUTABLE,
                                   L"http",
                                   L"open",
                                   value.data(),
                                   &size)))
    {
        return std::nullopt;
    }

    value.resize(wcsnlen(value.c_str(), value.size()));

    const std::filesystem::path program(value);
    std::wstring name = program.filename().wstring();

    std::transform(name.begin(), name.end(), name.begin(), [](const wchar_t aChar) {
        return static_cast<wchar_t>(::towlower(aChar));
    });

    if (program.is_absolute() &&
        (name == L"msedge.exe" || name == L"chrome.exe" || name == L"brave.exe"))
    {
        return program;
    }

    return std::nullopt;
}

} // namespace

std::vector<std::filesystem::path> findAppBrowsers() {
    std::vector<std::filesystem::path> browsers;

    for (const wchar_t* exe : {L"msedge.exe", L"chrome.exe", L"brave.exe"})
    {
        std::optional<std::filesystem::path> program = registryProgram(HKEY_CURRENT_USER, exe);

        if (!program.has_value())
        {
            program = registryProgram(HKEY_LOCAL_MACHINE, exe);
        }

        if (program.has_value())
        {
            browsers.push_back(*program);
        }
    }

    return browsers;
}

std::optional<std::filesystem::path> findAppBrowser() {
    const std::vector<std::filesystem::path> browsers = findAppBrowsers();

    if (browsers.empty())
    {
        return std::nullopt;
    }

    return browsers.front();
}

std::wstring windowsCommandLine(const std::filesystem::path& aProgram,
                                const std::vector<std::string>& aArguments) {
    std::vector<std::wstring> parts;
    parts.push_back(aProgram.wstring());

    for (const std::string& argument : aArguments)
    {
        parts.push_back(pathFromUtf8(argument).wstring());
    }

    std::wstring line;

    for (const std::wstring& part : parts)
    {
        if (!line.empty())
        {
            line.push_back(L' ');
        }

        line.push_back(L'"');

        std::size_t backslashes = 0;

        for (const wchar_t character : part)
        {
            if (character == L'\\')
            {
                ++backslashes;

                continue;
            }

            if (character == L'"')
            {
                // The backslashes before a quote are doubled, and the quote itself is escaped.
                line.append(backslashes * 2 + 1, L'\\');
            }
            else
            {
                line.append(backslashes, L'\\');
            }

            backslashes = 0;
            line.push_back(character);
        }

        // Before the closing quote the backslashes are doubled too.
        line.append(backslashes * 2, L'\\');
        line.push_back(L'"');
    }

    return line;
}

namespace {

/// Starts one browser program; true when `CreateProcessW` started it.
bool startWindowsProgram(const std::filesystem::path& aProgram,
                         const std::vector<std::string>& aArguments) {
    std::wstring commandLine = windowsCommandLine(aProgram, aArguments);

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);

    PROCESS_INFORMATION process{};

    // No inherited handle: the browser gets none of the server's files or sockets.
    const BOOL started = ::CreateProcessW(aProgram.c_str(),
                                          commandLine.data(),
                                          nullptr,
                                          nullptr,
                                          FALSE,
                                          0,
                                          nullptr,
                                          nullptr,
                                          &startup,
                                          &process);

    if (started == FALSE)
    {
        return false;
    }

    ::CloseHandle(process.hThread);
    ::CloseHandle(process.hProcess);

    return true;
}

} // namespace

BrowserOpener
makeAppWindowOpener(const EnvLookup&, std::filesystem::path aProfile, BrowserOpener aFallback) {
    return [profile = std::move(aProfile),
            fallback = std::move(aFallback)](const std::filesystem::path& aFile) {
        try
        {
            std::vector<std::filesystem::path> browsers = findAppBrowsers();
            const std::optional<std::filesystem::path> preferred = windowsDefaultBrowser();

            // The default browser first when it is one of the three, once: the same file is
            // taken out of the list.
            if (preferred.has_value())
            {
                const std::filesystem::path first = *preferred;

                browsers.erase(
                    std::remove_if(browsers.begin(),
                                   browsers.end(),
                                   [&first](const std::filesystem::path& aBrowser) {
                                       std::error_code same;

                                       return std::filesystem::equivalent(aBrowser, first, same);
                                   }),
                    browsers.end());
                browsers.insert(browsers.begin(), first);
            }

            if (!browsers.empty())
            {
                makePrivateFolder(profile);

                const std::vector<std::string> arguments =
                    appWindowArguments(fileUrlFromPath(aFile), profile);

                for (const std::filesystem::path& browser : browsers)
                {
                    if (startWindowsProgram(browser, arguments))
                    {
                        LOG_INFO("The app window was started");

                        return true;
                    }
                }
            }
        } catch (const std::exception&)
        {
            // The text may name a folder: only the fallback line below is logged.
        }

        LOG_INFO("No browser with an app window was found; opening a browser tab");

        return fallback(aFile);
    };
}

#endif

#if defined(__APPLE__)

namespace {

/// The bundle id of the default browser for `http` (for example `com.google.Chrome`), or nothing.
std::optional<std::string> macDefaultBundleId() {
    CFURLRef url = CFURLCreateWithString(kCFAllocatorDefault, CFSTR("http://127.0.0.1/"), nullptr);

    if (url == nullptr)
    {
        return std::nullopt;
    }

    CFURLRef application = LSCopyDefaultApplicationURLForURL(url, kLSRolesViewer, nullptr);
    CFRelease(url);

    if (application == nullptr)
    {
        return std::nullopt;
    }

    CFBundleRef bundle = CFBundleCreate(kCFAllocatorDefault, application);
    CFRelease(application);

    if (bundle == nullptr)
    {
        return std::nullopt;
    }

    std::optional<std::string> result;
    const CFStringRef identifier = CFBundleGetIdentifier(bundle);
    char buffer[256];

    if (identifier != nullptr &&
        CFStringGetCString(identifier, buffer, sizeof(buffer), kCFStringEncodingUTF8))
    {
        result = std::string(buffer);
    }

    CFRelease(bundle);

    return result;
}

} // namespace

BrowserOpener makeAppWindowOpenerWithOpenProgram(std::filesystem::path aProfile,
                                                 BrowserOpener aFallback,
                                                 std::filesystem::path aOpenProgram) {
    return [profile = std::move(aProfile),
            fallback = std::move(aFallback),
            openProgram = std::move(aOpenProgram)](const std::filesystem::path& aFile) {
        try
        {
            const std::vector<std::string> ids = {"com.google.Chrome",
                                                  "com.microsoft.edgemac",
                                                  "com.brave.Browser",
                                                  "org.chromium.Chromium"};
            const std::optional<std::string> preferred = macDefaultBundleId();
            const std::vector<std::string> ordered =
                withDefaultFirst(ids,
                                 preferred.has_value() ? std::vector<std::string>{*preferred}
                                                       : std::vector<std::string>{});

            makePrivateFolder(profile);

            const std::vector<std::string> windowArguments =
                appWindowArguments(fileUrlFromPath(aFile), profile);

            for (const std::string& id : ordered)
            {
                std::vector<std::string> arguments = {"-b", id, "-n", "--args"};
                arguments.insert(arguments.end(), windowArguments.begin(), windowArguments.end());

                // `open` ends with code 0 when the application started, else it names an error.
                if (runProgramAndWait(openProgram, arguments, std::chrono::seconds{5}))
                {
                    LOG_INFO("The app window was started");

                    return true;
                }
            }
        } catch (const std::exception&)
        {
            // The text may name a folder: only the fallback line below is logged.
        }

        LOG_INFO("No browser with an app window was found; opening a browser tab");

        return fallback(aFile);
    };
}

BrowserOpener
makeAppWindowOpener(const EnvLookup&, std::filesystem::path aProfile, BrowserOpener aFallback) {
    return makeAppWindowOpenerWithOpenProgram(std::move(aProfile),
                                              std::move(aFallback),
                                              "/usr/bin/open");
}

#endif

#if !defined(__linux__) && !defined(_WIN32) && !defined(__APPLE__)

BrowserOpener
makeAppWindowOpener(const EnvLookup&, std::filesystem::path, BrowserOpener aFallback) {
    // No app window on an unknown system: the default browser only.
    return aFallback;
}

#endif

} // namespace taxbroker
