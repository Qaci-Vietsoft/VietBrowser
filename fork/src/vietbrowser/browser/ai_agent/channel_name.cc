#include "vietbrowser/browser/ai_agent/channel_name.h"

#include <memory>
#include <optional>
#include <string>

#include "base/environment.h"
#include "base/files/file_path.h"
#include "base/hash/sha1.h"
#include "base/path_service.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "build/build_config.h"

#if BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_CHROMEOS)
#include "base/nix/xdg_util.h"
#endif

namespace vietbrowser::ai_agent {

base::FilePath AgentSocketLinkPath(const base::FilePath& user_data_dir) {
  return user_data_dir.Append(kAgentSocketLinkName);
}

std::wstring AgentPipeName(const base::FilePath& user_data_dir) {
  std::string path = user_data_dir.StripTrailingSeparators().AsUTF8Unsafe();
#if BUILDFLAG(IS_WIN)
  // Windows paths are case-insensitive: "C:\Users\A" and "c:\users\a" are the
  // same directory and must give the same pipe.
  path = base::ToLowerASCII(path);
#endif
  const std::string digest = base::SHA1HashString(path);
  const std::string hex = base::HexEncodeLower(digest);
  return L"\\\\.\\pipe\\vietbrowser-agent." +
         base::UTF8ToWide(hex.substr(0, 16));
}

base::FilePath DefaultUserDataDirectory() {
#if BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_CHROMEOS)
  std::unique_ptr<base::Environment> env = base::Environment::Create();
  base::FilePath config_dir;
  std::optional<std::string> chrome_config_home =
      env->GetVar("CHROME_CONFIG_HOME");
  if (chrome_config_home.has_value() &&
      base::IsStringUTF8(chrome_config_home.value())) {
    config_dir = base::FilePath::FromUTF8Unsafe(chrome_config_home.value());
  } else {
    config_dir = base::nix::GetXDGDirectory(
        env.get(), base::nix::kXdgConfigHomeEnvVar, base::nix::kDotConfigDir);
  }
  return config_dir.Append("vietbrowser-dev");
#elif BUILDFLAG(IS_MAC)
  base::FilePath app_data;
  if (!base::PathService::Get(base::DIR_APP_DATA, &app_data)) {
    return base::FilePath();
  }
  return app_data.Append("VietBrowser");
#elif BUILDFLAG(IS_WIN)
  base::FilePath local_app_data;
  if (!base::PathService::Get(base::DIR_LOCAL_APP_DATA, &local_app_data)) {
    return base::FilePath();
  }
  return local_app_data.Append(FILE_PATH_LITERAL("Chromium"))
      .Append(FILE_PATH_LITERAL("User Data"));
#else
  return base::FilePath();
#endif
}

}  // namespace vietbrowser::ai_agent
