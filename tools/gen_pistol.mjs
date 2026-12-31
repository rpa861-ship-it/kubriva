// Generator for examples/pistol.json — detailed pistol with separate magazine + animations.
import fs from 'node:fs';

const r = (v, d = 5) => { const m = Math.pow(10, d); return Math.round(v * m) / m; };
const pt = (p) => [r(p[0]), r(p[1])];
const pt3 = (p) => [r(p[0]), r(p[1]), r(p[2])];
const rotZ = (p, deg, origin = [0, 0]) => {
  const a = deg * Math.PI / 180, c = Math.cos(a), s = Math.sin(a);
  const x = p[0] - origin[0], y = p[1] - origin[1];
  return [origin[0] + x * c - y * s, origin[1] + x * s + y * c];
};

// ---------- materials ----------
const MAT = {
  slide:     { color: '#6f7887', metallic: 0.95, roughness: 0.27 },
  slideDark: { color: '#333843', metallic: 0.92, roughness: 0.34 },
  frame:     { color: '#383c44', metallic: 0.55, roughness: 0.40 },
  polymer:   { color: '#24272d', metallic: 0.06, roughness: 0.58 },
  steel:     { color: '#d2d6dc', metallic: 1.00, roughness: 0.16 },
  steelDark: { color: '#aab0bb', metallic: 1.00, roughness: 0.24 },
  brass:     { color: '#d8ae52', metallic: 1.00, roughness: 0.20 },
  copper:    { color: '#d07e48', metallic: 1.00, roughness: 0.26 },
  wood:      { color: '#382015', metallic: 0.00, roughness: 0.38 },
  woodDark:  { color: '#22130d', metallic: 0.00, roughness: 0.55 },
  follower:  { color: '#d4581f', metallic: 0.00, roughness: 0.50 },
  sight:     { color: '#14171c', metallic: 0.70, roughness: 0.35 },
  dotGreen:  { color: '#7dff9a', emissive: '#38c060', metallic: 0.0, roughness: 0.3 },
  flash:     { color: '#ffc46b', emissive: '#ff7a1a', metallic: 0.0, roughness: 0.5 },
  flashJet:  { color: '#ffb347', emissive: '#ff5a10', metallic: 0.0, roughness: 0.5 },
  stand:     { color: '#30353f', metallic: 0.75, roughness: 0.32 },
  ground:    { color: '#0f1219', metallic: 0.30, roughness: 0.48 },
};

// ---------- mesh helpers ----------
const extrude = (points, depth, bevel = 0, holes = null) => {
  const m = { type: 'extrude', points: points.map(pt), depth: r(depth), bevel: r(bevel) };
  if (holes) m.holes = holes.map(h => h.map(pt));
  return m;
};
const lathe = (profile, segments = 32, smooth = true) => ({ type: 'lathe', profile: profile.map(pt), segments, smooth });
const box = (size) => ({ type: 'box', size: Array.isArray(size) ? size.map(v => r(v)) : r(size) });
const cyl = (radius, height, segments = 24, caps = true) => ({ type: 'cylinder', radius: r(radius), height: r(height), segments, caps });
const sphere = (radius, segments = 24, rings = 12) => ({ type: 'sphere', radius: r(radius), segments, rings });

const node = (id, mesh, material, extra = {}) => {
  const n = { id };
  Object.assign(n, extra);
  if (mesh) n.mesh = mesh;
  if (material) n.material = material;
  return n;
};

// ---------- geometry ----------
// Frame (polymer lower) — one extrusion in XY, thickness 26 mm.
const framePts = [
  [-0.092, 0.092], [-0.106, 0.097], [-0.112, 0.093], [-0.104, 0.084], [-0.096, 0.074],
  [-0.100, 0.060], [-0.109, 0.032], [-0.113, 0.014], [-0.110, 0.006],
  [-0.104, 0.001], [-0.060, 0.000], [-0.051, 0.004], [-0.045, 0.014],
  [-0.040, 0.032], [-0.034, 0.048], [-0.029, 0.064], [-0.026, 0.076],
  [0.000, 0.074], [0.020, 0.074], [0.050, 0.076], [0.072, 0.078],
  [0.076, 0.083], [0.076, 0.092],
];
const frameMesh = extrude(framePts, 0.026, 0.003);

// Trigger guard — extrusion with a hole (true flat guard).
const guardOuter = [
  [0.010, 0.086], [0.021, 0.074], [0.028, 0.060], [0.026, 0.048], [0.016, 0.039],
  [0.002, 0.034], [-0.012, 0.033], [-0.023, 0.037], [-0.030, 0.048], [-0.033, 0.064], [-0.033, 0.086],
];
const guardHole = [
  [0.0115, 0.080], [0.0165, 0.072], [0.0225, 0.060], [0.021, 0.0505], [0.013, 0.044],
  [0.001, 0.0398], [-0.011, 0.0387], [-0.0205, 0.042], [-0.0259, 0.0505], [-0.0284, 0.064], [-0.0284, 0.080],
];
const guardMesh = extrude(guardOuter, 0.014, 0.0018, [guardHole]);

// Trigger — relative to pivot [0.000, 0.080, 0].
const triggerPivot = [0.000, 0.080, 0];
const triggerMesh = extrude([
  [0.000, 0.000], [0.010, 0.000], [0.012, -0.008], [0.011, -0.016], [0.007, -0.024],
  [0.001, -0.030], [-0.002, -0.032], [0.000, -0.028], [0.003, -0.022],
  [0.004, -0.015], [0.001, -0.008], [-0.002, -0.003],
], 0.007, 0.001);

// Slide — extrusion with ejection port window, 26 mm thick.
const slidePts = [
  [-0.098, 0.092], [0.082, 0.092], [0.085, 0.098], [0.083, 0.118], [0.076, 0.122],
  [-0.092, 0.122], [-0.098, 0.117],
];
const portHole = [
  [0.004, 0.101], [0.040, 0.101], [0.043, 0.104], [0.043, 0.1145], [0.040, 0.1175], [0.004, 0.1175],
];
const slideMesh = extrude(slidePts, 0.026, 0.0032, [portHole]);

// Barrel — lathe, axis +Y rotated to +X, bore + recessed crown.
const barrelProfile = [
  [0.0, 0.0], [0.0072, 0.0], [0.0076, 0.0015], [0.0076, 0.011], [0.0072, 0.013],
  [0.0066, 0.013], [0.0066, 0.074], [0.0062, 0.076], [0.0062, 0.086], [0.0058, 0.088],
  [0.0052, 0.090], [0.0036, 0.090], [0.0036, 0.074], [0.0, 0.074],
];
const barrelMesh = lathe(barrelProfile, 40, true);

// Hammer — relative to pivot [-0.098, 0.108, 0].
const hammerPivot = [-0.094, 0.106, 0];
const hammerMesh = extrude([
  [-0.006, -0.012], [0.006, -0.012], [0.010, 0.004], [0.014, 0.012], [0.012, 0.020],
  [0.004, 0.026], [-0.004, 0.026], [-0.010, 0.022], [-0.012, 0.016], [-0.008, 0.012],
  [-0.004, 0.008], [-0.006, 0.002],
], 0.010, 0.0012);

// Grip panels (walnut) — rounded plate rotated with grip angle (-14 deg) around grip top center.
const GRIP_ANGLE = -14;
const gripTop = [-0.059, 0.088];
const panelLocal = [
  [-0.020, -0.019], [0.020, -0.019], [0.023, -0.025], [0.022, -0.057],
  [0.017, -0.064], [-0.017, -0.064], [-0.022, -0.057], [-0.023, -0.025],
];
const panelWorld = panelLocal.map(p => rotZ(p, GRIP_ANGLE, [0, 0]).map((v, i) => v + gripTop[i]));
const panelMesh = extrude(panelWorld, 0.0055, 0.0018);

// Grip screw — lathe along +Y (head + shaft), rotated to Z.
const screwProfile = [
  [0.0, -0.001], [0.0042, -0.001], [0.0044, 0.0], [0.0044, 0.0012], [0.0036, 0.0020],
  [0.0016, 0.0022], [0.0016, 0.0032], [0.0, 0.0032],
];
const screwMesh = lathe(screwProfile, 24, true);

// Magazine (separate node): local coordinates, pivot at top of magazine.
const MAG_P0 = [-0.060, 0.090, 0];
const magBodyMesh = extrude([
  [-0.015, -0.008], [0.015, -0.008], [0.015, -0.080], [-0.015, -0.080],
], 0.0175, 0.0015);
const magBaseMesh = extrude([
  [-0.015, -0.079], [0.015, -0.079], [0.0175, -0.083], [0.0175, -0.090],
  [0.013, -0.094], [-0.013, -0.094], [-0.0175, -0.090], [-0.0175, -0.083],
], 0.024, 0.0022);

// Cartridge (9x19-ish): case + bullet lathes along +Y (rotated to +X in nodes).
const caseProfile = [
  [0.0, 0.0], [0.0052, 0.0], [0.0052, 0.0012], [0.0049, 0.0018], [0.0049, 0.0175],
  [0.0046, 0.0192], [0.0042, 0.0205], [0.0, 0.0205],
];
const bulletProfile = [
  [0.0, 0.0195], [0.0042, 0.0195], [0.0042, 0.0225], [0.0039, 0.0252],
  [0.0030, 0.0278], [0.0017, 0.0298], [0.0, 0.0308],
];
const caseMesh = lathe(caseProfile, 24, true);
const bulletMesh = lathe(bulletProfile, 24, true);

// Muzzle flash — bright core + 6 radial jets (star silhouette), built along +Y and pointed +X by node rotation.
const flashCoreMesh = lathe([
  [0.0, 0.0], [0.012, 0.002], [0.016, 0.008], [0.012, 0.014], [0.006, 0.022],
  [0.002, 0.032], [0.0, 0.038],
], 20, true);
const flashJetMesh = lathe([
  [0.0, 0.0], [0.0040, 0.003], [0.0034, 0.012], [0.0018, 0.028], [0.0006, 0.040], [0.0, 0.045],
], 12, true);

// ---------- hierarchy ----------
const slideChildren = [];
// Slide serrations: 8 slanted ridges per side.
for (let i = 0; i < 8; i++) {
  const x = -0.086 + i * 0.0038;
  slideChildren.push(node(`slide_serr_${i}a`, box([0.0018, 0.020, 0.0024]), MAT.slideDark, {
    position: [r(x), 0.107, 0.0132], rotation: [0, 0, 10],
  }));
  slideChildren.push(node(`slide_serr_${i}b`, box([0.0018, 0.020, 0.0024]), MAT.slideDark, {
    position: [r(x), 0.107, -0.0132], rotation: [0, 0, 10],
  }));
}
// Sights (on slide, so they recoil with it).
slideChildren.push(node('front_sight', box([0.006, 0.005, 0.0032]), MAT.sight, { position: [0.066, 0.1245, 0] }));
slideChildren.push(node('front_dot', sphere(0.0011, 14, 8), MAT.dotGreen, { position: [0.0692, 0.1248, 0] }));
slideChildren.push(node('rear_sight_l', box([0.008, 0.006, 0.0045]), MAT.sight, { position: [-0.085, 0.125, 0.0048] }));
slideChildren.push(node('rear_sight_r', box([0.008, 0.006, 0.0045]), MAT.sight, { position: [-0.085, 0.125, -0.0048] }));
slideChildren.push(node('rear_dot_l', sphere(0.0010, 14, 8), MAT.dotGreen, { position: [-0.0809, 0.1252, 0.0048] }));
slideChildren.push(node('rear_dot_r', sphere(0.0010, 14, 8), MAT.dotGreen, { position: [-0.0809, 0.1252, -0.0048] }));
slideChildren.push(node('extractor', box([0.020, 0.0032, 0.0018]), MAT.steel, { position: [-0.006, 0.1125, 0.0132] }));

const slideNode = node('slide', slideMesh, MAT.slide, { children: slideChildren });

// Trigger guard, trigger, hammer, barrel, panels, rail, controls.
const frameChildren = [];
frameChildren.push(node('trigger_guard', guardMesh, MAT.frame, { position: [0, 0, 0] }));
frameChildren.push(node('trigger', triggerMesh, MAT.steelDark, {
  position: triggerPivot,
  children: [],
}));
frameChildren.push(node('hammer', hammerMesh, MAT.steelDark, { position: hammerPivot }));
frameChildren.push(node('barrel', barrelMesh, MAT.steel, { position: [-0.004, 0.104, 0], rotation: [0, 0, -90] }));

// Grip panels + screws.
for (const [tag, sz] of [['r', 1], ['l', -1]]) {
  frameChildren.push(node(`grip_panel_${tag}`, panelMesh, MAT.wood, { position: [0, 0, r(sz * 0.0145)] }));
  // three decorative grooves along the wood panel
  for (let gi = 0; gi < 3; gi++) {
    const u = -0.010 + gi * 0.010;
    const w = rotZ([u, -0.0415], GRIP_ANGLE, [0, 0]).map((q, i) => q + gripTop[i]);
    frameChildren.push(node(`grip_groove_${tag}_${gi}`, box([0.0012, 0.036, 0.0008]), MAT.woodDark, {
      position: [r(w[0]), r(w[1]), r(sz * 0.01745)], rotation: [0, 0, GRIP_ANGLE],
    }));
  }
  for (const [k, v] of [['top', -0.030], ['bot', -0.053]]) {
    const w = rotZ([0, v], GRIP_ANGLE, [0, 0]).map((q, i) => q + gripTop[i]);
    frameChildren.push(node(`grip_screw_${tag}_${k}`, screwMesh, MAT.steel, {
      position: [r(w[0]), r(w[1]), r(sz * 0.0172)],
      rotation: [r(sz * 90), 0, 0],
    }));
  }
}

// Picatinny-style rail ribs under the dust cover.
for (let i = 0; i < 5; i++) {
  frameChildren.push(node(`rail_${i}`, box([0.0045, 0.005, 0.0295]), MAT.frame, {
    position: [r(0.032 + i * 0.008), 0.0725, 0],
  }));
}
// Magazine release button (camera side).
frameChildren.push(node('mag_release', cyl(0.0042, 0.0052, 24, true), MAT.steelDark, {
  position: [-0.031, 0.069, 0.0152], rotation: [90, 0, 0],
}));

const frameNode = node('frame', frameMesh, MAT.frame, { children: frameChildren });

// Magazine children (local to mag node).
const magChildren = [];
magChildren.push(node('mag_base', magBaseMesh, MAT.polymer, { position: [0, 0, 0] }));
magChildren.push(node('mag_follower', box([0.026, 0.006, 0.0135]), MAT.follower, { position: [0, -0.005, 0] }));
for (const [idx, y] of [[1, 0.003], [2, -0.0065]]) {
  magChildren.push(node(`round_${idx}`, null, null, {
    position: [-0.0145, y, 0], rotation: [0, 0, -90],
    children: [
      node(`round_${idx}_case`, caseMesh, MAT.brass, { position: [0, 0, 0] }),
      node(`round_${idx}_bullet`, bulletMesh, MAT.copper, { position: [0, 0, 0] }),
    ],
  }));
}
const magNode = node('mag', magBodyMesh, MAT.polymer, {
  position: MAG_P0, rotation: [0, 0, GRIP_ANGLE], children: magChildren,
});

// Muzzle flash (hidden by default; visible track in "fire").
const flashChildren = [
  node('flash_core', flashCoreMesh, MAT.flash, { rotation: [0, 0, -90] }),
];
for (let k = 0; k < 6; k++) {
  flashChildren.push(node(`flash_jet_${k}`, flashJetMesh, MAT.flashJet, {
    position: [0.004, 0, 0], rotation: [k * 60, 0, -35],
  }));
}
flashChildren.push(node('muzzle_light', null, null, {
  position: [0.012, 0, 0],
  light: { type: 'point', color: '#ffb060', intensity: 0, range: 0.8 },
}));
const flashNode = node('muzzle_flash', null, null, {
  position: [0.086, 0.104, 0], scale: 0.05, visible: false, children: flashChildren,
});

// Ejected casing (hidden; animated in "fire").
const casingNode = node('casing', caseMesh, MAT.brass, {
  position: [0.020, 0.112, 0.010], rotation: [0, 0, -90], visible: false,
});

const pistolNode = {
  id: 'pistol', position: [0, 0, 0],
  children: [frameNode, slideNode, magNode, flashNode, casingNode],
};

// ---------- animations ----------
const V3 = (x, y, z) => [r(x), r(y), r(z)];
const P_DROP = V3(MAG_P0[0] - 0.040, MAG_P0[1] - 0.230, 0);
// 105 mm drop along the grip axis (world offset of local (0,-0.105) rotated by -14 deg)
const P_INSPECT = V3(MAG_P0[0] - 0.0254, MAG_P0[1] - 0.1019, 0);
const P_OVER = V3(MAG_P0[0] + 0.00097, MAG_P0[1] + 0.00388, 0);

const clips = {
  idle: {
    duration: 4.0, loop: 'loop',
    tracks: [
      { node: 'pistol', property: 'position', keys: [[0, [0, 0, 0]], [2.0, [0, 0.004, 0], 'easeInOutSine'], [4.0, [0, 0, 0], 'easeInOutSine']] },
      { node: 'pistol', property: 'rotation', keys: [[0, [0, 0, 0]], [1.4, [0.7, 0.5, 0], 'easeInOutSine'], [2.8, [0, -0.4, -0.5], 'easeInOutSine'], [4.0, [0, 0, 0], 'easeInOutSine']] },
    ],
  },
  fire: {
    duration: 0.9, loop: 'once',
    tracks: [
      // recoil impulse of the whole pistol
      { node: 'pistol', property: 'position', keys: [[0, [0, 0, 0]], [0.055, [0, 0, 0], 'easeOutCubic'], [0.075, [-0.004, 0.007, 0], 'easeOutCubic'], [0.30, [0, 0, 0], 'easeInOutCubic'], [0.9, [0, 0, 0]]] },
      { node: 'pistol', property: 'rotation', keys: [[0, [0, 0, 0]], [0.06, [0, 0, 0], 'easeOutCubic'], [0.085, [0, 0, 2.4], 'easeOutCubic'], [0.32, [0, 0, 0], 'easeInOutCubic'], [0.9, [0, 0, 0]]] },
      // slide cycle
      { node: 'slide', property: 'position', keys: [[0, [0, 0, 0]], [0.05, [0, 0, 0], 'easeOutCubic'], [0.10, [-0.032, 0, 0], 'easeOutCubic'], [0.13, [-0.032, 0, 0], 'easeInCubic'], [0.22, [0, 0, 0], 'easeOutCubic'], [0.9, [0, 0, 0]]] },
      // hammer: cock, release, recock by slide, ease down
      { node: 'hammer', property: 'rotation', keys: [[0, [0, 0, 0]], [0.02, [0, 0, 0], 'easeOutCubic'], [0.05, [0, 0, 34], 'easeOutCubic'], [0.06, [0, 0, 34], 'easeInCubic'], [0.075, [0, 0, 0], 'easeInCubic'], [0.14, [0, 0, 0]], [0.19, [0, 0, 34], 'easeOutCubic'], [0.55, [0, 0, 34], 'easeInOutCubic'], [0.75, [0, 0, 0], 'easeInOutCubic'], [0.9, [0, 0, 0]]] },
      // trigger
      { node: 'trigger', property: 'rotation', keys: [[0, [0, 0, 0]], [0.015, [0, 0, 0], 'easeOutCubic'], [0.045, [0, 0, -12], 'easeOutCubic'], [0.18, [0, 0, -12], 'easeInOutCubic'], [0.28, [0, 0, 0], 'easeInOutCubic'], [0.9, [0, 0, 0]]] },
      // muzzle flash
      { node: 'muzzle_flash', property: 'visible', keys: [[0, false, 'step'], [0.054, true, 'step'], [0.092, false, 'step'], [0.9, false]] },
      { node: 'muzzle_flash', property: 'scale', keys: [[0, 0.05, 'step'], [0.055, 0.75, 'step'], [0.07, 1.05, 'step'], [0.085, 0.7, 'step'], [0.095, 0.05, 'step'], [0.9, 0.05]] },
      { node: 'muzzle_flash', property: 'rotation', keys: [[0, [0, 0, 0], 'step'], [0.054, [0, 0, 0], 'step'], [0.07, [28, 0, 0], 'step'], [0.095, [56, 0, 0], 'step'], [0.9, [0, 0, 0]]] },
      { node: 'flash_core', property: 'opacity', keys: [[0, 0.0, 'step'], [0.054, 1.0, 'step'], [0.075, 0.7, 'step'], [0.092, 0.0, 'step'], [0.9, 0.0]] },
      { node: 'muzzle_light', property: 'intensity', keys: [[0, 0, 'step'], [0.054, 9, 'step'], [0.085, 2, 'step'], [0.095, 0, 'step'], [0.9, 0]] },
      // ejected casing
      { node: 'casing', property: 'visible', keys: [[0, false, 'step'], [0.055, true, 'step'], [0.42, false, 'step'], [0.9, false]] },
      { node: 'casing', property: 'position', keys: [[0, [0.020, 0.112, 0.010]], [0.055, [0.020, 0.112, 0.010], 'easeOutQuad'], [0.22, [0.075, 0.158, 0.070], 'easeOutQuad'], [0.32, [0.115, 0.135, 0.115], 'easeInQuad'], [0.42, [0.140, 0.085, 0.145], 'easeInQuad'], [0.5, [0.148, 0.055, 0.158], 'linear'], [0.55, [0.020, 0.112, 0.010]]] },
      { node: 'casing', property: 'rotation', keys: [[0, [0, 0, -90]], [0.055, [0, 0, -90], 'linear'], [0.42, [0, 250, -400], 'linear'], [0.55, [0, 0, -90]]] },
    ],
  },
  inspect: {
    duration: 5.0, loop: 'once',
    tracks: [
      // rack the slide: pull -> hold -> release -> bounce
      { node: 'slide', property: 'position', keys: [[0, [0, 0, 0]], [0.5, [0, 0, 0], 'easeOutCubic'], [1.0, [-0.032, 0, 0], 'easeOutCubic'], [1.45, [-0.032, 0, 0], 'easeInCubic'], [1.65, [0, 0, 0], 'easeOutCubic'], [1.85, [-0.012, 0, 0], 'easeInCubic'], [1.98, [0, 0, 0], 'linear'], [5.0, [0, 0, 0]]] },
      { node: 'hammer', property: 'rotation', keys: [[0, [0, 0, 0]], [0.75, [0, 0, 34], 'easeOutCubic'], [1.55, [0, 0, 34], 'easeInCubic'], [1.72, [0, 0, 0], 'easeInOutCubic'], [2.0, [0, 0, 0], 'easeOutCubic'], [2.15, [0, 0, 34], 'easeInOutCubic'], [2.55, [0, 0, 34], 'easeOutCubic'], [2.72, [0, 0, 0], 'linear'], [5.0, [0, 0, 0]]] },
      { node: 'trigger', property: 'rotation', keys: [[0, [0, 0, 0]], [1.55, [0, 0, 0], 'easeOutCubic'], [1.68, [0, 0, -9], 'easeInOutCubic'], [1.85, [0, 0, 0], 'linear'], [5.0, [0, 0, 0]]] },
      // mag check: slide out 58 mm, tilt, push back with a click
      { node: 'mag', property: 'position', keys: [[0, MAG_P0], [2.15, MAG_P0, 'easeInOutCubic'], [2.65, P_INSPECT, 'easeInOutCubic'], [3.35, P_INSPECT, 'easeInOutCubic'], [3.85, MAG_P0, 'easeOutCubic'], [3.95, P_OVER, 'easeInCubic'], [4.10, MAG_P0, 'easeInOutCubic'], [5.0, MAG_P0]] },
      { node: 'mag', property: 'rotation', keys: [[0, [0, 0, GRIP_ANGLE]], [2.15, [0, 0, GRIP_ANGLE], 'easeInOutCubic'], [2.65, [0, 0, -20]], [3.35, [0, 0, -20], 'easeInOutCubic'], [3.85, [0, 0, GRIP_ANGLE], 'linear'], [5.0, [0, 0, GRIP_ANGLE]]] },
    ],
  },
  reload: {
    duration: 2.8, loop: 'once',
    tracks: [
      // slide locks back at start, releases after new mag is in
      { node: 'slide', property: 'position', keys: [[0, [0, 0, 0]], [0.1, [0, 0, 0], 'easeOutCubic'], [0.25, [-0.032, 0, 0], 'easeInOutCubic'], [1.42, [-0.032, 0, 0], 'easeInCubic'], [1.62, [0, 0, 0], 'easeOutCubic'], [1.75, [-0.010, 0, 0], 'easeInCubic'], [1.86, [0, 0, 0], 'linear'], [2.8, [0, 0, 0]]] },
      { node: 'hammer', property: 'rotation', keys: [[0, [0, 0, 0]], [0.25, [0, 0, 34], 'easeInOutCubic'], [1.45, [0, 0, 34], 'easeInCubic'], [1.58, [0, 0, 0], 'easeInOutCubic'], [1.80, [0, 0, 0], 'easeOutCubic'], [1.95, [0, 0, 34], 'easeInOutCubic'], [2.25, [0, 0, 34], 'easeInCubic'], [2.40, [0, 0, 0], 'linear'], [2.8, [0, 0, 0]]] },
      { node: 'trigger', property: 'rotation', keys: [[0, [0, 0, 0]], [1.62, [0, 0, 0], 'easeOutCubic'], [1.72, [0, 0, -11], 'easeInOutCubic'], [1.88, [0, 0, 0], 'easeOutCubic'], [2.28, [0, 0, 0], 'easeOutCubic'], [2.42, [0, 0, -11], 'easeInOutCubic'], [2.56, [0, 0, 0], 'linear'], [2.8, [0, 0, 0]]] },
      // mag drops away, new mag rises and clicks in (drops behind the floor between passes)
      { node: 'mag', property: 'position', keys: [[0, MAG_P0], [0.12, MAG_P0, 'easeInQuad'], [0.42, P_DROP, 'easeInOutCubic'], [0.95, P_DROP, 'easeOutCubic'], [1.38, MAG_P0, 'easeOutCubic'], [1.48, P_OVER, 'easeInOutCubic'], [1.62, MAG_P0, 'linear'], [2.8, MAG_P0]] },
      { node: 'mag', property: 'rotation', keys: [[0, [0, 0, GRIP_ANGLE]], [0.12, [0, 0, GRIP_ANGLE], 'easeOutQuad'], [0.42, [0, -8, -30], 'linear'], [0.95, [0, 0, -24], 'easeOutCubic'], [1.38, [0, 4, -18], 'easeInCubic'], [1.48, [0, 0, GRIP_ANGLE], 'linear'], [2.8, [0, 0, GRIP_ANGLE]]] },
      // small jolt when slide slams home
      { node: 'pistol', property: 'rotation', keys: [[0, [0, 0, 0]], [1.6, [0, 0, 0], 'easeOutCubic'], [1.66, [0, 0, -1.2], 'easeInOutCubic'], [1.82, [0, 0, 0.4], 'easeInOutCubic'], [2.0, [0, 0, 0], 'linear'], [2.8, [0, 0, 0]]] },
    ],
  },
};

const scene = {
  version: 1,
  name: 'pistol',
  description: 'Детализированный пистолет на подставке: затвор с окном выброса, насечками и целиком, ствол (lathe) с дульным срезом, рамка, спусковая скоба с окном, крючок, курок, прицельные приспособления со светящимися точками, планка Пикатинни, деревянные накладки с винтами и канавками. Магазин — отдельный узел mag (корпус, основание, оранжевый подаватель, два патрона из латуни и меди). Клипы: idle, inspect (передёргивание затвора, взвод курка, проверка магазина), reload (падение магазина, вставка нового, досылание затвора), fire (откат затвора, вспышка-звезда с светом, выброс гильзы, отдача).',
  render: {
    width: 1200, height: 800,
    background: { top: '#27324c', bottom: '#07090f' },
    ssaa: 2,
    shadows: true,
    exposure: 1.05,
    environment: true,
    envIntensity: 1.5,
    ambient: { color: '#8ea4ff', intensity: 0.16 },
  },
  camera: { position: [0.265, 0.320, 0.600], target: [0.008, 0.145, 0], fov: 26.5 },
  lights: [
    { id: 'key',  type: 'directional', direction: [0.55, -0.85, -0.65], color: '#fff1dc', intensity: 4.0, shadow: true },
    { id: 'rim',  type: 'directional', direction: [-0.55, -0.30, 0.80], color: '#6fa8ff', intensity: 3.2, shadow: false },
    { id: 'fill', type: 'directional', direction: [-0.70, -0.15, -0.75], color: '#ffb27a', intensity: 0.8, shadow: false },
    { id: 'accent', type: 'point', position: [-0.16, 0.22, 0.20], color: '#ffd2a6', intensity: 2.2, range: 1.1 },
  ],
  nodes: [
    node('ground', { type: 'plane', size: 30 }, MAT.ground, { position: [0, 0, 0] }),
    // display stand holds the pistol so the magazine can drop free below the grip
    node('stand_post', cyl(0.013, 0.197, 36, true), MAT.stand, { position: [0.050, 0.1085, 0] }),
    node('stand_base', cyl(0.044, 0.010, 56, true), MAT.stand, { position: [0.050, 0.005, 0] }),
    node('stand_collar', { type: 'torus', radius: 0.013, tube: 0.0018, segments: 44, tubeSegments: 12 }, MAT.brass, { position: [0.050, 0.198, 0] }),
    node('stand_ring', { type: 'torus', radius: 0.041, tube: 0.0018, segments: 56, tubeSegments: 12 }, MAT.brass, { position: [0.050, 0.0105, 0] }),
    // rig raises the whole pistol by 13 cm (animations move the child "pistol")
    {
      id: 'rig', position: [0, 0.13, 0],
      children: [pistolNode],
    },
  ],
  animations: {
    clips,
    autoplay: 'idle',
    timeline: [
      { at: 0.0, action: 'play', clip: 'idle' },
      { at: 1.6, action: 'crossfade', clip: 'fire', duration: 0.04 },
      { at: 2.8, action: 'crossfade', clip: 'inspect', duration: 0.35 },
      { at: 8.2, action: 'crossfade', clip: 'reload', duration: 0.30 },
      { at: 11.4, action: 'crossfade', clip: 'fire', duration: 0.04 },
      { at: 12.6, action: 'crossfade', clip: 'idle', duration: 0.45 },
    ],
  },
};

fs.writeFileSync(new URL('../examples/pistol.json', import.meta.url), JSON.stringify(scene, null, 2) + '\n');
console.log('wrote examples/pistol.json, nodes:', JSON.stringify(scene).match(/"id":/g).length);
