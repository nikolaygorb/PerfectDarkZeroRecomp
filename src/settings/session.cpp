#include "model.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <rex/cvar.h>

namespace pc_settings
{
  bool Entry::Changed() const
  {
    return present != saved_present || !rex::launcher::SameValue(current, saved);
  }
  bool Entry::Restart() const
  {
    const auto *flag = rex::cvar::GetFlagInfo(row.key);
    // The SDK reads binding strings on input threads without the cvar lock.
    return row.restart || row.kind == RowKind::kKeybind ||
           (flag && flag->lifecycle != rex::cvar::Lifecycle::kHotReload);
  }

  bool SingleKeyBinding(const Row &row)
  {
    return row.kind == RowKind::kKeybind && !row.key.starts_with("keybind_");
  }

  bool Session::Begin(const std::filesystem::path &settings, const std::filesystem::path &schema,
                       const Capabilities &caps)
  {
    entries_.clear();
    message_.clear();
    caps_ = caps;
    defaults_directory_ = schema / "defaults";
    if (!caps.native) { message_ = "PC Settings requires Native renderer."; return false; }
    files_.Load(settings, {"hardware", "mapping"}, true);
    if (!files_.Validate({"hardware", "mapping"}, message_)) return false;
    auto rows = Catalog(schema, caps, message_);
    if (rows.empty()) return false;
    for (auto &row : rows)
    {
      const auto *flag = rex::cvar::GetFlagInfo(row.key);
      const auto value = files_.Get(row.file, row.key);
      std::string running;
      if (flag)
        running = flag->type == rex::cvar::FlagType::String
                    ? rex::launcher::QuoteString(flag->getter()) : flag->getter();
      else running = row.display_default.value_or("false");
      Entry entry{std::move(row), value.value_or(running), {}, running,
                  value.has_value(), value.has_value()};
      // Live settings show what the game is actually using (including F4 edits).
      entry.current = entry.Restart() ? entry.saved : running;
      entries_.push_back(std::move(entry));
    }
    UpdateChoices();
    return true;
  }

  void Session::UpdateChoices()
  {
    // Keep custom values selectable after Begin and Reset. In particular,
    // scale 0 means automatic, outside the slider's authored 1x..4x range.
    for (auto &entry : entries_)
      if (!entry.row.choices.empty() && std::ranges::none_of(entry.row.choices, [&](const Choice &choice)
          { return rex::launcher::SameValue(choice.value, entry.current); }))
      {
        entry.row.choices.push_back({entry.current,
            entry.row.key == "native_resolution_scale" && rex::launcher::SameValue(entry.current, "0")
                ? "Auto" : Unquote(entry.current), ""});
        if (entry.row.kind == RowKind::kSlider)
          std::ranges::sort(entry.row.choices, {}, [](const Choice &choice)
          {
            const auto number = rex::launcher::ValueNumber(choice.value);
            return number && std::isfinite(*number) ? *number : std::numeric_limits<double>::infinity();
          });
      }
  }

  bool Session::Dirty() const
  {
    return std::ranges::any_of(entries_, [](const Entry &e) { return e.Changed(); });
  }

  bool Session::PendingRestart() const
  {
    return std::ranges::any_of(entries_, [](const Entry &e)
        { return e.Restart() && !rex::launcher::SameValue(e.running, e.current); });
  }

  std::string Session::Value(const std::string &key) const
  {
    auto it = std::ranges::find_if(entries_, [&](const Entry &e) { return e.row.key == key; });
    return it == entries_.end() ? rex::cvar::GetFlagByName(key) : Unquote(it->current);
  }

  bool Session::Matches(const rex::launcher::Condition &condition) const
  {
    if (!condition.any.empty())
      return std::ranges::any_of(condition.any, [&](const auto &c) { return Matches(c); });
    return condition.key.empty() || Value(condition.key) == Unquote(condition.value);
  }

  std::string Session::Reason(size_t index) const
  {
    const auto &e = At(index);
    if (!rex::cvar::GetFlagInfo(e.row.key)) return "Unavailable in this build.";
    if (e.row.disabled) return "This shortcut is fixed, as in Launcher.";
    if (!caps_.Allows(e.row.only)) return "The required upscaler component is unavailable.";
    if (!Matches(e.row.enable_if)) return "Enable the corresponding option first.";
    if (e.row.lock_if.set() && Matches(e.row.lock_if)) return "Locked by the current mode.";
    return {};
  }

  bool Session::Enabled(size_t index) const { return Reason(index).empty(); }

  std::string Session::Help(size_t index) const
  {
    const auto &e = At(index);
    auto text = e.row.help;
    if (e.Restart()) text += " Takes effect after restarting the game.";
    if (const auto why = Reason(index); !why.empty()) text += " " + why;
    return text;
  }

  std::vector<size_t> Session::Page(const std::string &name) const
  {
    std::vector<size_t> result;
    for (size_t i = 0; i < entries_.size(); ++i)
    {
      const auto &row = entries_[i].row;
      if (row.page != name || !Matches(row.visible_if) ||
          (row.hide_if.set() && Matches(row.hide_if))) continue;
      result.push_back(i);
    }
    return result;
  }

  size_t Session::ValueIndex(size_t index) const
  {
    const auto &entry = At(index);
    for (size_t i = 0; i < entry.row.choices.size(); ++i)
      if (rex::launcher::SameValue(entry.row.choices[i].value, entry.current)) return i;
    return 0;
  }

  void Session::Select(size_t index, size_t value)
  {
    if (Enabled(index) && value < At(index).row.choices.size())
    {
      entries_[index].current = At(index).row.choices[value].value;
      entries_[index].present = true;
    }
  }

  void Session::SetBinding(size_t index, const std::string &value)
  {
    if (Enabled(index))
    {
      entries_[index].current = rex::launcher::QuoteString(value);
      entries_[index].present = true;
    }
  }

  void Session::Discard()
  {
    for (auto &entry : entries_)
    {
      entry.current = entry.saved;
      entry.present = entry.saved_present;
    }
    message_ = "Changes discarded.";
  }
}
