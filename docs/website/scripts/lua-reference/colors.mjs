const colorExample = {
  exampleId: 'reference-color-playground',
  exampleSetup: 'Download the program, then run `malvado run main.lua` with the Malvado SDK and a desktop display.',
  exampleResult: 'Press Left or Right to change the hue and compare the HSV, HSL, and adjusted colors.',
};

const paletteExample = {
  exampleId: 'reference-palette-editor',
  exampleSetup: 'Download the program, then run `malvado run main.lua` with the Malvado SDK and a desktop display.',
  exampleResult: 'Use Left and Right to select an entry. Press G to change it to green. The clone stays unchanged, and the program shows the nearest entry to orange.',
};

const colorParams = {
  rgb: [['r', 'Required integer channel from 0 to 255.'], ['g', 'Required integer channel from 0 to 255.'], ['b', 'Required integer channel from 0 to 255.']],
  rgba: [['r', 'Required integer channel from 0 to 255.'], ['g', 'Required integer channel from 0 to 255.'], ['b', 'Required integer channel from 0 to 255.'], ['a', 'Required integer alpha from 0 to 255.']],
  hsv: [['hue', 'Required finite hue in degrees; wraps to 0..360.'], ['saturation', 'Required number from 0 to 1.'], ['value', 'Required number from 0 to 1.'], ['alpha', 'Optional integer from 0 to 255; defaults to 255.']],
  hsl: [['hue', 'Required finite hue in degrees; wraps to 0..360.'], ['saturation', 'Required number from 0 to 1.'], ['lightness', 'Required number from 0 to 1.'], ['alpha', 'Optional integer from 0 to 255; defaults to 255.']],
  color_from_hex: [['text', 'Required ASCII string in `#RRGGBB` or `#RRGGBBAA` form.']],
  color_to_hex: [['color', 'Required color value.']],
  color_to_hsv: [['color', 'Required color value.']],
  color_to_hsl: [['color', 'Required color value.']],
  color_lerp: [['from', 'Required starting color.'], ['to', 'Required ending color.'], ['amount', 'Required finite number from 0 to 1.']],
  color_lighten: [['color', 'Required color value.'], ['amount', 'Required finite number from 0 to 1.']],
  color_darken: [['color', 'Required color value.'], ['amount', 'Required finite number from 0 to 1.']],
  color_grayscale: [['color', 'Required color value.']],
  color_with_alpha: [['color', 'Required color value.'], ['alpha', 'Required integer from 0 to 255.']],
};

const colorDetails = {
  rgb: ['Create an opaque RGB color.', 'One color with alpha 255.', 'rgb(r, g, b)', 'RGB channels are integers from 0 to 255.'],
  rgba: ['Create a color with explicit RGBA channels.', 'One color.', 'rgba(r, g, b, a)', 'All channels are integers from 0 to 255.'],
  hsv: ['Create a color from hue, saturation and value.', 'One color.', 'hsv(hue, saturation, value, alpha?)', 'The hue wraps to [0,360). Saturation and value are in [0,1].'],
  hsl: ['Create a color from hue, saturation and lightness.', 'One color.', 'hsl(hue, saturation, lightness, alpha?)', 'The hue wraps to [0,360). Saturation and lightness are in [0,1].'],
  color_from_hex: ['Parse a hexadecimal color string.', 'One color.', 'color_from_hex(text)', 'Only ASCII `#RRGGBB` and `#RRGGBBAA` strings are accepted.'],
  color_to_hex: ['Format a color as an uppercase hexadecimal string.', 'One string. Alpha is omitted when it is 255.', 'color_to_hex(color)', ''],
  color_to_hsv: ['Convert a color to hue, saturation and value.', 'Four values: hue in degrees, saturation, value and alpha.', 'color_to_hsv(color)', ''],
  color_to_hsl: ['Convert a color to hue, saturation and lightness.', 'Four values: hue in degrees, saturation, lightness and alpha.', 'color_to_hsl(color)', ''],
  color_lerp: ['Interpolate between two colors.', 'One color interpolated across RGBA channels.', 'color_lerp(from, to, amount)', 'The amount is in [0,1].'],
  color_lighten: ['Move a color toward white.', 'One color. Alpha is preserved.', 'color_lighten(color, amount)', 'The amount is in [0,1].'],
  color_darken: ['Move a color toward black.', 'One color. Alpha is preserved.', 'color_darken(color, amount)', 'The amount is in [0,1].'],
  color_grayscale: ['Convert a color to grayscale.', 'One grayscale color. Alpha is preserved.', 'color_grayscale(color)', ''],
  color_with_alpha: ['Replace a color’s alpha channel.', 'One color.', 'color_with_alpha(color, alpha)', 'Alpha is an integer from 0 to 255.'],
};

const colorEntries = Object.fromEntries(Object.entries(colorDetails).map(([name, [description, returns, signature, notes]]) => {
  const suffix = name.startsWith('color_') ? name.slice('color_'.length) : name;
  const calls = [`mv.${name}`, name, `mv.color.${suffix}`];
  const params = colorParams[name];
  const args = params.map(([param]) => `${param}${(name === 'hsv' || name === 'hsl') && param === 'alpha' ? '?' : ''}`).join(', ');
  const signatures = calls.map((call) => `${call}(${args})`);
  return [`color/${name}`, {
    description,
    signatures,
    params,
    returns,
    ...colorExample,
    ...(notes ? { notes: `${notes} Invalid types, arity, ranges, and non-finite numbers raise Lua errors.` } : {}),
  }];
}));

const paletteOperations = {
  palette_create: {
    description: 'Create a palette by copying a dense array of colors.',
    signatures: ['mv.palette_create(colors)', 'palette_create(colors)', 'mv.palette.create(colors)'],
    params: [['colors', 'Required dense array of 1 to 256 color values.']],
    returns: 'One managed palette handle.',
    notes: 'The palette owns a copy. Lua garbage collection releases its native reference.',
  },
  palette_size: {
    description: 'Read the number of colors in a palette.',
    signatures: ['mv.palette_size(palette)', 'palette_size(palette)', 'mv.palette.size(palette)', 'palette:size()'],
    params: [['palette', 'Required palette handle.']], returns: 'One integer count.',
  },
  palette_get: {
    description: 'Read one color from a palette.',
    signatures: ['mv.palette_get(palette, index)', 'palette_get(palette, index)', 'mv.palette.get(palette, index)', 'palette:get(index)'],
    params: [['palette', 'Required palette handle.'], ['index', 'Required zero-based index in the palette.']], returns: 'One color value.',
  },
  palette_set: {
    description: 'Replace one color in a palette.',
    signatures: ['mv.palette_set(palette, index, color)', 'palette_set(palette, index, color)', 'mv.palette.set(palette, index, color)', 'palette:set(index, color)'],
    params: [['palette', 'Required palette handle.'], ['index', 'Required zero-based index in the palette.'], ['color', 'Required color value.']], returns: 'No values.',
  },
  palette_colors: {
    description: 'Copy the colors in a palette to a Lua array.',
    signatures: ['mv.palette_colors(palette)', 'palette_colors(palette)', 'mv.palette.colors(palette)', 'palette:colors()'],
    params: [['palette', 'Required palette handle.']], returns: 'One new Lua array. Its table slots are one-based; edits do not change the palette.',
  },
  palette_clone: {
    description: 'Create an independent copy of a palette.',
    signatures: ['mv.palette_clone(palette)', 'palette_clone(palette)', 'mv.palette.clone(palette)', 'palette:clone()'],
    params: [['palette', 'Required palette handle.']], returns: 'One new palette handle with independent storage.',
  },
  palette_find: {
    description: 'Find the closest palette color by RGB distance.',
    signatures: ['mv.palette_find(palette, color)', 'palette_find(palette, color)', 'mv.palette.find(palette, color)', 'palette:find(color)'],
    params: [['palette', 'Required palette handle.'], ['color', 'Required color value.']], returns: 'One zero-based nearest-color index. A nearest entry always exists.',
    notes: 'Search uses squared RGB distance and ignores alpha. Ties use the lowest index.',
  },
  palette_rotate: {
    description: 'Rotate an inclusive range of palette entries.',
    signatures: ['mv.palette_rotate(palette, options)', 'palette_rotate(palette, options)', 'mv.palette.rotate(palette, options)', 'palette:rotate(options)'],
    params: [['palette', 'Required palette handle.'], ['options', 'Required table with zero-based `first` and `last` indexes, and optional integer `steps` (defaults to 1).']], returns: 'No values.',
    notes: 'Indexes are inclusive and zero-based. Positive and negative steps rotate in opposite directions. A one-entry range or zero steps does nothing. Invalid indexes, extra option keys, and non-integer steps raise Lua errors.',
  },
};

const paletteEntries = Object.fromEntries(Object.entries(paletteOperations).map(([name, detail]) => [
  `palette/${name}`,
  { ...detail, ...(name === 'palette_rotate' ? {
    exampleId: 'reference-palette-cycling',
    exampleSetup: 'Download the program, then run `malvado run main.lua` with the Malvado SDK and a desktop display.',
    exampleResult: 'Press Left or Right to cycle the selected range backward or forward. Colors outside the range stay unchanged.',
  } : paletteExample) },
]));

export default { ...colorEntries, ...paletteEntries };
