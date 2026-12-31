# Unreleased

- `malvado run --watch` now preserves the native window and host process for
  compatible desktop windowed Lua restarts. Each generation still receives a
  fresh Lua VM, context, process identities and resources. User-adjusted window
  geometry is preserved when the authored size is unchanged. Manifest and CLI
  borderless/fullscreen modes and blocked retirement use the bounded full
  process restart workflow. Lua `mv.start` mode options are discovered after
  top-level code runs, so supported desktop mode changes are applied to the
  retained native window in the same contained host without replaying top-level
  code. The companion restores saved windowed placement before it applies a
  changed authored size. Headless, native, ordinary-run and export behavior is
  unchanged. Focus remains subject to the operating system and window manager.
