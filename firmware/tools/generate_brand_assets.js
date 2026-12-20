// Regenerate firmware/src/ui/brand_assets.hpp from the original SVG artwork.
// Usage (macOS, using the built-in sips rasterizer):
//   node firmware/tools/generate_brand_assets.js
const fs = require('fs');
const os = require('os');
const path = require('path');
const { execFileSync } = require('child_process');

const root = path.resolve(__dirname, '../..');
const temp = fs.mkdtempSync(path.join(os.tmpdir(), 'figlicious-brand-'));
const LIGHT_BG = [250, 245, 238]; // Fig & Cream canvas #FAF5EE
const DARK_BG = [27, 16, 27]; // Dark Fig canvas #1B101B
const HEADER_LIGHT_BG = [74, 21, 75]; // Header brand plum #4A154B
const HEADER_DARK_BG = [52, 16, 48]; // Dark Fig header plum #341030
const assets = [
  {
    name: 'Banner',
    source: 'assets/FigliciousBANNER.svg',
    width: 136,
    height: 40,
    fit: 'stretch',
    background: HEADER_LIGHT_BG,
  },
  {
    name: 'BannerDark',
    source: 'assets/FigliciousBANNER_Dark.svg',
    width: 136,
    height: 40,
    fit: 'stretch',
    background: HEADER_DARK_BG,
  },
  {
    name: 'Logo',
    source: 'assets/FigliciousLOGO.svg',
    width: 96,
    height: 96,
    fit: 'contain',
    background: LIGHT_BG,
  },
  {
    name: 'LogoDark',
    source: 'assets/FigliciousLOGO.svg',
    width: 96,
    height: 96,
    fit: 'contain',
    background: DARK_BG,
  },
];

function runSips(args) {
  execFileSync('sips', args, { stdio: 'ignore' });
}

function readBmp(file) {
  const data = fs.readFileSync(file);
  if (data.length < 54 || data.toString('ascii', 0, 2) !== 'BM') {
    throw new Error(`Not a BMP file: ${file}`);
  }
  const offset = data.readUInt32LE(10);
  const width = data.readInt32LE(18);
  const rawHeight = data.readInt32LE(22);
  const bpp = data.readUInt16LE(28);
  const compression = data.readUInt32LE(30);
  if (bpp !== 32 || width <= 0 || rawHeight === 0 || compression !== 3) {
    throw new Error(`Unsupported BMP (${bpp}bpp, compression ${compression}): ${file}`);
  }
  const height = Math.abs(rawHeight);
  const topDown = rawHeight < 0;
  const stride = width * 4;
  const pixels = new Uint8Array(width * height * 4);
  for (let y = 0; y < height; ++y) {
    const sourceRow = topDown ? y : height - y - 1;
    for (let x = 0; x < width; ++x) {
      const src = offset + sourceRow * stride + x * 4;
      const dst = (y * width + x) * 4;
      pixels[dst] = data[src + 2]; // R
      pixels[dst + 1] = data[src + 1]; // G
      pixels[dst + 2] = data[src]; // B
      pixels[dst + 3] = data[src + 3]; // A
    }
  }
  return { width, height, pixels };
}

function alphaBounds(image) {
  let minX = image.width;
  let minY = image.height;
  let maxX = -1;
  let maxY = -1;
  for (let y = 0; y < image.height; ++y) {
    for (let x = 0; x < image.width; ++x) {
      if (image.pixels[(y * image.width + x) * 4 + 3] !== 0) {
        if (x < minX) minX = x;
        if (x > maxX) maxX = x;
        if (y < minY) minY = y;
        if (y > maxY) maxY = y;
      }
    }
  }
  if (maxX < 0) throw new Error('SVG rendered with no visible pixels');
  return { x: minX, y: minY, width: maxX - minX + 1, height: maxY - minY + 1 };
}

function rasterizeSvg(source, name) {
  const png = path.join(temp, `${name}-full.png`);
  const bmp = path.join(temp, `${name}-full.bmp`);
  runSips(['-s', 'format', 'png', path.join(root, source), '--out', png]);
  runSips(['-s', 'format', 'bmp', png, '--out', bmp]);
  return { png, bmp };
}

function rgb565(r, g, b) {
  return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
}

function composite(image, targetWidth, targetHeight, background, offsetX, offsetY) {
  const values = [];
  for (let y = 0; y < targetHeight; ++y) {
    for (let x = 0; x < targetWidth; ++x) {
      let r = background[0];
      let g = background[1];
      let b = background[2];
      const sx = x - offsetX;
      const sy = y - offsetY;
      if (sx >= 0 && sy >= 0 && sx < image.width && sy < image.height) {
        const i = (sy * image.width + sx) * 4;
        const a = image.pixels[i + 3];
        if (a === 255) {
          r = image.pixels[i];
          g = image.pixels[i + 1];
          b = image.pixels[i + 2];
        } else if (a !== 0) {
          const inv = 255 - a;
          r = Math.round((image.pixels[i] * a + background[0] * inv) / 255);
          g = Math.round((image.pixels[i + 1] * a + background[1] * inv) / 255);
          b = Math.round((image.pixels[i + 2] * a + background[2] * inv) / 255);
        }
      }
      values.push(rgb565(r, g, b));
    }
  }
  return values;
}

try {
  let output = '#pragma once\n\n#include <cstdint>\n\n';
  output += '// Generated from assets/FigliciousBANNER.svg, assets/FigliciousBANNER_Dark.svg\n';
  output += '// and assets/FigliciousLOGO.svg by firmware/tools/generate_brand_assets.js.\n';
  output += '// Do not hand-edit; the SVG artwork is authoritative.\n\n';
  output += 'namespace figlicious::ui::brand {\n\n';

  assets.forEach((asset, index) => {
    const full = rasterizeSvg(asset.source, asset.name);
    const fullImage = readBmp(full.bmp);
    const bounds = alphaBounds(fullImage);
    const croppedPng = path.join(temp, `${asset.name}-crop.png`);
    runSips([
      '-c', String(bounds.height), String(bounds.width),
      '--cropOffset', String(bounds.y), String(bounds.x),
      full.png, '--out', croppedPng,
    ]);

    let targetWidth = asset.width;
    let targetHeight = asset.height;
    if (asset.fit === 'contain') {
      const scale = Math.min(asset.width / bounds.width, asset.height / bounds.height);
      targetWidth = Math.max(1, Math.round(bounds.width * scale));
      targetHeight = Math.max(1, Math.round(bounds.height * scale));
    }
    const resizedPng = path.join(temp, `${asset.name}-resized.png`);
    const resizedBmp = path.join(temp, `${asset.name}-resized.bmp`);
    runSips(['-z', String(targetHeight), String(targetWidth), croppedPng, '--out', resizedPng]);
    runSips(['-s', 'format', 'bmp', resizedPng, '--out', resizedBmp]);
    const resized = readBmp(resizedBmp);

    const offsetX = Math.floor((asset.width - resized.width) / 2);
    const offsetY = Math.floor((asset.height - resized.height) / 2);
    const values = composite(
      resized, asset.width, asset.height, asset.background, offsetX, offsetY);

    output += `inline constexpr int k${asset.name}Width = ${asset.width};\n`;
    output += `inline constexpr int k${asset.name}Height = ${asset.height};\n`;
    output += `inline constexpr std::uint16_t k${asset.name}[] = {\n`;
    for (let i = 0; i < values.length; i += 16) {
      const row = values.slice(i, i + 16)
        .map((value) => `0x${value.toString(16).padStart(4, '0')}`);
      output += `  ${row.join(', ')},\n`;
    }
    output += '};\n';
    if (index !== assets.length - 1) output += '\n';
  });

  output += '\n}  // namespace figlicious::ui::brand\n';
  fs.writeFileSync(path.join(root, 'firmware/src/ui/brand_assets.hpp'), output);
} finally {
  fs.rmSync(temp, { recursive: true, force: true });
}
