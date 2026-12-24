// A comparison is a temporary edit of one live flag. XUI keeps ownership
// of the draft, including Apply, Discard and the unsaved-changes prompt.
#include "graphics_compare.h"
#include "model.h"
#include "../render/gpu_kind.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <exception>
#include <memory>
#include <utility>

#include <imgui.h>
#include <rex/cvar.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>
#include <rex/ui/display_aspect.h>
#include <rex/ui/flags.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/immediate_drawer.h>
#include <rex/ui/presenter.h>
#include <rex/ui/window.h>

namespace pc_settings::comparison
{
  namespace
  {
    // The guest publishes the snapshot to the UI thread with active=true.
    // The UI returns the result with active=false. No XUI lock during readback.
    std::atomic<bool> active{false};
    std::atomic<uint64_t> swaps{0};

    struct Option
    {
      size_t entry;
      std::string key, label;
      std::vector<Choice> choices;
      size_t before, after;
      bool temporal;
    };
    struct Result { uint32_t scene; size_t entry, value; std::string key; };
    std::optional<Result> result;

    size_t Alternative(const Option &option)
    {
      // Auto and an explicit value can resolve to the same lighting state.
      const auto &values = option.choices;
      const auto &key = option.key;
      std::string preferred;
      if (key == "anisotropic_override") preferred = option.before == values.size() - 1 ? "-1" : "5";
      if (key == "pdz_far_lighting" || key == "pdz_light_draw_distance")
      {
        const auto &from = values[option.before].value;
        const bool automatic = from == "auto" && gpu_kind::Current() == gpu_kind::Kind::kDiscrete;
        if (key == "pdz_far_lighting") preferred = from == "on" || automatic ? "off" : "on";
        else preferred = from == "1" || (from == "auto" && !automatic) ? "4" : "1";
      }
      for (size_t i = 0; i < values.size(); ++i)
        if (i != option.before && values[i].value == preferred) return i;
      return option.before == 0 ? 1 : 0;
    }

    using Picture = std::unique_ptr<rex::ui::ImmediateTexture>;

    Picture Capture(rex::ui::ImmediateDrawer &drawer)
    {
      auto *gpu = rex::Runtime::instance()->graphics_system();
      auto *presenter = gpu ? gpu->presenter() : nullptr;
      rex::ui::RawImage frame;
      if (!presenter || !presenter->CaptureGuestOutput(frame)) return {};
      const auto w = frame.width, h = frame.height;
      const size_t row = size_t(w) * 4;
      if (!w || !h || w > 8192 || h > 8192 || uint64_t(w) * h > 24u * 1024 * 1024 ||
          frame.stride < row || frame.data.size() < row ||
          (h > 1 && frame.stride > (frame.data.size() - row) / (h - 1))) return {};
      // RawImage is RGBX. Compact padded rows and make the unused channel opaque.
      for (uint32_t y = 0; y < h; ++y)
      {
        auto *dst = frame.data.data() + row * y;
        if (frame.stride != row) std::memmove(dst, frame.data.data() + frame.stride * y, row);
        for (size_t i = 3; i < row; i += 4) dst[i] = 255;
      }
      return drawer.CreateTexture(w, h, rex::ui::ImmediateTextureFilter::kLinear, false, frame.data.data());
    }

    class Viewer final : public rex::ui::ImGuiDialog
    {
      enum class Phase { Start, Before, After, Ready, Failed };
      Phase phase = Phase::Start;
      rex::ui::ImmediateDrawer &immediate;
      rex::input::InputSystem *input = nullptr;
      std::function<bool()> other_overlay;
      uint32_t owner = 0;
      std::vector<Option> options;
      size_t current = 0;
      Picture left, right;
      uint64_t start_frame = 0;
      double start_time = 0;
      float split = 0.5f;
      bool drag = false, previewing = false, gamepad = false;
      unsigned held = 0, suppressed = 0;
      const char *error = "";

      bool Restore()
      {
        if (!previewing) return true;
        const auto &o = options[current];
        const auto &original = o.choices[o.before].value;
        // A concurrent edit in another overlay takes precedence.
        if (rex::cvar::GetFlagByName(o.key) == o.choices[o.after].value &&
            !rex::cvar::SetFlagByName(o.key, original)) return false;
        previewing = false;
        return true;
      }

      void Fail(const char *reason)
      {
        phase = Phase::Failed;
        error = Restore() ? reason : "Could not restore setting. Press Back to retry.";
        left.reset();
        right.reset();
        REXLOG_WARN("Compare graphics: {} ({})", error, options[current].key);
      }

      void Wait(Phase next)
      {
        const auto &o = options[current];
        if (!Restore() || rex::cvar::GetFlagByName(o.key) != o.choices[o.before].value)
          return Fail("Live settings changed. Reopen Compare graphics.");
        if (next == Phase::After)
        {
          const auto &value = o.choices[o.after].value;
          previewing = rex::cvar::SetFlagByName(o.key, value);
          if (!previewing || rex::cvar::GetFlagByName(o.key) != value)
            return Fail("Setting unavailable");
        }
        phase = next;
        start_frame = swaps.load();
        start_time = ImGui::GetTime();
      }

      void Advance()
      {
        if (phase != Phase::Before && phase != Phase::After) return;
        const auto &o = options[current];
        const auto &value = o.choices[phase == Phase::Before ? o.before : o.after].value;
        if (rex::cvar::GetFlagByName(o.key) != value) return Fail("Live setting changed");
        // Wait for real guest swaps, not UI repaints or generated frames.
        // A newly selected temporal provider also needs history and exposure.
        const bool loading = o.key == "native_temporal_upscaler" && value != "off";
        const double elapsed = ImGui::GetTime() - start_time;
        if (swaps.load() - start_frame < (loading ? 64u : o.temporal ? 32u : 8u) ||
            elapsed < (loading ? 1.25 : o.temporal ? 0.4 : 0.12))
        {
          if (elapsed > 10) Fail("No new game frames");
          return;
        }
        Picture image;
        try { image = Capture(immediate); }
        catch (const std::exception &e) { REXLOG_WARN("Compare graphics: {}", e.what()); }
        if (!image) return Fail("Preview unavailable");
        if (phase == Phase::Before)
        {
          left = std::move(image);
          Wait(Phase::After);
        }
        else
        {
          right = std::move(image);
          if (!Restore()) return Fail("Could not restore setting");
          phase = Phase::Ready;
        }
      }

      void Finish(std::optional<size_t> choice = {})
      {
        if (!Restore()) return Fail("Could not restore setting");
        const auto &o = options[current];
        if (choice) result = Result{owner, o.entry, *choice, o.key};
        left.reset();
        right.reset();
        if (input) input->RemoveUIInputBlocker();
        input = nullptr;
        phase = Phase::Start;
        active = false;
      }

      void Cycle(int direction)
      {
        if (!Restore()) return Fail("Could not restore setting");
        current = (current + options.size() + direction) % options.size();
        left.reset();
        right.reset();
        Wait(Phase::Before);
      }

      void ChangeValue(int direction)
      {
        auto &o = options[current];
        if (!left || o.choices.size() <= 2) return;
        if (!Restore()) return Fail("Could not restore setting");
        const auto n = o.choices.size();
        do { o.after = (o.after + n + direction) % n; } while (o.after == o.before);
        right.reset();
        Wait(Phase::After);
      }

      void OnDraw(ImGuiIO &io) override;

    public:
      Viewer(rex::ui::ImGuiDrawer *drawer, rex::ui::ImmediateDrawer &textures, std::function<bool()> busy)
          : ImGuiDialog(drawer), immediate(textures), other_overlay(std::move(busy))
      {
        // AddDialog ran before the derived IsActive was available.
        drawer->RequestActivityUpdate();
      }
      ~Viewer() override { if (Active()) Finish(); }
      bool IsActive() const override { return Active(); }
      bool WantsContinuousRepaint() const override { return Active(); }

      void Begin(uint32_t scene, std::vector<Option> rows, size_t initial)
      {
        owner = scene;
        options = std::move(rows);
        current = initial;
        split = 0.5f;
        drag = gamepad = false;
        held = suppressed = 0;
        input = static_cast<rex::input::InputSystem *>(rex::Runtime::instance()->input_system());
        if (input) input->AddUIInputBlocker();
        active = true;
        imgui_drawer()->RequestActivityUpdate();
      }
    };

    void Viewer::OnDraw(ImGuiIO &io)
    {
      if (!Active()) return;
      if (other_overlay()) return Finish();

      // Read the pad through the SDK's UI path while guest input is blocked.
      constexpr unsigned up = 1, down = 2, west = 4, east = 8, lb = 0x100, rb = 0x200;
      constexpr unsigned a = 0x1000, b = 0x2000, x = 0x4000;
      rex::input::X_INPUT_STATE state{};
      unsigned buttons = 0;
      if (input && input->window() && input->window()->HasFocus() && !input->GetStateForUI(0, &state))
        buttons = state.gamepad.buttons;
      if (phase == Phase::Start)
      {
        suppressed = buttons;
        Wait(Phase::Before);
        return; // Don't interpret the click that opened the viewer.
      }
      suppressed &= buttons;
      buttons &= ~suppressed;
      auto key = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
      // GetStateForUI merges keyboard bindings with a physical pad. On
      // the default map R is also LB, and Q is X. Handle those taps once.
      const bool direct = key(ImGuiKey_R) || key(ImGuiKey_Q) || key(ImGuiKey_E) ||
                          key(ImGuiKey_Enter) || key(ImGuiKey_UpArrow) || key(ImGuiKey_DownArrow) ||
                          ImGui::IsMouseClicked(0);
      const unsigned pressed = direct ? 0 : buttons & ~held;
      held = buttons;
      if (key(ImGuiKey_Escape) || ImGui::IsMouseClicked(1) || (pressed & b)) return Finish();

      const auto *vp = ImGui::GetMainViewport();
      const float ox = vp->Pos.x, oy = vp->Pos.y, w = vp->Size.x, h = vp->Size.y;
      if (w <= 0 || h <= 0) return Finish();
      const float scale = std::min(w / 960.f, h / 510.f);
      const float top = oy + 38 * scale, bottom = oy + h - 74 * scale;
      float pw = w, ph = h;
      if (REXCVAR_GET(present_letterbox))
      {
        const auto ratio = rex::ui::display_aspect::GetTitleFrameAspect();
        const float aspect = ratio.valid() ? float(ratio.value()) : 16.f / 9;
        pw = std::min(w, h * aspect);
        ph = std::min(h, w / aspect);
      }
      const ImVec2 lo{ox + (w - pw) / 2, oy + (h - ph) / 2}, hi{lo.x + pw, lo.y + ph};
      const auto mouse = io.MousePos;
      const bool click = ImGui::IsMouseClicked(0);
      if (pressed) gamepad = true;
      if (direct || io.MouseDelta.x || io.MouseDelta.y) gamepad = false;
      const bool picture = mouse.x >= lo.x && mouse.x <= hi.x && mouse.y > top && mouse.y < bottom;
      if (click) drag = picture;
      if (!ImGui::IsMouseDown(0)) drag = false;
      if (drag) split = std::clamp((mouse.x - lo.x) / pw, 0.f, 1.f);
      if (picture || drag) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
      const int step = int(ImGui::IsKeyDown(ImGuiKey_RightArrow) || (held & east))
                     - int(ImGui::IsKeyDown(ImGuiKey_LeftArrow) || (held & west));
      split = std::clamp(split + step * std::min(io.DeltaTime, 0.05f) * 0.65f, 0.f, 1.f);
      const float edge = lo.x + pw * split;

      auto hit = [&](float from, float to)
      {
        return !drag && mouse.y >= bottom && mouse.y < bottom + 40 * scale &&
               mouse.x >= ox + w * from && mouse.x < ox + w * to;
      };
      // Handle actions before submitting image handles to the draw list.
      if (click && hit(.86f, 1)) return Finish();
      if (key(ImGuiKey_UpArrow) || (pressed & up) || (click && hit(0, .05f))) Cycle(-1);
      else if (key(ImGuiKey_DownArrow) || (pressed & down) || (click && hit(.25f, .30f))) Cycle(1);
      else if (key(ImGuiKey_Q) || (pressed & lb) || (click && hit(.30f, .35f))) ChangeValue(-1);
      else if (key(ImGuiKey_E) || (pressed & rb) || (click && hit(.50f, .55f))) ChangeValue(1);
      else if (phase == Phase::Ready)
      {
        if (key(ImGuiKey_R) || (pressed & x) || (click && hit(.55f, .71f))) return Finish(options[current].before);
        if (key(ImGuiKey_Enter) || (pressed & a) || (click && hit(.71f, .86f))) return Finish(options[current].after);
      }
      Advance();
      const bool ready = phase == Phase::Ready;
      const auto &o = options[current];
      auto *draw = ImGui::GetForegroundDrawList();
      constexpr auto cyan = IM_COL32(75, 235, 255, 255), gold = IM_COL32(255, 205, 80, 255);
      constexpr auto panel = IM_COL32(3, 17, 48, 245), ink = IM_COL32(233, 247, 255, 255);
      auto text = [&](float center, float y, float room, ImU32 color, const std::string &str)
      {
        const float width = std::max(1.f, ImGui::CalcTextSize(str.c_str()).x);
        const float size = std::min(19 * scale, room * w * ImGui::GetFontSize() / width);
        draw->AddText(ImGui::GetFont(), size,
            {ox + center * w - width * size / ImGui::GetFontSize() / 2, y - size / 2}, color, str.c_str());
      };
      draw->AddRectFilled(vp->Pos, {ox + w, oy + h}, IM_COL32(0, 3, 11, 255));
      // Same picture bounds on both sides. Dragging changes only the clips.
      auto image = [&](const Picture &texture, float from, float to)
      {
        if (!texture || from >= to) return;
        draw->PushClipRect({from, lo.y}, {to, hi.y}, true);
        draw->AddImage(reinterpret_cast<ImTextureID>(texture.get()), lo, hi);
        draw->PopClipRect();
      };
      image(left, lo.x, ready ? edge : hi.x);
      if (ready)
      {
        image(right, edge, hi.x);
        draw->AddLine({edge, top}, {edge, bottom}, cyan, std::max(1.f, 2 * scale));
        const float cx = std::clamp(edge, lo.x + 17 * scale, hi.x - 17 * scale);
        const float cy = (top + bottom) / 2;
        draw->AddCircleFilled({cx, cy}, 16 * scale, panel);
        draw->AddCircle({cx, cy}, 16 * scale, cyan, 32, scale);
        for (float sign : {-1.f, 1.f})
          draw->AddTriangleFilled({cx + sign * 10 * scale, cy}, {cx + sign * 3 * scale, cy - 5 * scale},
                                  {cx + sign * 3 * scale, cy + 5 * scale}, cyan);
      }
      else
      {
        const float mid = oy + h / 2;
        draw->AddRectFilled({ox, mid - 24 * scale}, {ox + w, mid + 24 * scale}, panel);
        text(.5f, mid, .95f, gold, phase == Phase::Failed ? error :
            phase == Phase::Before ? "Rendering before..." : "Rendering after...");
      }
      draw->AddRectFilled(vp->Pos, {ox + w, top}, panel);
      draw->AddRectFilled({ox, bottom}, {ox + w, oy + h}, panel);
      text(.21f, oy + 19 * scale, .4f, ink, "Before   " + o.choices[o.before].label);
      text(.50f, oy + 19 * scale, .14f, cyan, std::to_string(int(split * 100 + .5f)) + "%");
      text(.79f, oy + 19 * scale, .4f, gold, "After   " + o.choices[o.after].label);
      auto button = [&](float from, float to, const char *label, ImU32 color, bool enabled = true)
      {
        draw->AddRectFilled({ox + from * w + scale, bottom + scale}, {ox + to * w - scale, bottom + 39 * scale},
            enabled && hit(from, to) ? IM_COL32(20, 103, 163, 255) : IM_COL32(7, 49, 95, 240), 3 * scale);
        text((from + to) / 2, bottom + 20 * scale, to - from - .01f,
             enabled ? color : IM_COL32(120, 148, 168, 255), label);
      };
      button(0, .05f, "<", cyan);
      text(.15f, bottom + 20 * scale, .19f, cyan, o.label);
      button(.25f, .30f, ">", cyan);
      const bool many = o.choices.size() > 2;
      if (many)
      {
        button(.30f, .35f, "<", gold, bool(left));
        button(.50f, .55f, ">", gold, bool(left));
      }
      text(.425f, bottom + 20 * scale, many ? .14f : .23f, gold, o.choices[o.after].label);
      button(.55f, .71f, "Use before", ink, ready);
      button(.71f, .86f, "Keep after", gold, ready);
      button(.86f, 1, "Back", cyan);
      text(.5f, bottom + 56 * scale, .96f, ink, gamepad ?
          "Left/right slide    Up/down setting    LB/RB value    X before    A after    B back" :
          "Drag to slide    Up/down setting    Q/E value    R before    Enter after    Esc back");
    }

    std::unique_ptr<Viewer> viewer;
  }

  void Init(rex::ui::ImGuiDrawer *drawer, rex::ui::ImmediateDrawer *immediate, std::function<bool()> busy)
  {
    if (drawer && immediate) viewer = std::make_unique<Viewer>(drawer, *immediate, std::move(busy));
  }

  void Shutdown()
  {
    viewer.reset();
    result.reset();
  }

  bool Active() { return active.load(); }

  void OnSwap()
  {
    if (Active()) swaps.fetch_add(1, std::memory_order_relaxed);
  }

  void Open(Session &session, uint32_t scene, std::optional<size_t> last_selection)
  {
    if (Active()) return;
    std::vector<Option> options;
    size_t initial = 0;
    const auto provider = rex::cvar::GetFlagByName("native_temporal_upscaler");
    for (const auto i : session.Page("Graphics"))
    {
      const auto &e = session.At(i);
      const auto &key = e.row.key;
      const bool mode = key == "native_scene_upscale";
      const bool temporal = mode || key == "native_temporal_upscaler";
      if (!temporal && key != "anisotropic_override" && key != "pdz_far_lighting" &&
          key != "pdz_light_draw_distance") continue;
      // Compare exactly one option against the live scene. A provider that
      // is only staged in the draft cannot render a mode comparison yet.
      if ((mode && provider == "off") || !session.Enabled(i) || e.Restart() || e.row.choices.size() < 2)
        continue;
      Option o{i, key, e.row.label, e.row.choices, 0, session.ValueIndex(i), temporal};
      for (auto &choice : o.choices) choice.value = Unquote(choice.value);
      const auto live = rex::cvar::GetFlagByName(key);
      const auto before = std::ranges::find(o.choices, live, &Choice::value);
      if (before == o.choices.end()) continue;
      o.before = size_t(before - o.choices.begin());
      if (o.before == o.after) o.after = Alternative(o);
      if (last_selection == i || (!last_selection && key == "anisotropic_override"))
        initial = options.size();
      options.push_back(std::move(o));
    }
    if (!viewer || options.empty())
    {
      session.Message("No graphics comparisons available.");
      return;
    }
    result.reset();
    viewer->Begin(scene, std::move(options), initial);
  }

  void Consume(Session &session, uint32_t scene)
  {
    if (Active() || !result) return;
    const auto selection = std::move(*result);
    result.reset();
    if (scene != selection.scene || selection.entry >= session.Entries().size() ||
        session.At(selection.entry).row.key != selection.key) return;
    if (session.ValueIndex(selection.entry) != selection.value)
      session.Select(selection.entry, selection.value);
    session.Message("Comparison finished. Select Apply to save changes.");
  }
}
