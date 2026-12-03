#!/usr/bin/env node
/*
 * Generates the desktop icon files that ship in the OS at /share/icons/*.png.
 *
 * Each icon is a 128x128 tile with a colour gradient and a white glyph taken
 * from Lucide (ISC licence, https://lucide.dev). The tile shape depends on the
 * kind of item, so icons stay distinct even at small sizes:
 *
 *   square  apps and tools (rounded square)
 *   circle  system actions (power, restart, log out)
 *   page    files (sheet with a folded corner)
 *   folder  folders (tab on top)
 *
 * Every icon has its own hue. The PNGs are committed, so this only needs to run
 * when the icon set changes:
 *
 *   npm install --no-save @resvg/resvg-js@2 lucide-static@0.460.0
 *   node tools/make-icons.js
 *
 * Original code by alxa, MIT licensed.
 */
'use strict';
const fs = require('fs');
const path = require('path');
const { Resvg } = require('@resvg/resvg-js');

const root = path.join(__dirname, '..');
const lucideDir = process.env.LUCIDE_DIR || path.join(root, 'node_modules', 'lucide-static', 'icons');
const outDir = path.join(root, 'overlay', 'share', 'icons');

/* name, Lucide glyph, tile shape, gradient top, gradient bottom */
const ICONS = [
    ['settings',   'settings',      'square', '#94A3B8', '#334155'],
    ['registry',   'database',      'square', '#A78BFA', '#5B21B6'],
    ['texteditor', 'file-pen-line', 'square', '#2DD4BF', '#0F766E'],
    ['folder',     'folder',        'folder', '#FDE68A', '#D97706'],
    ['terminal',   'terminal',      'square', '#4ADE80', '#15803D'],
    ['desktop',    'monitor',       'square', '#7DD3FC', '#0369A1'],
    ['image',      'image',         'square', '#F9A8D4', '#BE185D'],
    ['video',      'film',          'square', '#FDBA74', '#C2410C'],
    ['app',        'layers',        'square', '#A5B4FC', '#4338CA'],
    ['textfile',   'file-text',     'page',   '#CBD5E1', '#475569'],
    ['executable', 'play',          'page',   '#BEF264', '#4D7C0F'],
    ['power',      'power',         'circle', '#FCA5A5', '#B91C1C'],
    ['restart',    'rotate-cw',     'circle', '#67E8F9', '#0E7490'],
    ['logout',     'log-out',       'circle', '#475569', '#0F172A'],
    ['search',     'search',        'square', '#60A5FA', '#1D4ED8'],
];

/* Tile outlines in the 128x128 box. */
const SHAPES = {
    square: '<rect x="4" y="4" width="120" height="120" rx="28"',
    circle: '<circle cx="64" cy="64" r="60"',
    page:   '<path d="M 16 4 H 84 L 124 44 V 104 Q 124 124 104 124 H 24 Q 4 124 4 104 V 24 Q 4 4 16 4 Z"',
    folder: '<path d="M 4 30 Q 4 18 16 18 H 46 Q 52 18 56 24 L 62 32 H 112 Q 124 32 124 44 V 104 Q 124 124 112 124 H 16 Q 4 124 4 112 Z"',
};

/* Lucide SVG -> inner markup (children of <svg>), with currentColor set to white. */
function glyphInner(name) {
    const file = path.join(lucideDir, name + '.svg');
    const src = fs.readFileSync(file, 'utf8');
    const inner = src.replace(/^[\s\S]*?<svg[^>]*>/, '').replace(/<\/svg>\s*$/, '');
    return inner.replace(/currentColor/g, '#FFFFFF');
}

function tileSvg(glyph, shape, top, bot) {
    const outline = SHAPES[shape];
    return `<svg xmlns="http://www.w3.org/2000/svg" width="128" height="128" viewBox="0 0 128 128">
  <defs>
    <linearGradient id="g" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="${top}"/>
      <stop offset="1" stop-color="${bot}"/>
    </linearGradient>
    <linearGradient id="s" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#FFFFFF" stop-opacity="0.38"/>
      <stop offset="0.55" stop-color="#FFFFFF" stop-opacity="0"/>
    </linearGradient>
  </defs>
  ${outline} fill="url(#g)"/>
  ${outline} fill="url(#s)"/>
  ${outline} fill="none" stroke="#FFFFFF" stroke-opacity="0.22" stroke-width="1.5"/>
  <g transform="translate(29 29) scale(2.08)" fill="none" stroke="#FFFFFF" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round">
    ${glyph}
  </g>
</svg>`;
}

fs.mkdirSync(outDir, { recursive: true });
for (const [name, glyph, shape, top, bot] of ICONS) {
    const svg = tileSvg(glyphInner(glyph), shape, top, bot);
    const png = new Resvg(svg, { fitTo: { mode: 'width', value: 128 } }).render().asPng();
    fs.writeFileSync(path.join(outDir, name + '.png'), png);
    console.log(name, png.length);
}
