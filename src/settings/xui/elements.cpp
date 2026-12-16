#include "api.h"

#include <algorithm>
#include <rex/ppc/stack.h>
#include "../../guest_memory.h"

REX_EXTERN(sub_82776858); // XuiCreateObject
REX_EXTERN(sub_827768C8); // XuiDestroyObject
REX_EXTERN(sub_8277A658); // XuiElementAddChild
REX_EXTERN(sub_8277A768); // first child
REX_EXTERN(sub_8277A858); // next sibling
REX_EXTERN(sub_8277A6F0); // parent
REX_EXTERN(sub_8277EB10); // initialize dynamically created element
REX_EXTERN(sub_82779A50); // class instance from generation-checked handle
REX_EXTERN(sub_8276C0F8); // internal render object -> handle
REX_EXTERN(sub_82779D88); // user focus
REX_EXTERN(sub_8277F5C8); // set user focus

namespace pc_settings::xui
{
  uint32_t Api::Create(const std::string &class_name)
  {
    frame.ctx.r1.u32 = stack_;
    guest::Store32(base, out_, 0);
    frame.ctx.r3.u64 = Wide(class_name);
    frame.ctx.r4.u64 = out_;
    Call(sub_82776858);
    frame.ctx.r1.u32 = stack_;
    return int32_t(frame.ctx.r3.u32) < 0 ? 0 : guest::Load32(base, out_);
  }

  bool Api::Add(uint32_t parent, uint32_t child)
  {
    frame.ctx.r3.u64 = parent;
    frame.ctx.r4.u64 = child;
    Call(sub_8277A658);
    if (int32_t(frame.ctx.r3.u32) < 0) return false;
    frame.ctx.r3.u64 = child;
    frame.ctx.r4.u64 = 0;
    Call(sub_8277EB10);
    return int32_t(frame.ctx.r3.u32) >= 0;
  }

  void Api::Destroy(uint32_t handle)
  {
    frame.ctx.r3.u64 = handle;
    Call(sub_827768C8);
  }

  uint32_t Api::Object(uint32_t handle)
  {
    frame.ctx.r3.u64 = handle;
    frame.ctx.r4.u64 = guest::Load32(base, 0x82D356C4);
    Call(sub_82779A50);
    return frame.ctx.r3.u32;
  }

  uint32_t Api::Parent(uint32_t handle)
  {
    guest::Store32(base, out_, 0);
    frame.ctx.r3.u64 = handle;
    frame.ctx.r4.u64 = out_;
    Call(sub_8277A6F0);
    return int32_t(frame.ctx.r3.u32) < 0 ? 0 : guest::Load32(base, out_);
  }

  uint32_t Api::Handle(uint32_t object)
  {
    frame.ctx.r3.u64 = object;
    Call(sub_8276C0F8);
    return frame.ctx.r3.u32;
  }

  uint32_t Api::Focus(uint32_t user)
  {
    frame.ctx.r3.u64 = user;
    Call(sub_82779D88);
    return frame.ctx.r3.u32;
  }

  bool Api::Focus(uint32_t handle, uint32_t user)
  {
    frame.ctx.r3.u64 = handle;
    frame.ctx.r4.u64 = user;
    frame.ctx.r5.u64 = 0;
    Call(sub_8277F5C8);
    return int32_t(frame.ctx.r3.u32) >= 0;
  }

  std::vector<uint32_t> Api::Children(uint32_t parent)
  {
    std::vector<uint32_t> children;
    auto next = [&](uint32_t handle, bool first)
    {
      guest::Store32(base, out_, 0);
      frame.ctx.r3.u64 = handle;
      frame.ctx.r4.u64 = out_;
      if (first) Call(sub_8277A768);
      else Call(sub_8277A858);
      return int32_t(frame.ctx.r3.u32) < 0 ? 0 : guest::Load32(base, out_);
    };
    for (uint32_t child = next(parent, true); child && children.size() < 128; child = next(child, false))
    {
      if (std::ranges::find(children, child) != children.end()) break;
      children.push_back(child);
    }
    return children;
  }

  std::vector<uint32_t> Api::Tree(uint32_t root)
  {
    std::vector<uint32_t> tree{root};
    for (size_t i = 0; i < tree.size() && tree.size() < 1024; ++i)
      for (auto child : Children(tree[i]))
        if (std::ranges::find(tree, child) == tree.end()) tree.push_back(child);
    return tree;
  }

  void Api::Style(uint32_t from, uint32_t to)
  {
    const char *properties[] = {"Visual", "Width", "Height", "Anchor", "Pivot", "Scale",
        "Opacity", "ClipChildren", "BlendMode", "ColorWriteFlags", "Tab", "PressKey",
        "StayVisible", "SrcTransIndex", "DestTransIndex"};
    for (const char *property : properties) Copy(from, to, property);
    Boolean(to, "Show", true);
  }
}
