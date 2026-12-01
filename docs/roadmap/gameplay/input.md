# Input actions and contexts

Status: future proposal; coordinate with pending issue #42, particularly its
I4 action/rebinding milestone. Do not treat this proposal as expanding that
issue's approved scope.

An action layer could let a platformer ask whether `jump` was pressed instead
of checking a particular key. A provisional sketch is
`input.pressed("jump")`; it is not a current API. Consider actions, analog
axes, rebinding, contexts, device-aware prompts, and controller disconnects.
Keep raw input available for simple games.

Raw device codes are simpler and explicit; action maps improve portability but
need conflict rules, persistence, and UI. Open questions include per-process
versus per-game maps, context priority, simultaneous devices, dead zones,
localization of prompts, and C/Lua/Rust parity. Test rebinding, focus loss,
device removal, and headless behavior. See also the
[external tool integration](../tools/external-tool-integration.md) proposal
for editor support; no editor is required.
