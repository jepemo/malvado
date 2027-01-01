# Unreleased

- `malvado run --watch=assets` adds an opt-in graphical desktop Lua workflow
  that reloads supported simple file-backed PNGs in place. Processes, their
  state, audio, image handles and the native window stay live. Invalid or
  unsupported replacements keep the old image and report a diagnostic. Plain
  `--watch` keeps its existing restart behavior.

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
