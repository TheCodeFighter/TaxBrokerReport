#include "taxbroker/state_folder.hpp"

#include "taxbroker/environment.hpp"

#include <stdexcept>
#include <system_error>

#if defined(_WIN32)
#include "windows_security.hpp"

#include <aclapi.h>
#include <knownfolders.h>
#include <shlobj.h>
#endif

namespace taxbroker {

EnvLookup systemEnvironment() {
    return
        [](std::string_view aName) -> std::optional<std::string> { return readEnvironment(aName); };
}

std::optional<std::filesystem::path> absoluteEnvironmentPath(const EnvLookup& aEnv,
                                                             std::string_view aName) {
    const std::optional<std::string> value = aEnv(aName);

    if (!value.has_value())
    {
        return std::nullopt;
    }

    const std::filesystem::path path = pathFromUtf8(*value);

    if (!path.is_absolute())
    {
        return std::nullopt;
    }

    return path;
}

std::filesystem::path linuxStateFolder(const EnvLookup& aEnv) {
    // The XDG rule: a relative XDG_STATE_HOME is ignored.
    const auto stateHome = absoluteEnvironmentPath(aEnv, "XDG_STATE_HOME");

    if (stateHome.has_value())
    {
        return *stateHome / "taxbroker";
    }

    const auto home = absoluteEnvironmentPath(aEnv, "HOME");

    if (!home.has_value())
    {
        throw std::runtime_error("cannot find the state folder: HOME is not an absolute path");
    }

    return *home / ".local" / "state" / "taxbroker";
}

std::filesystem::path macosAppFolder(const std::filesystem::path& aHome) {
    return aHome / "Library" / "Application Support" / "TaxBrokerReport";
}

std::filesystem::path windowsAppFolder(const std::filesystem::path& aLocalAppData) {
    return aLocalAppData / "TaxBrokerReport";
}

#if defined(_WIN32)

namespace {

/// The local application data folder from the system, never from an environment variable (a
/// parent process can set one). Throws when the system does not give an absolute folder.
std::filesystem::path localAppDataFolder() {
    PWSTR text = nullptr;
    const HRESULT result =
        ::SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr, &text);

    // The text is freed also when the call failed (it is nullptr then, which is allowed).
    std::filesystem::path folder;

    if (SUCCEEDED(result) && text != nullptr)
    {
        folder = std::filesystem::path(text);
    }

    ::CoTaskMemFree(text);

    if (!folder.is_absolute())
    {
        throw std::runtime_error(
            "cannot find the state folder: the local application data folder is unknown");
    }

    return folder;
}

} // namespace

std::filesystem::path stateFolder(const EnvLookup&) {
    return windowsAppFolder(localAppDataFolder());
}

#elif defined(__APPLE__)

std::filesystem::path stateFolder(const EnvLookup& aEnv) {
    const auto home = absoluteEnvironmentPath(aEnv, "HOME");

    if (!home.has_value())
    {
        throw std::runtime_error("cannot find the state folder: HOME is not an absolute path");
    }

    return macosAppFolder(*home);
}

#else

std::filesystem::path stateFolder(const EnvLookup& aEnv) {
    return linuxStateFolder(aEnv);
}

#endif

std::optional<std::string> homeRelativeText(const std::filesystem::path& aFile,
                                            const EnvLookup& aEnv) {
    const std::optional<std::string> home = aEnv("HOME");

    // A home folder of "/" (a container user without a home) would make "~" mean the whole disk.
    const std::filesystem::path homePath =
        home.has_value() ? pathFromUtf8(*home) : std::filesystem::path{};

    if (!home.has_value() || !homePath.is_absolute() || homePath == homePath.root_path())
    {
        return std::nullopt;
    }

    const std::filesystem::path relative = aFile.lexically_relative(homePath);

    if (relative.empty() || *relative.begin() == "..")
    {
        return std::nullopt;
    }

    // The UTF-8 form: generic_string() throws on Windows for a letter outside the ANSI code page.
    const std::u8string text = relative.generic_u8string();

    return "~/" + std::string(reinterpret_cast<const char*>(text.data()), text.size());
}

std::string logLocationText(const EnvLookup& aEnv) {
#if defined(_WIN32)
    static_cast<void>(aEnv);

    return "%LOCALAPPDATA%\\TaxBrokerReport\\taxbroker.log";
#elif defined(__APPLE__)
    static_cast<void>(aEnv);

    return "~/Library/Application Support/TaxBrokerReport/taxbroker.log";
#else
    std::filesystem::path folder;

    try
    { folder = linuxStateFolder(aEnv); } catch (const std::runtime_error&)
    { return {}; }

    return homeRelativeText(folder / "taxbroker.log", aEnv).value_or(std::string{});
#endif
}

#if defined(_WIN32)

namespace {

/// The checks and the access list of the folder, all on one opened handle of the folder itself.
void secureFolderHandle(HANDLE aFolder, windows::UserOnlyDescriptor& aDescriptor) {
    FILE_ATTRIBUTE_TAG_INFO tag{};

    if (!::GetFileInformationByHandleEx(aFolder, FileAttributeTagInfo, &tag, sizeof(tag)))
    {
        throw std::runtime_error("cannot check the private folder");
    }

    // A link or a junction would send the profile to another folder; a file is no folder.
    if ((tag.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
    {
        throw std::runtime_error("the private folder is a symbolic link");
    }

    if ((tag.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
    {
        throw std::runtime_error("cannot create the private folder");
    }

    PSID owner = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;

    if (::GetSecurityInfo(aFolder,
                          SE_FILE_OBJECT,
                          OWNER_SECURITY_INFORMATION,
                          &owner,
                          nullptr,
                          nullptr,
                          nullptr,
                          &descriptor) != ERROR_SUCCESS)
    {
        throw std::runtime_error("cannot check the private folder");
    }

    // The owner is the user, or an account that can take any file anyway: the Administrators
    // group (the default owner of a folder made by an elevated start) and SYSTEM.
    const std::vector<unsigned char> user = windows::currentUserSid();
    const std::vector<unsigned char> administrators =
        windows::wellKnownSid(WinBuiltinAdministratorsSid);
    const std::vector<unsigned char> localSystem = windows::wellKnownSid(WinLocalSystemSid);
    const bool accepted = windows::sameSid(owner, user.data()) ||
                          windows::sameSid(owner, administrators.data()) ||
                          windows::sameSid(owner, localSystem.data());

    ::LocalFree(descriptor);

    if (!accepted)
    {
        throw std::runtime_error("the private folder belongs to another user");
    }

    // A protected list with one entry, for the user. Files made in the folder inherit it.
    if (::SetSecurityInfo(aFolder,
                          SE_FILE_OBJECT,
                          DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                          nullptr,
                          nullptr,
                          aDescriptor.dacl(),
                          nullptr) != ERROR_SUCCESS)
    {
        throw std::runtime_error("cannot set the access list of the private folder");
    }
}

} // namespace

void makePrivateFolder(const std::filesystem::path& aFolder) {
    // The messages never name the folder: it holds the user's name.
    std::error_code error;

    if (aFolder.has_parent_path())
    {
        std::filesystem::create_directories(aFolder.parent_path(), error);

        if (error)
        {
            throw std::runtime_error("cannot create the private folder");
        }
    }

    windows::UserOnlyDescriptor descriptor(true);
    SECURITY_ATTRIBUTES attributes = descriptor.attributes();

    // A new folder gets the list at once. An existing one (also a file or a link at this name)
    // is checked and changed below.
    if (!::CreateDirectoryW(aFolder.c_str(), &attributes) &&
        ::GetLastError() != ERROR_ALREADY_EXISTS)
    {
        throw std::runtime_error("cannot create the private folder");
    }

    const windows::Handle folder(
        ::CreateFileW(aFolder.c_str(),
                      READ_CONTROL | WRITE_DAC | FILE_READ_ATTRIBUTES,
                      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                      nullptr,
                      OPEN_EXISTING,
                      FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT |
                          SECURITY_SQOS_PRESENT | SECURITY_ANONYMOUS,
                      nullptr));

    if (!folder.valid())
    {
        throw std::runtime_error("cannot check the private folder");
    }

    secureFolderHandle(folder.get(), descriptor);
}

#else

void makePrivateFolder(const std::filesystem::path& aFolder) {
    std::error_code error;

    const bool isLink =
        std::filesystem::is_symlink(std::filesystem::symlink_status(aFolder, error));

    // The messages never name the folder: it holds the user's name.
    if (error && error != std::errc::no_such_file_or_directory)
    {
        throw std::runtime_error("cannot check the private folder");
    }

    if (isLink)
    {
        throw std::runtime_error("the private folder is a symbolic link");
    }

    std::filesystem::create_directories(aFolder, error);

    if (error)
    {
        throw std::runtime_error("cannot create the private folder");
    }

    std::filesystem::permissions(aFolder,
                                 std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace,
                                 error);

    if (error)
    {
        throw std::runtime_error("cannot set the mode of the private folder");
    }
}

#endif

} // namespace taxbroker
