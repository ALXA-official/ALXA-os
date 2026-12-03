#!/usr/bin/env node
/*
 * Generates the desktop icon files that ship in the OS at /share/icons/*.png.
 *
 * Flat icon set: each icon is a single solid-colour tile with a white glyph
 * taken from Lucide (ISC licence, https://lucide.dev) and a subtle darker
 * bottom edge for depth. No gradients, no sheen. The tile shape depends on
 * the kind of item, so icons stay distinct even at small sizes:
 *
 *   square  apps and tools (rounded square)
 *   circle  system actions (power, restart, log out)
 *   page    files (sheet with a folded corner)
 *   folder  folders (tab on top)
 *
 * Every app has its own flat hue. The PNGs are committed, so this only needs
 * to run when the icon set changes:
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

/* name, Lucide glyph, tile shape, flat tile colour */
const ICONS = [
    ['settings',   'settings',      'square', '#33415C'],
    ['registry',   'database',      'square', '#7C3AED'],
    ['texteditor', 'file-pen-line', 'square', '#0E9488'],
    ['folder',     'folder',        'folder', '#D97706'],
    ['terminal',   'terminal',      'square', '#16A34A'],
    ['desktop',    'monitor',       'square', '#0284C7'],
    ['image',      'image',         'square', '#DB2777'],
    ['video',      'film',          'square', '#EA580C'],
    ['app',        'layers',        'square', '#4F46E5'],
    ['textfile',   'file-text',     'page',   '#94A3B8'],
    ['executable', 'play',          'page',   '#65A30D'],
    ['power',      'power',         'circle', '#DC2626'],
    ['restart',    'rotate-cw',     'circle', '#0891B2'],
    ['logout',     'log-out',       'circle', '#475569'],
    ['search',     'search',        'square', '#2563EB'],
];

/* Tile outlines in the 128x128 box. */
const SHAPES = {
    square: '<rect x="4" y="4" width="120" height="120" rx="24"',
    circle: '<circle cx="64" cy="64" r="60"',
    page:   '<path d="M 16 4 H 84 L 124 44 V 104 Q 124 124 104 124 H 24 Q 4 124 4 104 V 24 Q 4 4 16 4 Z"',
    folder: '<path d="M 4 30 Q 4 18 16 18 H 46 Q 52 18 56 24 L 62 32 H 112 Q 124 32 124 44 V 104 Q 124 124 112 124 H 16 Q 4 124 4 112 Z"',
};

function shade(hex, f) {
    const n = parseInt(hex.slice(1), 16);
    const c = (v) => Math.max(0, Math.min(255, Math.round(v * f)));
    return '#' + [c((n >> 16) & 255), c((n >> 8) & 255), c(n & 255)]
        .map((v) => v.toString(16).padStart(2, '0')).join('');
}

/* Lucide SVG -> inner markup (children of <svg>), with currentColor set to white. */
function glyphInner(name) {
    const file = path.join(lucideDir, name + '.svg');
    const src = fs.readFileSync(file, 'utf8');
    const inner = src.replace(/^[\s\S]*?<svg[^>]*>/, '').replace(/<\/svg>\s*$/, '');
    return inner.replace(/currentColor/g, '#FFFFFF');
}

function tileSvg(glyph, shape, colour) {
    const outline = SHAPES[shape];
    return `<svg xmlns="http://www.w3.org/2000/svg" width="128" height="128" viewBox="0 0 128 128">
  ${outline} fill="${colour}"/>
  ${outline} fill="none" stroke="#000000" stroke-opacity="0.35" stroke-width="2"/>
  <clipPath id="c">${outline}/></clipPath>
  <g clip-path="url(#c)">
    <rect x="0" y="86" width="128" height="42" fill="#000000" fill-opacity="0.18"/>
    <rect x="0" y="4" width="128" height="3" fill="#FFFFFF" fill-opacity="0.14"/>
  </g>
  <g transform="translate(29 29) scale(2.08)" fill="none" stroke="#FFFFFF" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round">
    ${glyph}
  </g>
</svg>`;
}

fs.mkdirSync(outDir, { recursive: true });
for (const [name, glyph, shape, colour] of ICONS) {
    const svg = tileSvg(glyphInner(glyph), shape, colour);
    const png = new Resvg(svg, { fitTo: { mode: 'width', value: 128 } }).render().asPng();
    fs.writeFileSync(path.join(outDir, name + '.png'), png);
    console.log(name, png.length);
}
