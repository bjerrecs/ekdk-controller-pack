// Crops the pictures for this site out of the native panel test's renders.
// Build and run the tests first (they write build/*.png), then: npm run images
import sharp from 'sharp';

const crops = {
  overview: ['rose-ground', 14, 44, 772, 640],
  runways: ['bar-2-runways', 14, 44, 440, 56],
  approach: ['bar-3-ils', 14, 44, 772, 56],
  fixes: ['bar-5-route', 0, 44, 780, 80],
  scope: ['bar-5-route', 320, 390, 440, 300],
  panel: ['panel-2-route', 14, 44, 772, 640],
  menu: ['menu', 14, 44, 552, 545],
  notes: ['bar-6-notes', 14, 44, 786, 304],
  'own-note': ['panel-6-own-note', 14, 336, 352, 154],
  ground: ['ground', 14, 44, 772, 284],
  'wind-rose': ['rose', 14, 44, 772, 256],
};
for (const [name, [render, left, top, width, height]] of Object.entries(crops))
  await sharp(new URL(`../build/${render}.png`, import.meta.url).pathname.replace(/^\/(\w:)/, '$1'))
    .extract({ left, top, width, height }).png({ palette: true }).toFile(`src/assets/${name}.png`);
