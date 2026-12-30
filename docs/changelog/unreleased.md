# Unreleased

- `malvado run --watch` now preserves the native window and host process for
  compatible desktop windowed Lua restarts. Each generation still receives a
  fresh Lua VM, context, process identities and resources. User-adjusted window
  geometry is preserved when the authored size is unchanged. Incompatible
  window modes and blocked or failed retirement use the bounded full process
  restart workflow. Headless, native, ordinary-run and export behavior is
  unchanged. Focus remains subject to the operating system and window manager.
