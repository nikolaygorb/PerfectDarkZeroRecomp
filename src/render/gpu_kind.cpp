#include "gpu_kind.h"

#include <atomic>

#include <rex/platform.h>
#include <rex/runtime.h>
#include <rex/ui/vulkan/device.h>
#include <rex/ui/vulkan/instance.h>
#include <rex/ui/vulkan/provider.h>

#if REX_PLATFORM_WIN32 && REX_HAS_D3D12
#include <rex/ui/d3d12/d3d12_provider.h>
#endif
#if REX_PLATFORM_WIN32 && REX_HAS_D3D11
#include <rex/ui/d3d11/d3d11_provider.h>
#endif

namespace gpu_kind
{
  namespace
  {
    Kind FromUnifiedMemory(bool unified) { return unified ? Kind::kIntegrated : Kind::kDiscrete; }

    Kind Query()
    {
      auto *runtime = rex::Runtime::instance();
      auto *graphics = runtime ? runtime->graphics_system() : nullptr;
      auto *provider = graphics ? graphics->provider() : nullptr;
      if (!provider)
      {
        return Kind::kUnknown;
      }
      if (auto *vulkan = dynamic_cast<rex::ui::vulkan::VulkanProvider *>(provider))
      {
        const auto *device = vulkan->vulkan_device();
        if (!device)
        {
          return Kind::kUnknown;
        }
        VkPhysicalDeviceProperties properties = {};
        device->vulkan_instance()->functions().vkGetPhysicalDeviceProperties(device->physical_device(), &properties);
        switch (properties.deviceType)
        {
        case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
          return Kind::kDiscrete;
        case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
        case VK_PHYSICAL_DEVICE_TYPE_CPU: // a software renderer is no faster
          return Kind::kIntegrated;
        default:
          return Kind::kUnknown;
        }
      }
#if REX_PLATFORM_WIN32 && REX_HAS_D3D12
      if (auto *d3d12 = dynamic_cast<rex::ui::d3d12::D3D12Provider *>(provider))
      {
        D3D12_FEATURE_DATA_ARCHITECTURE architecture = {};
        if (d3d12->GetDevice() && SUCCEEDED(d3d12->GetDevice()->CheckFeatureSupport(
                                      D3D12_FEATURE_ARCHITECTURE, &architecture, sizeof(architecture))))
        {
          return FromUnifiedMemory(architecture.UMA);
        }
      }
#endif
#if REX_PLATFORM_WIN32 && REX_HAS_D3D11
      if (auto *d3d11 = dynamic_cast<rex::ui::d3d11::D3D11Provider *>(provider))
      {
        D3D11_FEATURE_DATA_D3D11_OPTIONS2 options = {};
        if (d3d11->GetDevice() && SUCCEEDED(d3d11->GetDevice()->CheckFeatureSupport(
                                      D3D11_FEATURE_D3D11_OPTIONS2, &options, sizeof(options))))
        {
          return FromUnifiedMemory(options.UnifiedMemoryArchitecture);
        }
      }
#endif
      return Kind::kUnknown;
    }
  } // namespace

  Kind Current()
  {
    static std::atomic<Kind> known{Kind::kUnknown};
    Kind kind = known.load(std::memory_order_relaxed);
    if (kind == Kind::kUnknown)
    {
      kind = Query();
      known.store(kind, std::memory_order_relaxed);
    }
    return kind;
  }
} // namespace gpu_kind
