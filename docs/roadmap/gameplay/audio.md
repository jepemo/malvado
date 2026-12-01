# Audio events and playback

Status: future proposal; coordinate with pending issue #40.

This catalog does not assume that issue #40 includes every candidate below;
confirm its bounded issue scope before scheduling additional audio work.

The common use case is playing a sound when a process fires. A simple
`play_sound("hit.wav")` path may be enough; richer event, sample and playback
instance handles could add variants, random selection, switches, layers,
sequences, fades, spatial audio and adaptive music. Custom sources are another
option, with separate ownership and error rules. These are alternatives to
evaluate, not a selected API.

Simple playback is easy to learn; event systems help larger games but add
authoring and lifetime complexity. Open questions include voice limits,
priority, concurrency, device loss, spatial units, cancellation, ownership,
streaming, and failure behavior. Test audible playback and cleanup on supported
platforms, plus headless errors. Do not make an editor or audio middleware
mandatory.
