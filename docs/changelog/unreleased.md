# Unreleased

## Improved

- The desktop homepage uses less space between sections, so you can see more of the page before scrolling.
- Lua games can encode and decode JSON and read and write structured saves with the `"json"` format. **Breaking change:** JSON asset reads now preserve null as `JSON_NULL`, keep empty arrays distinct from objects, and reject duplicate keys. Compare nulls explicitly and remove duplicate keys from authored files.
