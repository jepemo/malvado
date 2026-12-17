# Malvado Contribution Instructions

## 1. Project principles

Malvado is a game engine inspired by DIV Games Studio. It uses a C core with first-class language APIs.

Follow these principles:

- **Simplicity first.** Make game development easy. Prefer small, clear APIs over complex abstractions.
- **Developer experience matters.** Keep common tasks short and intuitive. Prefer useful defaults and explicit behavior.
- **One engine, three languages.** C, Lua, and Rust are first-class APIs over the same core behavior and process scheduler. Identify unavailable capabilities explicitly.
- **Explicit behavior.** Define ownership, lifetime, errors, and side effects. Avoid hidden state and surprising behavior.
- **Maintainability over cleverness.** Prefer code that is easy to read, test, debug, and extend.
- **No speculative complexity.** Do not introduce features, dependencies, or abstractions for hypothetical future requirements.

Preserve the process-based programming model that defines Malvado. Do not introduce a second scheduler or a different process model without an explicit design decision.

## 2. Architecture and API design

- Keep the core usable without Lua or a graphics backend.
- Build the native host authoring CLI from `tools/cli/`. Keep the engine,
  native companion and game launchers in C. C-only and cross-compiled
  runtime builds must not require the host Rust CLI.
- Keep platform-specific code separate from the core when this has a clear purpose.
- Avoid duplicate implementations of the same behavior in C, Lua, and Rust.
- Follow the existing architecture and documented contracts.
- Prefer composition and small, focused components over large, tightly coupled subsystems.
- Do not expose internal implementation details through public APIs unless necessary.
- Teach the engine through progressive disclosure: keep the common path small, then introduce advanced layers only when a game needs them.
- Preserve the process as the primary game identity and unit of behavior, scheduling, lifetime, ownership and messaging. Do not add an ECS or a second scheduler.
- Keep scheduler code independent of optional capability implementations. Route capability state and cleanup through context-owned services at the existing lifecycle safe points; the standard context may compose those services without changing the public facade.
- Preserve the installed C composition boundaries: `Malvado::process` and `Malvado::process_graphics` (which transitively uses process) are selective archives; `Malvado::core` is the self-contained standard composition. Do not mix overlapping archives in one executable. The process graphics group is graphics, animation and collision, not drawing, text, cameras or raylib. Keep build/link availability, runtime context capability and language binding availability distinct.
- Keep capabilities such as 2D/3D graphics, audio and physics optional where the architecture and platform support it. Build availability, runtime activation and language imports are separate concerns.
- Keep code-first games complete without a mandatory compiler, editor, scene format or GUI. Prefer idiomatic C, Lua and Rust APIs over identical syntax.
- Integrate with existing project formats and tools when they fit. Reinvent them only when a verified gap requires it.
- Design APIs and service boundaries for safe concurrency, but add parallel execution only when measured workloads justify its cost and ordering, ownership and platform behavior are defined.
- Validate architecture against real arcade, Mode 9 and adventure game designs, including their tests and lifecycle needs.
- Keep proposals separate from contracts. Promote a proposal only with evidence, an owner, bounded acceptance tests and clear maintenance expectations.

For public API changes:

- Choose clear and consistent names.
- Define parameters, return values, errors, and edge cases.
- Define ownership and cleanup rules when applicable.
- Consider C, Lua, and Rust behavior together.
- Update relevant documentation, examples, and tests.
- Preserve established behavior unless the change explicitly revises its contract.

Treat approved specifications as contracts. Treat experimental designs and proposals as non-binding until a decision is recorded.

When an architectural decision is unresolved, explain the trade-offs before introducing a public contract or a difficult-to-reverse design.

### Lua API design guidelines

The canonical Lua gameplay API is simple and procedural, in the accessible
style of DIV Games Studio. Keep functions usable as `operation(object, ...)`
and `mv.operation(object, ...)`, with or without `import_globals()`.

A managed handle can also support method syntax when the operation belongs to
it. For example, `camera_move(camera, 10, 20)` and `camera:move(10, 20)` run
the same operation. Methods are optional, never mandatory. See the
[instance methods reference](docs/api/lua-instance-methods.md).

- Consider method parity during design for a new handle operation, and deliver
  it in phases. Do not add a method for a table, numeric ID, global service,
  constructor or ordinary options argument. A first-argument table is not
  always an object. Do not add metatables only to create method syntax.
- Method and procedural forms must share one implementation and the same
  arguments (after the receiver), return values, validation, errors, side
  effects, ownership and lifetime. Do not duplicate gameplay logic or add a
  second object model. Keep the procedural return value; do not return `self`
  for chaining.
- A process handle is special. It has built-in properties and custom fields.
  Keep field access, custom names, handle validation and dead-process
  behavior. Do not add a method name that collides with a built-in property,
  such as `status`.

Use positional parameters for one or two obvious, required values, as in
`rand(min, max)` or `set_window_size(width, height)`. Use one named options
table for several fields, optional choices or otherwise unclear arguments.
Keep keys consistent across similar APIs, and validate unknown fields and
types. Choose useful defaults, but avoid silent or ambiguous behavior. Require actual
Lua types, validate arity and options before changing state, and preserve each
operation's numeric precision and nil behavior. Add overloads, aliases, or
options objects only when a specific use case requires them. See the
[Lua API conventions](docs/api/lua-processes.md#lua-api-conventions) for units,
defaults, result shapes, and state scope.

Expose named public constants for closed sets of symbolic values that games use.
Keep compatible literal values valid. Give related operations the same
presentation options when their results have different lifetimes.

Use natural Lua returns: booleans for predicates, `nil` for documented
not-found cases, multiple values for small tuples and managed handles for
long-lived resources. State what is per-process, per-game, per-resource,
per-playback, per-tick or global. Use input constants such as `KEY_SPACE` in
examples instead of literal names.

Prefer Lua idioms. Do not wrap every standard-library function. Add a
convenience function only when it clearly helps game programming or API
consistency, and never create duplicate state. Keep the C core, scheduler and
process model single. Expose idiomatic C, Lua and Rust APIs; do not require
identical names or object syntax. Keep the module and global-import APIs
equal. Confirm ownership, GC, destruction, shutdown, context restrictions,
headless behavior, process lifetime and error paths before you add a public
operation. Treat an approved, implemented contract as the source of truth,
and discuss a conflict instead of silently breaking it.

Before you ship a new or changed Lua function, check:

1. **Purpose:** Does Lua or the current API already solve this?
2. **Shape:** Clear name; positional or named options; sensible defaults; no
   needless aliases or overloads.
3. **Ownership:** Is the first argument a real handle? If yes, consider an
   optional method. If no, keep the function procedural.
4. **Semantics:** Arguments, units, ranges, returns, error and not-found
   behavior, time, lifetime and shared state.
5. **Consistency:** Similar APIs, C/Rust parity, namespaces, module imports,
   global imports and constants.
6. **Verification:** Tests (invalid arguments, cleanup, headless), LuaLS
   annotations, `docs/api/` guides, the website reference, examples and
   migration notes when needed.

Keep this checklist short. It is guidance, not a new approval gate.

### Rust gameplay API design guidelines

- Teach ordinary named async functions and `frame().await` first. Let each
  process own its state. Capture spawn parameters in a closure or move an owned
  struct into its async run method.
- Give common operations simple defaults. Use `spawn` for those defaults and
  `spawn_with` for explicit options. Keep examples short and runnable.
- Delegate process properties, collision, resources, and scheduling to checked
  native operations. Preserve owner-thread access and native cancellation.
- Use the managed runner in introductory windowed games. Keep manual ticks,
  explicit platform services, handles, and headless use available.
- Introduce extra declaration syntax only after a concrete use case and
  a reviewed design. Keep the ordinary Rust entry points available.

### Compatibility policy

Malvado 2.0 is not backward compatible with Malvado 1.0.

- Do not preserve old APIs, compatibility shims, or behavior only for 1.0 compatibility.
- Reuse historical Lua names or behavior when they improve the 2.0 API.
- Treat the C API as a new API.
- Breaking API changes within 2.x remain allowed until the owner explicitly requests a compatibility freeze. Explain and test each approved change, update documentation and migration notes, and keep native ABI/SDK mismatch detection correct.
- Evaluate interoperability with external formats separately from API compatibility.

## 3. Code conventions

- Follow the [C style guide](docs/development/c-style.md).
- Follow established conventions in surrounding Lua and other project files.
- Use descriptive names and small functions with clear responsibilities.
- Keep changes focused. Avoid unrelated refactoring and formatting changes.
- Avoid unnecessary dependencies and abstractions.
- Do not modify third-party source code or notices unless the task explicitly requires it.

### License headers

Start each Malvado-owned C source and header file with the complete ASCII logo header, attribution, and SPDX license identifier, as in `src/main.c`.

Preserve third-party licenses, notices, and attribution.

## 4. Documentation and examples

Write documentation, README files, examples, and code comments in English.

### Public API documentation

Adding, changing, renaming, or removing a public function, constant, property,
type, or observable contract is incomplete until you update all affected
documentation, examples, and metadata in the same change.

- Update the public reference, the applicable language binding docs, the
  canonical public inventories, and any generated metadata and editor
  definitions, such as LuaLS. Document exact signatures, including supported
  procedural and method forms, and explain purpose, types, units, defaults,
  returns, and errors.
- Add or update complete runnable Lua examples and their setup, assets, and
  fixtures where the API is available in Lua. Use idiomatic current public
  APIs, named constants where available, and documented defaults. Keep affected
  C and Rust examples accurate and identify language limits.
- Update affected guides, tutorials, gallery entries, links, and tests. Correct
  any diagram or playground the change makes misleading. Keep public behavior
  separate from internal contracts. Present only implemented behavior as
  available.
- Build the affected documentation, check its links, and run the affected
  examples with their documented setup. Check the expected behavior and report
  any verification limit.
- When you add, rename, or remove a download in `docs/website/scripts/examples.mjs`,
  update its check in `tests/docs_examples.py` in the same change. Match every
  published ID, include its assets, and choose the headless, windowed, tutorial,
  or recipe checks as applicable. Build the site and run the documentation CI
  example command against the generated downloads. Check the advertised behavior
  and report any graphical limits. A site build or `mise run test-docs` alone
  does not check download coverage.

Use the [writing guide](docs/development/api-documentation.md) and
[templates](docs/development/documentation-templates.md).

### Changelog and migration

For each user-visible change, update [the unreleased notes](docs/changelog/unreleased.md)
in the same change as the implementation, tests, and documentation. Explain
what changed, why it matters, and which languages or platforms are affected.
Mark deprecations, removals, and breaking changes explicitly. Give verified
upgrade steps. Describe implemented behavior in clear English for game
developers. Omit internal-only work and keep the changelog free of commit logs.

Use the [writing guide](docs/development/api-documentation.md#write-release-notes)
and [release note template](docs/development/release-notes-template.md).

### Writing style

Follow ASD-STE100 Simplified Technical English principles:

- Use short, direct sentences.
- Give each sentence a clear purpose.
- Use consistent technical terms.
- Avoid unnecessary jargon and ambiguous language.
- Preserve code identifiers, proper names, and quoted source material.

Make user-facing documentation friendly, welcoming, and easy to follow.

- Explain what a feature does and when to use it.
- Prefer practical, runnable examples over long explanations.
- Show the simplest useful example first.
- Explain important limitations and error behavior.
- Keep documentation concise without omitting useful information.

Use the original root `README.md` as a reference for its approachable, example-led style.

Keep documentation and examples consistent with the implemented API. Do not present planned features as available.
Keep current behavior, guarantees, limits and design decisions in the guide that
covers them. Use the source for implementation details and Git history for
completed implementation reports.

When a project manifest or other configuration is documented, maintain one
canonical reference for its schema, validation, precedence, scope and export
behavior. Link to it from command, SDK, getting-started and language guides;
do not copy competing summaries that can drift. Roadmaps may describe future
proposals, but must label them separately from implemented behavior.

### Example policy

- Keep examples self-contained. Resolve game assets independently of the
  repository root and the caller’s working directory.
- Keep public runnable examples under the root `examples/` directory. Keep language bindings, verification fixtures, and benchmark tools in their own components.
- Organize the selected teaching catalog by topic. Each selected example must have aligned C, Lua, and Rust versions with the same learning objective, observable behavior, controls, and assets where applicable.
- Use the idiomatic API of each language. Alignment does not require identical source structure or extra API styles.
- Keep examples simple, clear, small, and minimal. Feature examples teach one main concept. A few small minigames show how concepts work together.
- In Lua examples, keep single-statement anonymous functions and small tables compact when readable. Expand multi-statement functions, control blocks, and complex tables. Use line length as a readability guide, not a hard limit.
- Write useful English comments that explain intent, process timing, ownership, and cleanup where needed. Avoid comments that only repeat the code.
- Give each example one shared README with the objective, language entry points, requirements, commands, expected behavior, controls, and asset licenses. Share assets without keeping divergent copies.
- Verify the aligned versions with compilation and bounded execution, shared traces or behavior checks, and automated graphics/input checks when applicable. Tests are not a substitute for runnable teaching examples.
- Record missing language variants as incomplete work. Do not present an example as aligned until all three versions run with delivered APIs and pass their required checks.

The [example catalog proposal](docs/roadmap/examples.md) describes the target layout and migration. Existing examples remain at their current paths until their migration updates builds, tests, links, asset resolution, and export behavior together.

## 5. Development workflow

### Repository skills

Use the [create-release skill](.agents/skills/create-release/SKILL.md) to
prepare or resume a release. Load `create-release` in OpenCode or mention
`$create-release` in Codex. Give a target version or ask for a read-only
version proposal. If skill discovery is unavailable, read the file directly.

Use the [address-review skill](.agents/skills/address-review/SKILL.md) to act
on existing PR feedback. Load `address-review` in OpenCode or use
`$address-review 170` in Codex. Give a PR number or URL, or use the current
branch. Ask for a read-only assessment when you do not want local changes.

Before making changes:

1. Read the relevant implementation, tests, and documentation.
2. Identify the affected contracts and components.
3. Keep the implementation within the requested scope.
4. Prefer existing project patterns when they satisfy the requirement.

During implementation:

- Make focused changes that are easy to review.
- Add or update tests for changed behavior.
- Update documentation when user-visible behavior changes.
- Avoid unrelated cleanup and speculative improvements.
- Do not silently change public contracts or expand the milestone scope.
- Record important design decisions and their reasons in the appropriate documentation.

Use the following project references when relevant:

- [Version plan](docs/versions/README.md)
- [Architecture](docs/development/architecture.md)
- [Feature proposals](docs/roadmap/README.md)
- [C style guide](docs/development/c-style.md)
- [Development commands](mise.toml)

Prefer existing specifications over assumptions. If documentation and implementation disagree, identify the difference instead of silently choosing one.

## 6. Testing and verification

Every implementation change must have appropriate verification.

Use the relevant existing commands:

| Command                  | Purpose                             |
| ------------------------ | ----------------------------------- |
| `mise run test`          | Standard build and automated tests  |
| `mise run test-c`        | C core without Lua or raylib        |
| `mise run test-headless` | Lua runtime without graphics        |
| `mise run test-c-assets` | C asset tests without Lua or raylib |
| `mise run test-visual`   | Automated graphics checks           |

Choose tests based on the affected components. Run broader tests when a change affects shared behavior.

Run `mise run clean-builds` after you finish each local test batch, commit, or push,
including after failures. Collect any logs you need before running it. The task
removes ignored `build/` and `build-*/` directories at the project root and
`docs/website/build/`.

- Test observable behavior, not only successful compilation.
- Include invalid inputs, failure paths, and boundary conditions when relevant.
- Test resource ownership, cleanup, and process lifetime when affected.
- Verify C and Lua behavior when a feature is shared.
- Add automated graphics, input, and emulator checks in the relevant alpha milestone.
- If platform tests create Docker images, remove those images and their test containers when the test run ends, including after failures. Track the resources created by each run to prevent disk usage from accumulating. Preserve pre-existing images and containers; do not use global cleanup commands such as `docker system prune -a`.
- Keep manual user-flow and physical-device testing in beta.
- Do not replace required automated tests with planned manual tests.

Do not claim a test passed unless it ran successfully.

Report which checks passed, failed, or could not run, and explain relevant verification limits.

## 7. Versioning and scope management

Each version must have a clear outcome and limited scope.

- Define each checklist item as a specific deliverable with acceptance criteria and required automated tests.
- Complete the full scope of an item before marking it as done.
- Record partial progress in notes or commit history.
- Add checklist items during implementation only for specific gaps.
- Do not expand a version with unrelated work.
- Assign deferred work to a named version and explain why it is outside the current scope.
- Keep incomplete work open until its implementation and required verification are complete.

Before declaring a version complete:

1. Review its outcome, scope, dependencies, and open items.
2. Verify the implementation and required automated tests.
3. Check the documentation and version identifier.
4. Verify CI on the exact commit selected for the tag.
5. Record any remaining limitations accurately.

Do not equate a completed checklist, source tag, and published release. Each has its own requirements.

Before release, consolidate the unreleased entries and write highlights.
Review breaking changes, migrations, and limitations against the exact
candidate revision. Finalize its canonical notes, verify the generated site
and release body, and prepare the next unreleased draft. Follow the
[publishing runbook](docs/development/publishing.md#finalize-release-notes).

Do not create tags, publish releases or packages, or edit external release
descriptions without explicit maintainer authorization.

## 8. Final delivery

When completing a development task, provide a concise summary of:

- What changed and why.
- Which tests were run and their results.
- Any remaining limitations or incomplete work.
- Any decisions or follow-up work that still need attention.

Do not report incomplete functionality as complete. Keep the final report short, accurate, and useful.
