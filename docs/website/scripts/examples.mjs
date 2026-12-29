import { execFile } from 'node:child_process';
import { copyFile, mkdir, mkdtemp, readFile, rm, stat, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { basename, dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { promisify } from 'node:util';
import { siteLink } from './guide-migration.mjs';
import { repoLink, revision } from './site-context.mjs';

const repo = new URL('../../../', import.meta.url);
const downloads = new URL('../public/example-downloads/', import.meta.url);
const run = promisify(execFile);

export const recipeNames = [
  'game-states', 'finite-state-machine', 'spawn-enemies-and-bullets',
  'coordinate-processes', 'level-lifecycle',
];

const examples = {
  hello: { directory: 'examples/helloworld/', source: 'main.lua' },
  meteors: { directory: 'examples/meteors/', source: 'main.lua' },
  'blinking-text': { directory: 'examples/blinking-text/', source: 'main.lua' },
  'world-wall': { directory: 'examples/world-collision/', source: 'main.lua' },
  'space-asteroids': {
    directory: 'examples/space_asteroids/',
    source: 'main.lua',
    assets: { 'asteroid.png': 'asteroid.png', 'spaceship.png': 'spaceship.png' },
    credit: 'The ship and asteroid artwork are original Malvado project assets.',
  },
  'catch-lua': { directory: 'examples/catch/', source: 'lua/main.lua' },
  'catch-c': { directory: 'examples/catch/', source: 'c/main.c' },
  'catch-rust': { directory: 'bindings/rust/malvado/examples/', source: 'catch.rs' },
  ...Object.fromEntries([
    '01-start', '02-player', '03-movement', '04-enemy',
    '05-spawn', '06-collision', '07-score', 'main',
  ].map((name) => [`dodge-${name}`, { directory: 'examples/dodge/', source: name + '.lua' }])),
  ...Object.fromEntries(recipeNames.map((name) =>
    [`recipe-${name}`, { directory: 'examples/gameplay-recipes/', source: name + '.lua' }])),
  'pixel-editor': { directory: 'examples/pixel-editor/', source: 'main.lua' },
  'pixel-editor-c': { directory: 'examples/pixel-editor/', source: 'c/main.c' },
  'pixel-editor-rust': { directory: 'bindings/rust/malvado/examples/', source: 'pixel-editor.rs',
    lesson: 'examples/pixel-editor/' },
  'drawing-showcase': { directory: 'examples/drawing-showcase/', source: 'main.lua' },
  'drawing-showcase-c': { directory: 'examples/drawing-showcase/', source: 'c/main.c' },
  'drawing-showcase-rust': { directory: 'bindings/rust/malvado/examples/', source: 'drawing-showcase.rs',
    lesson: 'examples/drawing-showcase/' },
  'vector-asteroids': { directory: 'examples/vector-asteroids/', source: 'main.lua' },
  'vector-asteroids-c': { directory: 'examples/vector-asteroids/', source: 'c/main.c' },
  'vector-asteroids-rust': { directory: 'bindings/rust/malvado/examples/', source: 'vector-asteroids.rs',
    lesson: 'examples/vector-asteroids/' },
  'two-workers-c': { directory: 'examples/features/processes/', source: 'c/main.c' },
  'two-workers-rust': { directory: 'examples/features/processes/', source: 'rust/main.rs' },
  'two-workers': { directory: 'examples/features/processes/', source: 'lua/main.lua' },
  'level-teardown': { directory: 'examples/process-lesson/', source: 'level.lua' },
  'movement-time': { directory: 'examples/process-lesson/', source: 'movement.lua' },
  'reference-timing': { directory: 'examples/timing/', source: 'timing-playground.lua' },
  'persistent-high-scores': { directory: 'examples/persistent-high-scores/', source: 'main.lua' },
  mailbox: { directory: 'examples/process-lesson/', source: 'mailbox.lua' },
  'shape-coordinates': { directory: 'examples/applied-learn/', source: 'shapes.lua' },
  'input-movement': { directory: 'examples/applied-learn/', source: 'movement.lua' },
  'text-labels': { directory: 'examples/applied-learn/', source: 'labels.lua' },
  'select-sprites': {
    directory: 'examples/applied-learn/',
    source: 'sprites.lua',
    assets: { 'assets/sheet.json': '../aseprite/sheet.json', 'assets/sheet.png': '../aseprite/sheet.png' },
    credit: 'The atlas and sprite artwork are original Malvado project assets.',
  },
  'aseprite-bounce': {
    directory: 'examples/aseprite/',
    source: 'main.lua',
    assets: { 'sheet.json': 'sheet.json', 'sheet.png': 'sheet.png' },
    credit: 'The atlas and sprite artwork are original Malvado project assets.',
  },
  'circle-collision': { directory: 'examples/collision/', source: 'main.lua' },
  'audio-tone': {
    directory: 'examples/audio/',
    source: 'main.lua',
    assets: { 'tone.wav': 'tone.wav' },
    credit: 'The Malvado project generated the 440 Hz tone for this example.',
  },
  'camera-follow': { directory: 'examples/camera-follow/', source: 'main.lua' },
  'camera-navigation': { directory: 'examples/camera-navigation/', source: 'main.lua' },
  'camera-navigation-c': { directory: 'examples/camera-navigation/', source: 'c/main.c' },
  'camera-navigation-rust': { directory: 'bindings/rust/malvado/examples/', source: 'camera-navigation.rs',
    lesson: 'examples/camera-navigation/' },
  roll: {
    directory: 'examples/rand/',
    source: 'roll.lua',
  },
  'reference-diagnostics': {
    directory: 'examples/diagnostics/',
    source: 'logging.lua',
  },
  'reference-collision_debugger': {
    directory: 'examples/collision_debugger/',
    source: 'main.lua',
  },
  'diagnostics-dashboard': {
    directory: 'examples/diagnostics/',
    source: 'dashboard.lua',
  },
  'diagnostics-resources': {
    directory: 'examples/diagnostics/',
    source: 'resources.lua',
  },
  ...Object.fromEntries([
    'shapes', 'startup', 'title', 'fades', 'random-seed', 'import-globals',
    'cameras', 'collision', 'world', 'input', 'process-control', 'graphics', 'game-canvas',
  ].map((name) => [`reference-${name}`, {
    directory: 'examples/lua-reference/', source: `${name}.lua`,
  }])),
  ...Object.fromEntries(['color-playground', 'palette-editor', 'palette-cycling'].map((name) => [
    `reference-${name}`, { directory: `examples/${name}/`, source: 'main.lua' },
  ])),
  ...Object.fromEntries(['fpg-metadata', 'fpg-image'].map((name) => [`reference-${name}`, {
    directory: 'examples/lua-reference/',
    source: `${name}.lua`,
    assets: { 'graphics.fpg': '../fpg/graphics.fpg' },
    credit: 'The project generated graphics.fpg and distributes it under Apache 2.0.',
  }])),
  'reference-images': {
    directory: 'examples/lua-reference/',
    source: 'images.lua',
    assets: { 'assets/tile.png': '../features/image/assets/tile.png' },
    credit: 'The red tile is original artwork by the Malvado project.',
  },
  'reference-indexed-palettes': {
    directory: 'examples/indexed-palettes/',
    source: 'main.lua',
    assets: { 'sprite.png': 'sprite.png' },
    credit: 'The sprite is original artwork generated by the Malvado project.',
  },
  'reference-asset-read': {
    directory: 'examples/lua/json-resources/',
    source: 'main.lua',
    assets: { 'assets/levels/forest.json': 'assets/levels/forest.json' },
    credit: 'The room configuration is an original Malvado example.',
  },
  'reference-atlas': {
    directory: 'examples/lua-reference/',
    source: 'atlas.lua',
    assets: { 'sheet.json': '../aseprite/sheet.json', 'sheet.png': '../aseprite/sheet.png' },
    credit: 'The atlas and sprite artwork are original Malvado project assets.',
  },
  'reference-text': {
    directory: 'examples/lua-reference/',
    source: 'text.lua',
    assets: {
      'AnonymousPro-Bold.ttf': '../../tests/fixtures/fonts/AnonymousPro-Bold.ttf',
      'OFL.txt': '../../tests/fixtures/fonts/OFL.txt',
    },
    credit: 'Anonymous Pro Bold is by Mark Simonson. See OFL.txt for the SIL Open Font License.',
  },
  'reference-audio': {
    directory: 'examples/lua-reference/',
    source: 'audio.lua',
    assets: { 'tone.wav': '../audio/tone.wav' },
    credit: 'The Malvado project generated the 440 Hz tone for this example.',
  },
  'reference-legacy-sheet': {
    directory: 'examples/lua-reference/',
    source: 'legacy-sheet.lua',
    assets: { 'tile.png': '../features/image/assets/tile.png' },
    credit: 'The red tile is original artwork by the Malvado project.',
  },
  'room-arguments': {
    directory: 'examples/room-arguments/',
    source: 'main.lua',
  },
  image: {
    directory: 'examples/features/image/',
    source: 'lua/main.lua',
    assets: { 'tile.png': 'assets/tile.png' },
    credit: 'The red tile is original artwork by the Malvado project.',
  },
};

for (const [language, extension] of [['c', 'c'], ['rust', 'rs']]) {
  examples[`image-${language}`] = {
    ...examples.image,
    source: `${language}/main.${extension}`,
  };
}

export async function clearExampleDownloads() {
  await rm(downloads, { recursive: true, force: true });
}

async function writeBundle(archive, files, credit) {
  const staging = await mkdtemp(join(tmpdir(), 'malvado-doc-example-'));
  try {
    for (const [name, source] of Object.entries(files)) {
      const destination = join(staging, name);
      await mkdir(dirname(destination), { recursive: true });
      await copyFile(source, destination);
    }
    await writeFile(join(staging, 'NOTICE'), credit + '\n');
    await run('python3', ['-m', 'zipfile', '-c', fileURLToPath(archive), '.'], { cwd: staging });
  } finally {
    await rm(staging, { recursive: true, force: true });
  }
}

export async function publishExample(id, route, language = 'lua') {
  const example = examples[id];
  if (!example) throw new Error(`Unknown documentation example: ${id}`);
  const extension = { lua: '.lua', c: '.c', rust: '.rs' }[language];
  if (!extension || !example.source.endsWith(extension))
    throw new Error(`Documentation example ${id} does not have a ${language} entry point: ${example.source}`);

  const directory = new URL(example.directory, repo);
  if (revision) {
    // Older snapshots can predate a lesson. Existing lessons must be complete.
    // An example in a shared directory names its own lesson directory.
    try {
      await stat(new URL(example.lesson ?? example.directory, repo));
    } catch (error) {
      if (error.code === 'ENOENT') return null;
      throw error;
    }
  }
  const sourcePath = new URL(example.source, directory);
  const source = await readFile(sourcePath);
  const filename = basename(example.source);
  const output = new URL(`${id}/`, downloads);
  await mkdir(output, { recursive: true });

  const url = (name) => siteLink(route, `example-downloads/${id}`) + name;
  const sourceUrl = repoLink(example.directory + example.source);
  const code = source.toString('utf8');
  const snippet = [`\`\`\`${language} title="${filename}"`, code.trimEnd(), '\`\`\`'].join('\n');
  let downloadUrl = url(filename);
  let downloadLabel = `Download ${filename}`;
  if (example.assets) {
    const files = {
      [filename]: sourcePath,
      LICENSE: new URL('LICENSE', repo),
    };
    for (const [name, path] of Object.entries(example.assets))
      files[name] = new URL(path, directory);
    const archive = `${id}.zip`;
    await writeBundle(new URL(archive, output), files, example.credit);
    const languageLabel = { lua: 'Lua', c: 'C', rust: 'Rust' }[language];
    downloadUrl = url(archive);
    downloadLabel = `Download the ${languageLabel} project ZIP`;
  } else {
    await writeFile(new URL(filename, output), source);
  }
  const links = `[${downloadLabel}](${downloadUrl}) · [View source on GitHub](${sourceUrl})`;
  return { language, filename, code, sourceUrl, downloadUrl, downloadLabel, snippet, links };
}
