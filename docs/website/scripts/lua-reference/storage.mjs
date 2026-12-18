const path = ['path', 'A relative UTF-8 path under the save directory.'];

function entry(name, args, params, description, returns) {
  return {
    description, returns, params,
    signatures: [`storage_${name}`, `mv.storage_${name}`, `mv.storage.${name}`]
      .map((form) => `${form}(${args})`),
    exampleId: 'persistent-high-scores',
    exampleSetup: 'Run `malvado run --headless main.lua` twice with the same application ID.',
    exampleResult: 'The first run saves a sample score. The next run reads it.',
  };
}

export default {
  'storage/storage_dir': entry('dir', '', [], 'Get the game’s save directory.', 'The absolute path. This call does not create it.'),
  'storage/storage_read': entry('read', 'path, format?', [path, ['format', 'Optional exact string `"json"` to decode JSON.']], 'Read a stored file as bytes or JSON.', 'A byte string, including an empty string, or `nil` if absent; JSON format returns a decoded value.'),
  'storage/storage_write': entry('write', 'path, data, format?', [path, ['data', 'Raw bytes up to 64 MiB, or a Lua value with format `"json"`.'], ['format', 'Optional exact string `"json"` to encode JSON.']], 'Atomically replace a stored file. For JSON, validate and encode before replacing it.', '`true` on success. A failure raises an error.'),
  'storage/storage_exists': entry('exists', 'path', [path], 'Check for a stored regular file.', '`true` for a file; `false` for a directory or missing path.'),
  'storage/storage_delete': entry('delete', 'path', [path], 'Remove a stored regular file.', '`true` if removed or `false` if absent.'),
  'storage/storage_list': entry('list', 'path?', [path], 'List immediate entries in UTF-8 byte order. Omit the path to list the root.', 'An array of `{name, kind}` entries, or `nil` for a missing directory.'),
  'storage/storage_mkdir': entry('mkdir', 'path', [path], 'Create a directory and its parents.', '`true` on creation or if it already exists as a directory.'),
};
