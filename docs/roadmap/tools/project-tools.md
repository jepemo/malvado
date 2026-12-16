# Project tools

See [persistence](../persistence.md) for how a portable project ID can identify the game's saved data independently of project paths and export locations.

Status: active implementation proposal. Current `malvado.toml` behavior is
specified in the [project manifest reference](../../development/project-manifest.md).
The CLI reference describes current commands, not proposed work.

## Milestones

### PM1 — manifest and project selection (implemented in part)

Deliver the optional `malvado.toml` contract: schema version, typed fields,
strict unknown-key rejection, path validation, language selection, Lua entry,
startup defaults, and export metadata. Example: a Lua game in `game/start.lua`
selects `project.entry = "game/start.lua"`, while an explicit
`malvado run game/test.lua` continues to run that exact script. Manifest
settings apply as startup defaults; code overrides them, and explicit CLI log
level overrides manifest logging. Validate malformed fields and ambiguous
Lua/native layouts before launch.

The implemented identity query exposes optional project name, version and ID
to Lua, C and Rust. Managed default constructors receive the launch-time
snapshot; explicit native identity constructors override discovery. Standalone
executables do not search for manifests or infer Cargo/engine metadata. Watched
runs keep their resolved snapshot until restart. See the canonical
[manifest reference](../../development/project-manifest.md).

Dependencies: shared field validation in the host CLI and runtime packet
consumers; export filtering and private sidecar readers. Compatibility:
optional manifests preserve existing no-manifest defaults; schema version 1
is rejected if unsupported rather than guessed. Unresolved: whether future
manifest versions need a migration tool. Acceptance: tests cover each field's
type/range, unknown keys, unsafe/missing/symlink paths, both Lua start forms,
precedence, language conflicts, and desktop/Android metadata and file payloads.

### PM2 — project-aware checks and diagnostics (partly implemented)

Make `check` validate the selected Lua entry and make `doctor` report relevant
project and SDK readiness without launching a game. Example: `malvado check .`
checks the configured entry; `malvado doctor .` reports configuration issues
separately from runtime failures. Keep parse/validation diagnostics at
discovery time, Lua execution diagnostics at runtime, and export diagnostics at
packaging time; one class must not mask another.

Dependencies: PM1 discovery and stable diagnostic categories. Compatibility:
existing command exit codes and error streams should remain stable unless
documented. Unresolved: whether doctor output needs a machine-readable format.
Acceptance: test valid and invalid manifests, missing SDKs, check-only behavior,
and verify doctor never starts game code. `watch` is not currently a command;
its future scope and whether it watches source, assets, or manifest changes
remain open.

### PM3 — templates and listing

Add a small set of useful starter templates and a way to list them. Example:
`malvado new --template lua-platformer game` creates a manifest, entry, and
small licensed assets. Keep templates minimal and disclose all asset licenses.

Dependencies: PM1 schema and template inventory. Compatibility: preserve the
existing default starter and never overwrite user files. Unresolved: template
catalog format and whether third-party assets are bundled or fetched.
Acceptance: each template can be created in an empty directory, built or run
where supported, and its assets have recorded licenses.

### PM4 — SDK selection and target readiness

Support explicit SDK selection and installation only after defining trusted
version and target checks. Example: an export request for Android arm64 checks
the SDK identity, target, checksum, and required host tools before selecting
the runtime.

Dependencies: SDK metadata and platform/export support matrix. Compatibility:
do not make host Rust CLI tools a runtime build dependency. Unresolved:
download source, trust roots, offline behavior, and supported target matrix.
Acceptance: valid, wrong-version, wrong-target, corrupt-checksum, missing-tool,
relocated-SDK, and offline cases have automated coverage.

### PM5 — structured tooling integration

Offer stable structured CLI results and optional editor/asset-tool integration
only when a consumer needs them. Example: the [graphical workshop](gui.md)
invokes the same validation and packaging logic and receives structured errors
without parsing human text. External asset commands remain optional; follow the
[external tool integration proposal](external-tool-integration.md).

Dependencies: stable PM1/PM2 diagnostics and a named consumer. Compatibility:
human CLI output remains useful and scripts must have a documented result
version. Unresolved: JSON versus another protocol, and whether editor metadata
belongs in this project or external tools. Acceptance: a consumer fixture uses
the structured result, malformed requests fail clearly, and no external tool
is required for ordinary games.

## Exploratory questions

- **Configuration introspection:** should `malvado config show` print effective
  settings and their source (default, manifest, CLI, or game code)? Agree on
  secret handling and whether this is a snapshot or live runtime view.
- **Schema publication:** should the TOML schema be shipped for editor
  completion? Define how schema versions track the strict parser and test the
  published schema against accepted and rejected examples.
- **Version compatibility:** decide whether only exact schema versions are
  accepted or whether compatible minor revisions are possible. Never silently
  ignore unknown keys or reinterpret values.
- **Namespaced settings:** consider language/tool-specific tables only for a
  verified need. Define ownership and unknown-key validation so tools do not
  create conflicting settings.
- **Local overrides:** consider ignored per-developer settings for paths or
  tooling. Define precedence, export exclusion, and safeguards against
  machine-specific values leaking into packages.

These questions are proposals, not current behavior. Start with one real
project and test invalid configuration, paths, installed and relocated SDKs,
and exports on selected targets.

The [authoring CLI architecture](../../development/authoring-cli.md) describes
the host tool and its native runtime boundary.
