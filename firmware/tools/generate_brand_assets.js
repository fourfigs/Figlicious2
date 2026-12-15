// Regenerate the embedded RGB565 artwork on macOS with: node firmware/tools/generate_brand_assets.js
const fs = require('fs');
const os = require('os');
const path = require('path');
const { execFileSync } = require('child_process');

const root = path.resolve(__dirname, '../..');
const temp = fs.mkdtempSync(path.join(os.tmpdir(), 'figlicious-brand-'));
const files = [
  {
    name: 'Banner', source: 'assets/Gemini_Generated_Image_33q5j033q5j033q5.jpeg',
    crop: [300, 1024], size: [40, 136],
  },
  { name: 'Logo', source: 'assets/Unknown.webp', crop: [740, 740], size: [96, 96] },
];

try {
  let output = '#pragma once\n\n#include <cstdint>\n\nnamespace figlicious::ui::brand {\n\n';
  for (const image of files) {
    const cropped = path.join(temp, `${image.name}.png`);
    const bitmap = path.join(temp, `${image.name}.bmp`);
    execFileSync('sips', ['-c', ...image.crop.map(String), '-s', 'format', 'png',
      path.join(root, image.source), '--out', cropped], { stdio: 'ignore' });
    execFileSync('sips', ['-z', ...image.size.map(String), '-s', 'format', 'bmp',
      cropped, '--out', bitmap], { stdio: 'ignore' });
    const data = fs.readFileSync(bitmap);
    const offset = data.readUInt32LE(10);
    const width = data.readInt32LE(18);
    const height = data.readInt32LE(22);
    if (width !== image.size[1] || Math.abs(height) !== image.size[0] ||
        data.readUInt16LE(28) !== 24 || data.readUInt32LE(30) !== 0) {
      throw new Error(`Unexpected BMP format for ${image.name}`);
    }
    const stride = (width * 3 + 3) & ~3;
    output += `inline constexpr int k${image.name}Width = ${width};\n`;
    output += `inline constexpr int k${image.name}Height = ${Math.abs(height)};\n`;
    output += `inline constexpr std::uint16_t k${image.name}[] = {\n`;
    for (let y = 0; y < Math.abs(height); ++y) {
      const row = height < 0 ? y : height - y - 1;
      const values = [];
      for (let x = 0; x < width; ++x) {
        const index = offset + row * stride + x * 3;
        let b = data[index], g = data[index + 1], r = data[index + 2];
        if (r > 230 && g > 225 && b > 215) [r, g, b] = [250, 245, 238];
        const color = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
        values.push(`0x${color.toString(16).padStart(4, '0')}`);
      }
      output += `  ${values.join(', ')},\n`;
    }
    output += '};\n\n';
    fs.unlinkSync(cropped);
    fs.unlinkSync(bitmap);
  }
  output += '}  // namespace figlicious::ui::brand\n';
  fs.writeFileSync(path.join(root, 'firmware/src/ui/brand_assets.hpp'), output);
} finally {
  for (const name of fs.readdirSync(temp)) fs.unlinkSync(path.join(temp, name));
  fs.rmdirSync(temp);
}
