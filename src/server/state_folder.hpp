#pragma once

#include "server_config.hpp"

#include "taxbroker/state_folder.hpp"

#include <filesystem>

namespace taxbroker {

/// The Linux data folder: `$XDG_DATA_HOME/taxbroker` when that is an absolute path, else
/// `$HOME/.local/share/taxbroker`. Throws `std::runtime_error` when `HOME` is not absolute.
[[nodiscard]] std::filesystem::path linuxDataFolder(const EnvLookup& aEnv);

/// The per-user folder of the profile: `linuxDataFolder` on Linux; the same folder as
/// `stateFolder` on Windows and macOS, which have one private folder per user.
[[nodiscard]] std::filesystem::path dataFolder(const EnvLookup& aEnv);

/// The launch file: `ServerConfig::mLaunchFile` when set; else, on Linux,
/// `$XDG_RUNTIME_DIR/taxbroker/launch.html` for an absolute `XDG_RUNTIME_DIR` (a snap browser reads
/// it there); else `launch.html` in the state folder (the only choice on Windows and macOS).
[[nodiscard]] std::filesystem::path launchFilePath(const ServerConfig& aConfig,
                                                   const EnvLookup& aEnv);

} // namespace taxbroker
