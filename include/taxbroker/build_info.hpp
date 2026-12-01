#pragma once

#include <string>
#include <string_view>

namespace taxbroker {

/// The version of the program, for example `2.0.0`.
[[nodiscard]] std::string_view buildVersion();

/// The version with the release stage, for example `2.0.0 (beta)`; only the version for a stable
/// release. For the footer, the log and the support report, never for a package or `--version`.
[[nodiscard]] std::string buildVersionLabel();

/// The name and version, for example `TaxBrokerReport 2.0.0`.
[[nodiscard]] std::string buildInfoText();

/// The build type: `release` or `debug`.
[[nodiscard]] std::string_view buildTypeName();

/// The operating system and processor of the build, for example `linux x86_64`.
[[nodiscard]] std::string buildSystemName();

/// The facts of the build that are known at compile time, for example
/// `release, linux x86_64`: build type, operating system and processor. Never a host name, a user
/// name or a kernel release.
[[nodiscard]] std::string buildPlatformText();

/// Writes the info line `TaxBrokerReport 2.0.0 (beta) started: report (release, linux x86_64)`.
/// `aProgram` is a fixed word such as `report` or `server`.
void logProgramStart(std::string_view aProgram);

} // namespace taxbroker
