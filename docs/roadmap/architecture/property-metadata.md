# Process property metadata

Status: future proposal. This document proposes optional descriptions for
game-defined process fields. It does not add reflection or change the current
process API. The native engine remains authoritative for built-in properties.

## Purpose and boundary

An inspector or scene tool can show useful game-specific values when a game
opts in to describing them. Metadata may describe a field's name, type, label,
default, valid range, and whether it is editable or read-only. It can also
indicate whether a value may be serialized into an authored document. Keep
these concerns explicit; a display label alone does not grant permission to
write or save a value.

Built-in properties such as process identity, status, transform and ownership
remain defined and validated by the native engine. Metadata must not shadow
their names or replace their native getters, setters, lifecycle rules or
read-only constraints. Custom fields may remain owned by the language or
application. A descriptor gives tools a safe, typed route to inspect or update
an opted-in field; it does not expose arbitrary object memory.

## Candidate descriptor information

An opted-in descriptor could specify:

- stable field name and optional display name/help text;
- a small explicit value type, such as boolean, integer, number, string, or a
  validated resource reference;
- a default and optional range or enumerated choices;
- editable/read-only behavior and validation rules;
- whether the field is allowed in authored scene data and how it is encoded;
- an optional registered factory or definition key for constructing a process.

The supported value set, default semantics, descriptor lifetime and factory
registration rules need a bounded design before implementation. Ranges and
types must be checked before changing process state. Unknown fields, invalid
types and out-of-range values should fail without partial writes. Read-only
fields must reject edits even if a client sends a write request directly.

Serialization is opt-in and separate from inspection. Do not serialize
coroutines, pointers, closures, arbitrary tables, Rust object layouts or C
memory. A field that is not explicitly marked serializable stays out of saved
scene data. Resource values need a stable resource identity and normal asset
validation, not a process-local address.

## Language interfaces

Use each language's idioms over a shared native validation and lifecycle
contract. C may use explicit typed registration and access functions; Lua may
use a registration table or helper; Rust may use typed descriptors and checked
accessors. These are options to compare, not selected signatures. No language
must emulate another language's syntax.

Do not add arbitrary VM reflection, raw memory access, unrestricted Lua
getters, or a generic pointer-to-field facility. Tool snapshots should copy
declared values at a safe point and must not run game code or access a Lua VM
from an inspector thread. A C/Lua/Rust implementation must validate the same
types and permission rules.

## Relationship to live editing and scenes

This proposal coordinates with [E6 custom property descriptors](../tools/live-editing.md#e6-custom-property-descriptors)
and the canonical [scenes and prefabs proposal](../assets/scenes-and-prefabs.md).
E1 built-in property editing does not depend on custom metadata. A selected
scene workflow may justify bringing a small descriptor set forward, but the
scene format must not require every game to register metadata.

Acceptance should cover default values, valid and invalid ranges, edit/read-only
permissions, serialization opt-in, resource validation, process cleanup and
stale identity rejection in C, Lua and Rust where supported. Add external
inspection tests only after the runtime protocol defines safe commands and
snapshots. Promotion requires a real game case and clear maintenance ownership
for the descriptor type set and compatibility rules.
