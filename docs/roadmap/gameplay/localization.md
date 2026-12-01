# Localization

Status: future proposal.

A game may select a language and resolve a key such as
`text("menu.start")`. A useful contract would define fallback language,
interpolation, plural rules, Unicode handling, and missing-key behavior.
Alternatives include application-owned dictionaries or an optional catalog
loader; a built-in service can standardize behavior but adds format and tooling
commitments.

Open questions include locale identifiers, number/date formatting, font and
glyph coverage, right-to-left layout, catalog format, runtime reload, and
translation workflow. A catalog validator and coverage report may be more
valuable than a large runtime API. Test missing keys, fallback chains, plural
boundaries, Unicode text and malformed catalogs. No localization system is
currently promised.
