# Godot + Streamline Module - Build Instructions

Reference document for Claude Code agent sessions. Godot 4.4.1-stable with custom `modules/streamline/` (NVIDIA Streamline SDK integration for DLSS, Reflex, Frame Generation).

---

## Prerequisites

- **MSVC**: Visual Studio 2022 Community (`cl.exe` on PATH via VS Developer prompt)
- **Python 3.13+**: Available at `C:\Users\Gagan\AppData\Local\Microsoft\WindowsApps\python.exe`
- **SCons**: Installed via pip (`python -m pip install scons`). Not on PATH - invoke as `python -m SCons`
- **Streamline SDK**: Located at `C:\Users\Gagan\repos\Streamline` (must have `include/` subdirectory)
- **Vulkan SDK**: `C:\VulkanSDK\1.4.309.0`

## Build Command

```bash
cd "C:\Users\Gagan\repos\godot"
PATH="/c/Program Files/Microsoft Visual Studio/2022/Community/VC/Tools/MSVC/14.42.34433/bin/HostX64/x64:$PATH" \
  python -m SCons platform=windows -j$(nproc)
```

### Why the PATH override?

MSYS2/Git Bash has `/usr/bin/link` (a hard-link utility) which shadows MSVC's `link.exe` linker. Prepending the MSVC bin directory ensures the correct linker is found first. Without this, compilation succeeds but linking fails with `link: extra operand '/INCREMENTAL:NO'`.

## Output

- `bin/godot.windows.editor.x86_64.exe` (~141 MB) - Godot editor
- `bin/godot.windows.editor.x86_64.console.exe` (~294 KB) - Console launcher

---

## Streamline Module Files

```
modules/streamline/
  SCsub                         # Build script
  config.py                     # Module config (Windows + Vulkan only)
  register_types.cpp/.h         # Module registration
  streamline_manager.cpp/.h     # GDScript-exposed singleton (DLSS/Reflex settings)
  streamline_vulkan_hooks.cpp/.h # VulkanHooks implementation (interposer loading, proxy routing)
  streamline_reflex.cpp/.h      # Reflex PCL marker placement in main loop
  streamline_resource_tagger.cpp/.h # Tags depth/motion/color buffers for DLSS
  doc_classes/                   # XML class docs
```

## Modified Engine Files

Four existing Godot files are modified (all changes gated by `#ifdef MODULE_STREAMLINE_ENABLED`):

1. **`main/main.cpp`** - Reflex/PCL frame markers in `Main::iteration()`
2. **`drivers/vulkan/rendering_context_driver_vulkan.cpp`** - Proxy routing for `vkDestroySurfaceKHR`
3. **`drivers/vulkan/rendering_device_driver_vulkan.cpp`** - Swapchain function pointer overrides for DLSS-FG
4. **`platform/windows/rendering_context_driver_vulkan_windows.cpp`** - Proxy routing for `vkCreateWin32SurfaceKHR`

---

## Build Fixes Applied (and Why)

### 1. SCsub: `import os` ordering

**File**: `modules/streamline/SCsub`
**Problem**: `os.environ.get()` was called on line 10, but `import os` was on line 15.
**Fix**: Moved `import os` to the top of the file, before any `os.*` usage.

### 2. `main/main.cpp`: Include ordering for `modules_enabled.gen.h`

**File**: `main/main.cpp`
**Problem**: The `#ifdef MODULE_STREAMLINE_ENABLED` guard wrapping `#include "modules/streamline/streamline_reflex.h"` was at line 62, but `modules/modules_enabled.gen.h` (which defines `MODULE_STREAMLINE_ENABLED`) wasn't included until line 129. The header was never included, so `StreamlineReflex` was undefined when used later.
**Fix**: Moved the streamline include block to after `#include "modules/modules_enabled.gen.h"` (after line 129).

### 3. Driver files: Missing `modules_enabled.gen.h` include

**Files**: `drivers/vulkan/rendering_context_driver_vulkan.cpp`, `drivers/vulkan/rendering_device_driver_vulkan.cpp`, `platform/windows/rendering_context_driver_vulkan_windows.cpp`
**Problem**: These files use `#ifdef MODULE_STREAMLINE_ENABLED` but never include `modules_enabled.gen.h`. The define only exists in that generated header (not as a compiler flag).
**Fix**: Added `#include "modules/modules_enabled.gen.h"` before each `#ifdef MODULE_STREAMLINE_ENABLED` block.

### 4. Function pointer types: `PFN_sl*` vs `PFun_sl*`

**File**: `modules/streamline/streamline_vulkan_hooks.cpp`
**Problem**: The code declared function pointers as `PFN_slInit *`, `PFN_slShutdown *`, etc. The Streamline SDK defines these as `PFun_slInit`, `PFun_slShutdown` (note: `PFun`, not `PFN`). These are `using` aliases for function types (not function pointer types), so `PFun_slInit *` is the correct function pointer type.
**Fix**: Renamed all `PFN_sl*` to `PFun_sl*` in both declarations and `reinterpret_cast<>` expressions.

### 5. Missing Windows headers for WinVerifyTrust

**File**: `modules/streamline/streamline_vulkan_hooks.cpp`
**Problem**: `WinVerifyTrust()`, `WINTRUST_DATA`, `WTD_UI_NONE`, `WINTRUST_ACTION_GENERIC_VERIFY_V2`, etc. require `<wintrust.h>` and `<softpub.h>`. Only `<wincrypt.h>` was included.
**Fix**: Added `#include <wintrust.h>` and `#include <softpub.h>`.

### 6. `INVALID_HANDLE_VALUE` to `HWND` cast

**File**: `modules/streamline/streamline_vulkan_hooks.cpp`
**Problem**: `WinVerifyTrust()` takes `HWND` as first arg, but `INVALID_HANDLE_VALUE` is `HANDLE` (void*). MSVC C++ doesn't implicitly convert `void*` to `HWND`.
**Fix**: Cast to `(HWND)INVALID_HANDLE_VALUE`.

### 7. `char16_t*` to `std::wstring` conversion

**File**: `modules/streamline/streamline_vulkan_hooks.cpp`
**Problem**: Godot's `String::utf16().get_data()` returns `const char16_t*`. On MSVC, `wchar_t` is 16-bit but is a distinct type from `char16_t`, so `std::wstring` won't accept it directly.
**Fix**: Added explicit cast: `(const wchar_t *)String(exe_dir).utf16().get_data()`.

### 8. Windows `<windows.h>` macro pollution

**Files**: `streamline_reflex.cpp`, `streamline_resource_tagger.cpp`, `streamline_vulkan_hooks.cpp`
**Problem**: `streamline_vulkan_hooks.h` includes `<windows.h>`, which defines hundreds of macros. When other `.cpp` files include this header before Godot headers (like `streamline_manager.h` -> `core/object/class_db.h` -> `core/object/object.h`), the macros break Godot's class definitions. Errors like `'is_edited': modifiers not allowed on nonmember functions` indicate the class body was corrupted by macro expansion.
**Fix**: Reordered includes in all three `.cpp` files so that **Godot headers are always included before** `streamline_vulkan_hooks.h` (which brings in `<windows.h>`).

### 9. `MemoryBarrier` Windows macro vs Godot type

**File**: `modules/streamline/streamline_vulkan_hooks.h`
**Problem**: `<windows.h>` defines `MemoryBarrier` as a compiler intrinsic (`__faststorefence`). Godot has a `MemoryBarrier` struct used as a template parameter in `VectorView<MemoryBarrier>` in `rendering_device_driver_vulkan.cpp`. The macro replaces the type name, causing `VectorView<__faststorefence>` which is invalid.
**Fix**: Added `#undef MemoryBarrier` immediately after `#include <windows.h>` in the header.

### 10. Wrong `RenderSceneBuffersRD` API calls

**File**: `modules/streamline/streamline_resource_tagger.cpp`
**Problem 1**: `get_velocity_texture()` doesn't exist. `_get_velocity_texture()` exists but is private.
**Fix**: Use the public API: `p_buffers->has_velocity_buffer(false) ? p_buffers->get_velocity_buffer(false) : RID()`

**Problem 2**: `get_texture()` requires two `StringName` arguments (context + texture name), not zero.
**Fix**: Use `get_upscaled_texture()` which returns the full-resolution output texture (what DLSS scaling output needs).

---

## Key Rules for Streamline Module Development

1. **Include order matters**: Always include Godot headers BEFORE `streamline_vulkan_hooks.h` (or any header that pulls in `<windows.h>`)
2. **`modules_enabled.gen.h` is required**: Any file using `#ifdef MODULE_STREAMLINE_ENABLED` must include `modules/modules_enabled.gen.h` first
3. **Streamline SDK naming**: Function type aliases are `PFun_sl*` (not `PFN_sl*`). They are function types, so add `*` for pointers
4. **`#undef MemoryBarrier`**: Always undef after `<windows.h>` when the header will be visible to Godot engine code
5. **String conversion**: Godot `char16_t*` needs `(const wchar_t*)` cast for Windows wide-string APIs
6. **RenderSceneBuffersRD**: Use public methods only - `get_velocity_buffer(false)`, `get_upscaled_texture()`, `get_depth_texture()`, `get_internal_texture()`
