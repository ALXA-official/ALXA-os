#!/usr/bin/env node
/*
 * Generates the desktop icon files that ship in the OS at /share/icons/*.png.
 *
 * Each icon is a 128x128 rounded tile with a colour gradient and a white
 * glyph taken from Lucide (ISC licence, https://lucide.dev). The PNGs are
 * committed, so this only needs to run when the icon set changes:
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

/* name, Lucide glyph, gradient top colour, gradient bottom colour */
const ICONS = [
    ['settings',   'settings',       '#5B7CFA', '#2A3F9E'],
    ['registry',   'database',       '#A07BFF', '#5B2DB8'],
    ['texteditor', 'file-pen-line',  '#2DD4BF', '#0E7490'],
    ['folder',     'folder',         '#FCD34D', '#D97706'],
    ['terminal',   'terminal',       '#4ADE80', '#15803D'],
    ['desktop',    'monitor',        '#38BDF8', '#0369A1'],
    ['image',      'image',          '#F472B6', '#BE185D'],
    ['video',      'film',           '#FB923C', '#C2410C'],
    ['app',        'app-window',     '#818CF8', '#4338CA'],
    ['textfile',   'file-text',      '#94A3B8', '#475569'],
    ['executable', 'file-terminal',  '#818CF8', '#4338CA'],
    ['power',      'power',          '#F87171', '#B91C1C'],
    ['restart',    'rotate-cw',      '#22D3EE', '#0E7490'],
    ['logout',     'log-out',        '#94A3B8', '#334155'],
    ['search',     'search',         '#60A5FA', '#1D4ED8'],
];

/* Lucide SVG -> inner markup (children of <svg>), with currentColor set to white. */
function glyphInner(name) {
    const file = path.join(lucideDir, name + '.svg');
    const src = fs.readFileSync(file, 'utf8');
    const inner = src.replace(/^[\s\S]*?<svg[^>]*>/, '').replace(/<\/svg>\s*$/, '');
    return inner.replace(/currentColor/g, '#FFFFFF');
}

function tileSvg(glyph, top, bot) {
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
  <rect x="4" y="4" width="120" height="120" rx="28" fill="url(#g)"/>
  <rect x="4" y="4" width="120" height="120" rx="28" fill="url(#s)"/>
  <rect x="4.75" y="4.75" width="118.5" height="118.5" rx="27.5" fill="none" stroke="#FFFFFF" stroke-opacity="0.22" stroke-width="1.5"/>
  <g transform="translate(29 29) scale(2.08)" fill="none" stroke="#FFFFFF" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round">
    ${glyph}
  </g>
</svg>`;
}

fs.mkdirSync(outDir, { recursive: true });
for (const [name, glyph, top, bot] of ICONS) {
    const svg = tileSvg(glyphInner(glyph), top, bot);
    const png = new Resvg(svg, { fitTo: { mode: 'width', value: 128 } }).render().asPng();
    fs.writeFileSync(path.join(outDir, name + '.png'), png);
    console.log(name, png.length);
}
