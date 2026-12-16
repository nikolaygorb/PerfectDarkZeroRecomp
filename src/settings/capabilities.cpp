#include "model.h"

#include <set>
#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/runtime.h>
#include <rex/ui/displays.h>
#include <rex/ui/vulkan/provider.h>
#include <rex/ui/vulkan/device.h>
#include <rex/ui/vulkan/fsr_versions.h>

namespace pc_settings
{
  namespace
  {
    bool Component(const std::string &name)
    {
      std::error_code error;
      const auto directory = rex::filesystem::GetExecutableFolder();
      for (const auto &file : std::filesystem::directory_iterator(directory, error))
        if (file.path().filename().string().starts_with(name)) return true;
      return false;
    }
  }

  bool Capabilities::Allows(const std::string &condition) const
  {
    if (condition.empty()) return true;
    if (auto split = condition.find('|'); split != std::string::npos)
      return Allows(condition.substr(0, split)) || Allows(condition.substr(split + 1));
#ifdef _WIN32
    if (condition == "windows") return true;
    if (condition == "linux") return false;
#else
    if (condition == "windows") return false;
    if (condition == "linux") return true;
#endif
    if (condition == "fsr4:upscaler") return fsr4;
    if (condition == "fsr4:frame_generation") return fg4;
    if (condition == "xess:upscaler") return xess;
    if (condition == "dlss:upscaler") return dlss;
    if (condition == "dlss:frame_generation") return dlss_fg;
    if (condition == "file:amd_fidelityfx_upscaler_vk") return fsr3 || fsr4;
    if (condition == "file:amd_fidelityfx_framegeneration_vk") return fg3 || fg4;
    if (condition == "file:libxess") return xess;
    if (condition == "file:nvngx_dlss") return dlss;
    if (condition == "file:nvngx_dlssg") return dlss_fg;
    if (condition.starts_with("file:")) return Component(condition.substr(5));
    return false;
  }

  std::filesystem::path SchemaDirectory()
  {
    const auto directory = rex::filesystem::GetExecutableFolder() / "launcher";
    return directory;
  }

  Capabilities ProbeCapabilities()
  {
    Capabilities caps;
    auto *runtime = rex::Runtime::instance();
    auto *graphics = runtime ? runtime->graphics_system() : nullptr;
    // This protocol is provided by the loaded Native GPU plugin, not by a
    // future/staged value of gpu_plugin in the user's configuration.
    caps.native = graphics && graphics->GetTitleSceneProtocolVersion() != 0;
    if (auto *provider = graphics ? dynamic_cast<rex::ui::vulkan::VulkanProvider *>(graphics->provider()) : nullptr)
    {
      if (auto *device = provider->vulkan_device())
      {
        caps.xess = device->xess_ready();
        caps.dlss = device->ngx_sr_ready();
        caps.dlss_fg = device->ngx_fg_ready();
        rex::ui::vulkan::FsrVersions versions;
        std::string reason;
        if (rex::ui::vulkan::QueryFsrVersions(*device, versions, reason))
        {
          caps.fsr3 = rex::ui::vulkan::FsrHasMajor(versions.upscaler, 3);
          caps.fsr4 = rex::ui::vulkan::FsrHasMajor(versions.upscaler, 4);
          caps.fg3 = rex::ui::vulkan::FsrHasMajor(versions.frame_generation, 3);
          caps.fg4 = rex::ui::vulkan::FsrHasMajor(versions.frame_generation, 4);
        }
      }
    }
    caps.resolutions.push_back({"\"\"", "Default", ""});
    const auto displays = rex::ui::EnumerateDisplays();
    const auto monitor = int(rex::launcher::ValueNumber(rex::cvar::GetFlagByName("monitor")).value_or(0.0));
    const rex::ui::DisplayInfo *display = nullptr;
    if (monitor >= 1 && size_t(monitor) <= displays.size()) display = &displays[size_t(monitor) - 1];
    else
      for (const auto &candidate : displays)
        if (candidate.primary) { display = &candidate; break; }
    if (!display && !displays.empty()) display = &displays.front();
    std::set<std::pair<int, int>> sizes;
    if (display)
      for (const auto &mode : display->modes)
        if (mode.width >= 640 && mode.height >= 480) sizes.emplace(mode.width, mode.height);
    for (auto [width, height] : sizes)
    {
      auto label = fmt::format("{}x{}", width, height);
      caps.resolutions.push_back({rex::launcher::QuoteString(label), label, ""});
    }
    return caps;
  }
}
