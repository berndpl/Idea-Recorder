// Charms for the strap: thick little pieces in a ring of coloured plastic, all drawn for this project (charms/*.svg). They hang without
// a loop of their own: the cord goes straight into the top of the ring. `size`: the picture's width and height, `top`: where the cord
// goes in, both in the pictures' own units; `ring`: the plastic's colour, also of its side.
export const CHARMS = {
  mandarin: { name: 'Mandarin', size: [240, 224], top: 22, ring: '#4f8f45' },
  disc: { name: 'Plain disc', size: [240, 214], top: 1, ring: '#c4202a' },
  panda: { name: 'Panda', size: [240, 216], top: 20, ring: '#2b2b31' },
  strawberry: { name: 'Strawberry', size: [240, 232], top: 20, ring: '#fbb9c4' },
  cat: { name: 'Ginger cat', size: [240, 216], top: 26, ring: '#fbe1b8' },
  moon: { name: 'Full moon', size: [240, 214], top: 1, ring: '#36424f' },
};
const UNIT = 0.07;                   // a unit of the pictures in the charm's 20 × 20 box
export const CHARM_MOUNT = -6;       // the height in that box where every charm meets the cord

// The picture for model.js: its file, where it sits in the 20 × 20 box, and its ring.
export function charmPicture(id) {
  const { size: [w, h], top, ring } = CHARMS[id];
  return { src: `charms/${id}.svg`, left: (-w / 2) * UNIT, top: CHARM_MOUNT - top * UNIT, width: w * UNIT, height: h * UNIT, ring };
}

// The same for the page. `flip`: seen from behind.
export function charmSvg(id, flip = false) {
  const p = charmPicture(CHARMS[id] ? id : 'mandarin');
  return `<svg viewBox="-10 -10 20 20" aria-hidden="true"><image href="${p.src}" x="${p.left}" y="${p.top}" width="${p.width}" height="${p.height}"
    ${flip ? 'transform="scale(-1 1)"' : ''}/></svg>`;
}
