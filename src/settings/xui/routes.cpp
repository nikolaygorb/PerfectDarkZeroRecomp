#include "pages.h"

#include <charconv>
#include <cctype>

namespace pc_settings::xui
{
  namespace
  {
    template <typename T> bool Number(const std::string &text, T &value)
    {
      const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
      return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size();
    }

    bool Split(const std::string &route, const std::string &prefix,
               uint32_t &scene, std::string &tail)
    {
      if (!route.starts_with(prefix)) return false;
      const auto separator = route.find('_', prefix.size());
      if (separator == std::string::npos || !Number(route.substr(prefix.size(), separator - prefix.size()), scene))
        return false;
      tail = route.substr(separator + 1);
      return !tail.empty();
    }
  }

  std::string Upper(std::string text)
  {
    for (char &c : text)
      if (static_cast<unsigned char>(c) < 128) c = char(std::toupper(static_cast<unsigned char>(c)));
    return text;
  }

  std::string ActionRoute(uint32_t scene, const std::string &action)
  {
    return Route("action_" + std::to_string(scene) + "_" + action);
  }

  bool ParseAction(const std::string &route, uint32_t &scene, std::string &action)
  {
    return Split(route, "action_", scene, action) && scene != 0;
  }

  std::string InfoRoute(uint32_t scene, size_t slot)
  {
    return Route("info_" + std::to_string(scene) + "_" + std::to_string(slot));
  }

  bool ParseInfo(const std::string &route, uint32_t &scene, size_t &slot)
  {
    std::string number;
    return Split(route, "info_", scene, number) && Number(number, slot) && slot < kMaxRows;
  }
}
