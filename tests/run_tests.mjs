// SceneForge automated tests (no external dependencies)
// Run: D:\AI\tools\node\node.exe tests\run_tests.mjs
import { spawnSync, spawn } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';
import zlib from 'node:zlib';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const exe = path.join(root, 'build', 'sceneforge.exe');
const exeMcp = path.join(root, 'build', 'sceneforge-mcp.exe');
const exeGui = path.join(root, 'build', 'sceneforge-gui.exe');
const exeConnect = path.join(root, 'build', 'sceneforge-connect.exe');
const exeMcpClient = path.join(root, 'build', 'mcp-client.exe');
const exeSetup = path.join(root, 'build', 'sceneforge-setup.exe');
const tmp = path.join(root, 'build', 'test_tmp');

let passed = 0, failed = 0;
const failures = [];
function check(cond, name, detail = '') {
  if (cond) { passed++; console.log(`  ok   ${name}`); }
  else { failed++; failures.push(name + (detail ? ` — ${detail}` : '')); console.log(`  FAIL ${name}${detail ? ' — ' + detail : ''}`); }
}
function section(t) { console.log(`\n== ${t} ==`); }

function run(args, opts = {}) {
  const r = spawnSync(exe, args, { cwd: root, encoding: 'utf8', timeout: 120000, ...opts });
  return { status: r.status, stdout: r.stdout || '', stderr: r.stderr || '', error: r.error };
}
function runExe(bin, args, opts = {}) {
  const r = spawnSync(bin, args, { cwd: root, encoding: 'utf8', timeout: 120000, ...opts });
  return { status: r.status, stdout: r.stdout || '', stderr: r.stderr || '', error: r.error };
}
// Async variant: needed when the test process itself hosts an HTTP server (spawnSync would block it).
function runExeAsync(bin, args, opts = {}) {
  return new Promise((resolve) => {
    const p = spawn(bin, args, { cwd: root, stdio: ['ignore', 'pipe', 'pipe'], windowsHide: true, ...opts });
    const out = [], err = [];
    let done = false;
    const timer = setTimeout(() => { try { p.kill(); } catch {} }, opts.timeout || 180000);
    p.stdout.on('data', (d) => out.push(d));
    p.stderr.on('data', (d) => err.push(d));
    const finish = (status) => { if (done) return; done = true; clearTimeout(timer); resolve({ status, stdout: Buffer.concat(out).toString('utf8'), stderr: Buffer.concat(err).toString('utf8') }); };
    p.on('close', (code) => finish(code));
    p.on('error', () => finish(-1));
  });
}
function pngInfo(buf) {
  if (buf.length < 24) return null;
  const sig = [0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a];
  for (let i = 0; i < 8; i++) if (buf[i] !== sig[i]) return null;
  if (buf.toString('ascii', 12, 16) !== 'IHDR') return null;
  return { width: buf.readUInt32BE(16), height: buf.readUInt32BE(20), bitDepth: buf[24], colorType: buf[25] };
}
function readPng(p) {
  if (!fs.existsSync(p)) return null;
  return pngInfo(fs.readFileSync(p));
}
// Minimal 8-bit RGB/RGBA PNG decoder (adaptive filters + zlib) for pixel-level render checks.
function decodePng(p) {
  if (!fs.existsSync(p)) return null;
  const buf = fs.readFileSync(p);
  const info = pngInfo(buf);
  if (!info || info.bitDepth !== 8) return null;
  const ch = info.colorType === 6 ? 4 : info.colorType === 2 ? 3 : 0;
  if (!ch) return null;
  let off = 8;
  const idat = [];
  while (off + 8 <= buf.length) {
    const len = buf.readUInt32BE(off);
    const type = buf.toString('ascii', off + 4, off + 8);
    if (type === 'IDAT') idat.push(buf.subarray(off + 8, off + 8 + len));
    off += 12 + len;
  }
  const raw = zlib.inflateSync(Buffer.concat(idat));
  const w = info.width, h = info.height, stride = w * ch;
  const out = Buffer.alloc(stride * h);
  const paeth = (a, b, c) => { const q = a + b - c, pa = Math.abs(q - a), pb = Math.abs(q - b), pc = Math.abs(q - c); return pa <= pb && pa <= pc ? a : pb <= pc ? b : c; };
  for (let y = 0; y < h; y++) {
    const f = raw[y * (stride + 1)];
    const row = raw.subarray(y * (stride + 1) + 1, (y + 1) * (stride + 1));
    for (let x = 0; x < stride; x++) {
      const a = x >= ch ? out[y * stride + x - ch] : 0;
      const b = y > 0 ? out[(y - 1) * stride + x] : 0;
      const c = (x >= ch && y > 0) ? out[(y - 1) * stride + x - ch] : 0;
      let v = row[x];
      if (f === 1) v += a; else if (f === 2) v += b; else if (f === 3) v += (a + b) >> 1; else if (f === 4) v += paeth(a, b, c);
      out[y * stride + x] = v & 255;
    }
  }
  const lum = (x, y) => { const i = (y * w + x) * ch; return 0.2126 * out[i] + 0.7152 * out[i + 1] + 0.0722 * out[i + 2]; };
  return { width: w, height: h, channels: ch, data: out, lum };
}

fs.rmSync(tmp, { recursive: true, force: true });
fs.mkdirSync(tmp, { recursive: true });
// Isolate the tests from a real user settings file (build\sceneforge-gui.settings.json) and
// from SCENEFORGE_WORKS: by default no works folder is configured; works tests pass --works/--settings.
delete process.env.SCENEFORGE_WORKS;
process.env.SCENEFORGE_SETTINGS = path.join(tmp, 'no_settings.json');

// ---------------------------------------------------------------
section('CLI basics');
{
  const v = run(['version']);
  check(v.status === 0 && /SceneForge 1\.1\.0/.test(v.stdout), 'version prints version');
  const h = run(['help']);
  check(h.status === 0 && h.stdout.includes('validate') && h.stdout.includes('render') && h.stdout.includes('mcp'), 'help prints usage (utf-8)');
  const u = run(['frobnicate']);
  check(u.status === 1 && /unknown command/.test(u.stderr), 'unknown command returns exit 1');
}

// ---------------------------------------------------------------
section('Examples validate');
const examples = ['basic', 'product', 'animation', 'showcase', 'robot', 'pistol'];
for (const name of examples) {
  const r = run(['validate', `examples/${name}.json`]);
  check(r.status === 0 && r.stdout.includes('OK:'), `examples/${name}.json is valid`, r.stdout.trim().split('\n').pop());
  const i = run(['info', `examples/${name}.json`]);
  check(i.status === 0 && i.stdout.includes('Scene:'), `info examples/${name}.json`, i.stderr);
}

// ---------------------------------------------------------------
section('Validation errors & suggestions');
{
  const bad = {
    version: 1,
    rendr: {},
    nodes: [
      { id: 'a', mesh: { type: 'boks', size: 1 }, colour: '#fff', childrn: [] },
      { id: 'a', mesh: 'sphere', material: { metalic: 0.5 } },
      { id: 'b', parent: 'nosuch', mesh: 'box', light: { type: 'point' } },
      { id: 'c', parent: 'c', mesh: 'box', rotation: [0, 0, 0], quaternion: [0, 0, 0, 1] }
    ],
    animations: {
      clips: {
        walk: {
          duration: 1,
          tracks: [
            { node: 'nosuch', property: 'position', keys: [[0, [0, 0, 0]]] },
            { node: 'bb', property: 'position', keys: [[0, [0, 0, 0]]] },
            { node: 'a', property: 'rotaton', keys: [[0, [0, 0, 0]]] },
            { node: 'a', property: 'rotation', keys: [[0, [0, 0, 0], 'easeInOutCubik']] }
          ]
        }
      },
      autoplay: 'walkk',
      timeline: [{ at: 0, action: 'crossfade', clip: 'no_clip', duration: 0.3 }, { at: 1, action: 'jump' }]
    }
  };
  const p = path.join(tmp, 'bad.json');
  fs.writeFileSync(p, JSON.stringify(bad, null, 2));
  const r = run(['validate', p]);
  const out = r.stdout + r.stderr;
  check(r.status === 2, 'invalid scene returns exit 2');
  check(out.includes("unknown field 'rendr'") && out.includes("did you mean 'render'"), 'unknown top-level field suggests render');
  check(out.includes("did you mean 'box'"), 'bad mesh type suggests box');
  check(out.includes("did you mean 'children'") && out.includes("did you mean 'material.color'"), 'bad node keys suggest children and material.color');
  check(out.includes("did you mean 'metallic'"), 'bad material key suggests metallic');
  check(out.includes('duplicate node id'), 'duplicate id reported');
  check(out.includes("unknown parent node 'nosuch'"), 'unknown parent reported');
  check(out.includes("only one of: 'mesh', 'light', 'gltf'"), 'mesh+light conflict reported');
  check(out.includes('specify either') || out.includes('not both'), 'rotation+quaternion conflict reported');
  check(out.includes('cannot be its own parent'), 'self parent reported');
  check(out.includes("unknown node 'nosuch'") && out.includes("unknown node 'bb'") && out.includes("did you mean 'b'"), 'unknown track node reported, close id suggests b');
  check(out.includes("did you mean 'rotation'"), 'bad property suggests rotation');
  check(out.includes("did you mean 'easeInOutCubic'"), 'bad easing suggests easeInOutCubic');
  check(out.includes("unknown clip 'walkk'") && out.includes("did you mean 'walk'"), 'bad autoplay suggests walk');
  check(out.includes("did you mean 'walk'"), 'bad timeline clip suggests walk');
  check(out.includes("unknown action 'jump'"), 'bad timeline action reported');
  check(out.includes('INVALID:'), 'summary line INVALID');

  // warnings are non-fatal
  const warnScene = {
    version: 1,
    nodes: [{ id: 'x', mesh: { type: 'capsule', radius: 1, height: 1 } }, { id: 'y', quaternion: [0, 0, 0, 3], mesh: 'box' }],
    lights: [{ type: 'point', position: [0, 2, 0] }],
    animations: {
      clips: {
        c: {
          tracks: [
            { node: 'x', property: 'position', keys: [[1, [0, 0, 0]], [0, [0, 1, 0]]] },
            { node: 'x', property: 'scale', keys: [{ time: 0, value: [1, 1, 1] }, { time: 2, value: 2, easing: 'easeOutBounce' }] }
          ]
        }
      },
      timeline: [{ at: 2, action: 'stop' }, { at: 1, action: 'play', clip: 'c' }]
    }
  };
  const wp = path.join(tmp, 'warn.json');
  fs.writeFileSync(wp, JSON.stringify(warnScene));
  const w = run(['validate', wp]);
  check(w.status === 0 && w.stdout.includes('WARN ') && w.stdout.includes('OK:'), 'warnings are non-fatal (exit 0)');
  check(w.stdout.includes('clamped') && w.stdout.includes('not normalized') && w.stdout.includes('sorting automatically'), 'warnings mention capsule clamp, quaternion normalize, auto-sort');
  check(w.stdout.includes('OK:') && w.stdout.includes('warning(s)'), 'warn scene still valid');
}

// ---------------------------------------------------------------
section('Templates (new)');
{
  for (const tpl of ['basic', 'product', 'animation', 'empty']) {
    const p = path.join(tmp, `tpl_${tpl}.json`);
    const r = run(['new', tpl, '-o', p]);
    let ok = r.status === 0 && fs.existsSync(p);
    let jsonOk = false;
    if (ok) {
      try { const j = JSON.parse(fs.readFileSync(p, 'utf8')); jsonOk = j.version === 1; } catch { jsonOk = false; }
      const v = run(['validate', p]);
      ok = ok && jsonOk && v.status === 0;
    }
    check(ok, `template '${tpl}' is created and valid`);
  }
  const bad = run(['new', 'nope']);
  check(bad.status === 1, 'unknown template fails');
}

// ---------------------------------------------------------------
section('New mesh types (extrude/lathe/sweep/helix), visible & environment');
{
  const meshScene = {
    version: 1, name: 'meshes',
    render: { width: 320, height: 240, ssaa: 1, background: { top: '#20293f', bottom: '#080a10' } },
    lights: [
      { type: 'directional', direction: [-0.5, -1, -0.4], color: '#fff4e0', intensity: 2.6, shadow: true },
      { type: 'point', position: [1.5, 2.2, 2.5], color: '#7fa8ff', intensity: 10 }
    ],
    camera: { position: [3.4, 2.5, 4.4], target: [0, 0.5, 0.1], fov: 38 },
    nodes: [
      { id: 'floor', mesh: { type: 'plane', size: 30 }, material: { color: '#2a3140', roughness: 0.9 } },
      { id: 'plate', position: [-2.1, 0.5, 0], rotation: [0, 25, 0],
        mesh: { type: 'extrude', points: [[-0.6, -0.7], [0.6, -0.7], [0.8, 0.1], [0.3, 0.7], [-0.5, 0.7], [-0.8, 0.0]],
                holes: [[[-0.25, -0.2], [0.25, -0.2], [0.25, 0.25], [-0.25, 0.25]]], depth: 0.3, bevel: 0.04 },
        material: { color: '#c9a24a', metallic: 0.9, roughness: 0.3 } },
      { id: 'goblet', position: [-0.7, 0.55, 0.7],
        mesh: { type: 'lathe', profile: [[0.0, -0.5], [0.34, -0.5], [0.34, -0.42], [0.1, -0.3], [0.07, 0.1], [0.22, 0.3], [0.26, 0.46], [0.22, 0.5]], segments: 40, smooth: true },
        material: { color: '#9fb6d8', metallic: 0.85, roughness: 0.22 } },
      { id: 'pipe', position: [0.3, 0.55, 0.9],
        mesh: { type: 'sweep', points: [[-0.6, 0, 0], [-0.2, 0.3, 0.1], [0.25, 0.35, 0.05], [0.6, 0, 0]], radius: 0.07, segments: 14 },
        material: { color: '#d0563a', roughness: 0.5 } },
      { id: 'spring', position: [1.9, 0.62, -0.2],
        mesh: { type: 'helix', radius: 0.28, tube: 0.04, height: 1.1, coils: 6, segments: 10, pointsPerCoil: 18 },
        material: { color: '#b9bfca', metallic: 1.0, roughness: 0.28 } },
      { id: 'hidden', visible: false, mesh: { type: 'box', size: 0.6 }, position: [0, 2.4, 0], material: { color: '#ff0000', emissive: '#ff0000' } }
    ]
  };
  const mp = path.join(tmp, 'meshes.json');
  fs.writeFileSync(mp, JSON.stringify(meshScene, null, 2));
  const mv = run(['validate', mp]);
  check(mv.status === 0 && mv.stdout.includes('OK:') && !mv.stdout.includes('WARN'), 'extrude(holes+bevel)/lathe/sweep/helix scene validates without warnings', mv.stdout.trim());
  const mimg = path.join(tmp, 'meshes.png');
  const mr = run(['render', mp, '-o', mimg]);
  check(mr.status === 0 && readPng(mimg)?.width === 320, 'extrude/lathe/sweep/helix scene renders');
  const mg = path.join(tmp, 'meshes.glb');
  const me = run(['export', mp, '-o', mg, '--fps', '5']);
  check(me.status === 0 && fs.existsSync(mg) && fs.readFileSync(mg).length > 2000, 'new meshes export to GLB');
  const mdesc = run(['info', mp]);
  check(mdesc.status === 0 && (mdesc.stdout.match(/\[mesh:/g) || []).length === 6 && mdesc.stdout.includes('hidden [hidden] [mesh:') && mdesc.stdout.includes('environment=on*1.00'), 'info lists 6 mesh nodes, marks hidden node and environment setting', mdesc.stdout.slice(0, 300));

  // hidden parent hides children (visible inheritance)
  const visScene = (parentVisible, track) => ({
    version: 1, name: 'vis',
    render: { width: 96, height: 72, ssaa: 1, background: '#000000', shadows: false, ambient: { color: '#000000', intensity: 0 }, environment: false },
    camera: { position: [0, 0, 3], target: [0, 0, 0], fov: 40 },
    nodes: [{ id: 'p', visible: parentVisible, children: [{ id: 'c', mesh: { type: 'box', size: 1.4 }, material: { color: '#000000', emissive: '#ffffff' } }] }],
    ...(track ? { animations: { autoplay: 'blink', clips: { blink: { duration: 2, tracks: [{ node: 'p', property: 'visible', keys: [[0, true], [0.5, false], [1.5, true]] }] } } } } : {})
  });
  const renderVis = async (name, scene, time) => {
    const sp = path.join(tmp, name + '.json'); fs.writeFileSync(sp, JSON.stringify(scene));
    const op = path.join(tmp, name + '.png');
    const r = run(['render', sp, '--time', String(time), '-o', op]);
    return { r, buf: fs.existsSync(op) ? fs.readFileSync(op) : null };
  };
  const vShow = await renderVis('vis_show', visScene(true, false), 0);
  const vHide = await renderVis('vis_hide', visScene(false, false), 0);
  check(vShow.r.status === 0 && vHide.r.status === 0 && vShow.buf && vHide.buf && !vShow.buf.equals(vHide.buf), 'visible=false on parent hides emissive child');
  const vT0 = await renderVis('vis_t0', visScene(true, true), 0.2);
  const vT1 = await renderVis('vis_t1', visScene(true, true), 0.8);
  check(vT0.buf && vT1.buf && vT0.buf.equals(vShow.buf) && vT1.buf.equals(vHide.buf), 'visible track: t=0.2 visible, t=0.8 hidden (matches static scenes, byte-exact)');

  // environment toggle changes metal reflections
  const envScene = {
    version: 1, name: 'env',
    render: { width: 96, height: 72, ssaa: 1, background: '#000000', shadows: false, ambient: { color: '#000000', intensity: 0 } },
    camera: { position: [0, 0, 2.4], target: [0, 0, 0], fov: 40 },
    nodes: [{ id: 'ball', mesh: { type: 'sphere', radius: 0.8 }, material: { color: '#ffffff', metallic: 1.0, roughness: 0.15 } }]
  };
  const envOff = path.join(tmp, 'env_off.json'), envOn = path.join(tmp, 'env_on.json');
  fs.writeFileSync(envOff, JSON.stringify({ ...envScene, render: { ...envScene.render, environment: false } }));
  fs.writeFileSync(envOn, JSON.stringify({ ...envScene, render: { ...envScene.render, environment: true, envIntensity: 1.5 } }));
  const eo = path.join(tmp, 'env_off.png'), en = path.join(tmp, 'env_on.png');
  const reo = run(['render', envOff, '-o', eo]);
  const ren = run(['render', envOn, '-o', en]);
  check(reo.status === 0 && ren.status === 0 && !fs.readFileSync(eo).equals(fs.readFileSync(en)), 'environment + envIntensity change metal reflections');
  const reBad = run(['validate', (() => { const p = path.join(tmp, 'env_bad.json'); fs.writeFileSync(p, JSON.stringify({ version: 1, render: { environment: 'yes', envIntensity: 99 }, nodes: [] })); return p; })()]);
  const reOut = reBad.stdout + reBad.stderr;
  check(reBad.status === 2 && reOut.includes('render.environment') && reOut.includes('render.envIntensity'), 'bad environment/envIntensity reported', reOut.slice(0, 200));

  // negative mesh cases
  const badMeshes = {
    version: 1,
    nodes: [
      { id: 'e1', mesh: { type: 'extrude' } },
      { id: 'e2', mesh: { type: 'extrude', points: [[0, 0], [1, 0], [2, 0]] } },
      { id: 'e3', mesh: { type: 'extrude', points: [[0, 0], [2, 2], [2, 0], [0, 1]] } },
      { id: 'l1', mesh: { type: 'lathe' } },
      { id: 'l2', mesh: { type: 'lathe', profile: [[-0.5, 0], [0.5, 0], [0.5, 1]] } },
      { id: 'l3', mesh: { type: 'lathe', profile: [[0, 0], [0, 1]] } },
      { id: 's1', mesh: { type: 'sweep', points: [[0, 0, 0]] } },
      { id: 's2', mesh: { type: 'sweep', points: [[0, 0, 0], [0, 0, 0]] } },
      { id: 'h1', mesh: { type: 'helix', coils: 0 } },
      { id: 'v1', visible: 'yes', mesh: 'box' },
      { id: 't1', mesh: 'box' }
    ],
    animations: { clips: { c: { tracks: [{ node: 't1', property: 'visible', keys: [[0, true], [1, 'no']] }] } } }
  };
  const bmp = path.join(tmp, 'bad_meshes.json');
  fs.writeFileSync(bmp, JSON.stringify(badMeshes));
  const bm = run(['validate', bmp]);
  const bo = bm.stdout + bm.stderr;
  check(bm.status === 2 && bo.includes("nodes[0].mesh.points") && bo.includes('extrude requires'), 'extrude without points reported');
  check(bo.includes('zero area'), 'extrude zero-area polygon reported');
  check(bo.includes('self-intersecting'), 'extrude self-intersecting polygon reported');
  check(bo.includes('lathe requires') && bo.includes('radius must be >= 0') && bo.includes('at least one point with radius > 0'), 'lathe errors reported (missing profile, negative radius, no positive radius)');
  check(bo.includes('at least 2 [x, y, z] points') && bo.includes('at least 2 distinct consecutive points'), 'sweep errors reported');
  check(bo.includes('nodes[8].mesh.coils') && bo.includes('out of range'), 'helix coils out of range reported');
  check(bo.includes('nodes[9].visible') && bo.includes('expected true/false'), 'visible must be boolean');
  check(bo.includes('expected true/false or 0/1'), 'visible track value must be boolean/0/1');

  // sweep with closed + caps false, lathe smooth false, extrude warnings
  const warnMesh = {
    version: 1,
    nodes: [
      { id: 'w1', mesh: { type: 'extrude', points: [[0, 0], [1, 0], [1, 1], [0, 1]], depth: 0.2, bevel: 0.5 } },
      { id: 'w2', mesh: { type: 'sweep', points: [[0, 0, 0], [0, 1, 0], [1, 1, 0]], radius: 0.05, closed: true, caps: false } },
      { id: 'w3', mesh: { type: 'lathe', profile: [[0, 0], [0.5, 0], [0.5, 1], [0, 1]], segments: 16, smooth: false } },
      { id: 'w4', mesh: { type: 'helix', radius: 0.3, tube: 0.2, height: 0.5, coils: 6 } }
    ]
  };
  const wmp = path.join(tmp, 'warn_meshes.json');
  fs.writeFileSync(wmp, JSON.stringify(warnMesh));
  const wm = run(['validate', wmp]);
  check(wm.status === 0 && wm.stdout.includes('bevel') && wm.stdout.includes('clamped') && wm.stdout.includes('helix wire may overlap'), 'extrude bevel clamp + helix overlap warnings are non-fatal', wm.stdout.slice(0, 200));
  const wmR = run(['render', wmp, '--width', '128', '--height', '96', '--ssaa', '1', '-o', path.join(tmp, 'warn_meshes.png')]);
  check(wmR.status === 0 && readPng(path.join(tmp, 'warn_meshes.png'))?.width === 128, 'warn_meshes scene renders');
}

// ---------------------------------------------------------------
section('Software renderer');
{
  const p1 = path.join(tmp, 'anim_t0.png');
  const r1 = run(['render', 'examples/animation.json', '--time', '0', '--width', '240', '--height', '180', '--ssaa', '1', '-o', p1]);
  const i1 = readPng(p1);
  check(r1.status === 0 && i1 && i1.width === 240 && i1.height === 180, 'render produces 240x180 PNG', r1.stderr || r1.stdout);
  const p2 = path.join(tmp, 'anim_t04.png');
  const r2 = run(['render', 'examples/animation.json', '--time', '0.4', '--width', '240', '--height', '180', '--ssaa', '1', '-o', p2]);
  check(r2.status === 0 && fs.existsSync(p2), 'render at t=0.4 works');
  const b1 = fs.readFileSync(p1), b2 = fs.readFileSync(p2);
  check(!b1.equals(b2), 'animation changes the rendered image (t=0 vs t=0.4)');
  // determinism
  const p3 = path.join(tmp, 'anim_t04_b.png');
  run(['render', 'examples/animation.json', '--time', '0.4', '--width', '240', '--height', '180', '--ssaa', '1', '-o', p3]);
  check(fs.readFileSync(p3).equals(b2), 'renderer is deterministic (identical bytes)');
  // opaque stored PNG is > raw? check pixel variety via CLI? just size sanity
  check(b1.length > 5000, 'PNG contains real image data');

  // camera override + ssaa
  const p4 = path.join(tmp, 'override.png');
  const r4 = run(['render', 'examples/basic.json', '--width', '200', '--height', '150', '--ssaa', '2', '--camera', '3,2,4', '--target', '0,0.5,0', '--fov', '50', '-o', p4]);
  const i4 = readPng(p4);
  check(r4.status === 0 && i4 && i4.width === 200 && i4.height === 150, 'camera/fov/ssaa overrides work');

  // --fov alone keeps auto-framing; --target alone gives a clear error
  const pf = path.join(tmp, 'fovonly.png');
  const rf = run(['render', 'examples/basic.json', '--fov', '20', '--width', '96', '--height', '72', '--ssaa', '1', '-o', pf]);
  check(rf.status === 0 && readPng(pf)?.width === 96, '--fov alone keeps auto-framing');
  const rfb = run(['render', 'examples/basic.json', '--target', '0,0,0', '--width', '96', '--height', '72', '-o', pf]);
  check(rfb.status === 1 && /--target requires --camera/.test(rfb.stderr), '--target without --camera gives clear error');

  // --clip: render a single clip with clip-local time
  const pc0 = path.join(tmp, 'pistol_clip_reload_0.png'), pc1 = path.join(tmp, 'pistol_clip_reload_1.png');
  const rc0 = run(['render', 'examples/pistol.json', '--clip', 'reload', '--time', '0.2', '--width', '192', '--height', '128', '--ssaa', '1', '-o', pc0]);
  const rc1 = run(['render', 'examples/pistol.json', '--clip', 'reload', '--time', '1.4', '--width', '192', '--height', '128', '--ssaa', '1', '-o', pc1]);
  check(rc0.status === 0 && rc1.status === 0 && readPng(pc0)?.width === 192 && !fs.readFileSync(pc0).equals(fs.readFileSync(pc1)), 'render --clip reload at t=0.2 vs t=1.4 differs (magazine out)');
  const rcBad = run(['render', 'examples/pistol.json', '--clip', 'nosuch', '-o', path.join(tmp, 'never.png')]);
  check(rcBad.status === 1 && /unknown clip 'nosuch'/.test(rcBad.stderr) && rcBad.stderr.includes('reload'), 'render --clip unknown clip lists available clips');

  // contact sheet
  const sheet = path.join(tmp, 'sheet.png');
  const r5 = run(['render', 'examples/animation.json', '--frames', '0,0.2,0.4,0.6,0.8,1.0', '--sheet', sheet, '--width', '128', '--height', '96', '--cols', '3']);
  const i5 = readPng(sheet);
  check(r5.status === 0 && i5 && i5.width === 384 && i5.height === 192, 'contact sheet 3x2 of 128x96 frames = 384x192', JSON.stringify(i5));

  // frames to separate files
  const r6 = run(['render', 'examples/animation.json', '--frames', '0,0.5', '--width', '96', '--height', '64', '--ssaa', '1', '-o', path.join(tmp, 'seq.png')]);
  check(r6.status === 0 && fs.existsSync(path.join(tmp, 'seq_f00.png')) && fs.existsSync(path.join(tmp, 'seq_f01.png')), '--frames without --sheet writes seq_fNN.png files');

  // empty scene renders background
  const emptyP = path.join(tmp, 'empty.json');
  run(['new', 'empty', '-o', emptyP]);
  const pe = path.join(tmp, 'empty.png');
  const re = run(['render', emptyP, '--width', '64', '--height', '48', '--ssaa', '1', '-o', pe]);
  check(re.status === 0 && readPng(pe)?.width === 64, 'empty scene renders');

  // showcase + product renders at small size (exercise all primitives / transparency / lights)
  for (const name of ['basic', 'product', 'showcase', 'robot', 'pistol']) {
    const p = path.join(tmp, `${name}.png`);
    const r = run(['render', `examples/${name}.json`, '--width', '224', '--height', '160', '--ssaa', '1', '-o', p]);
    check(r.status === 0 && readPng(p)?.width === 224, `examples/${name}.json renders`);
  }

  // missing file
  const rm = run(['render', 'examples/does_not_exist.json']);
  check(rm.status !== 0, 'missing scene file fails');
  const rbad = run(['render', 'examples/showcase.json', '--bogus']);
  check(rbad.status === 1 && /unknown option/.test(rbad.stderr), 'unknown render option fails');
}

// ---------------------------------------------------------------
section('Spot lights and shadows (point / spot / directional)');
{
  const darkRender = { width: 160, height: 120, ssaa: 1, background: '#000000', ambient: { color: '#000000', intensity: 0 }, environment: false, exposure: 1, shadows: true };
  const renderScene = (name, scene) => {
    const sp = path.join(tmp, name + '.json');
    const pp = path.join(tmp, name + '.png');
    fs.writeFileSync(sp, JSON.stringify(scene));
    const r = run(['render', sp, '-o', pp]);
    return { r, sp, pp, img: r.status === 0 ? decodePng(pp) : null };
  };
  const centerLum = (img) => img.lum(Math.floor(img.width / 2), Math.floor(img.height / 2));
  const litRadius = (img) => { let n = 0; const cx = Math.floor(img.width / 2), cy = Math.floor(img.height / 2); while (cx + n < img.width && img.lum(cx + n, cy) > 40) n++; return n; };
  const centroid = (img, thr = 40) => {
    let sx = 0, sy = 0, n = 0;
    for (let y = 0; y < img.height; y++) for (let x = 0; x < img.width; x++) if (img.lum(x, y) > thr) { sx += x; sy += y; n++; }
    return n ? [sx / n, sy / n, n] : null;
  };
  {
    // --- validation ---
    const spotOk = {
      version: 1, render: { width: 96, height: 72, ssaa: 1 },
      lights: [
        { id: 'cone', type: 'spot', position: [0, 5, 2], direction: [0, -1, -0.4], angle: 30, penumbra: 0.4, range: 12, color: '#ffe2a8', intensity: 20, shadow: true },
        { id: 'lamp', type: 'point', position: [2, 3, 1], range: 9, shadow: true }
      ],
      nodes: [
        { id: 'head', position: [0, 3, 0], rotation: [0, 30, 0], light: { type: 'spot', direction: [0, -1, 0], angle: 20, penumbra: 0.2, range: 6, intensity: 10, color: '#ffffff', shadow: true } },
        { id: 'def', light: { type: 'spot' } }
      ]
    };
    const pSpotOk = path.join(tmp, 'spot_ok.json');
    fs.writeFileSync(pSpotOk, JSON.stringify(spotOk));
    const vSpot = run(['validate', pSpotOk]);
    check(vSpot.status === 0 && vSpot.stdout.includes('OK:'), 'spot lights (top-level and node) validate', vSpot.stdout + vSpot.stderr);
    const iSpot = run(['info', pSpotOk]);
    check(/\[spot light, dir=\(0\.00,-1\.00,0\.00\).*angle=45\.0, penumbra=0\.25.*shadow=off\]/.test(iSpot.stdout), 'spot defaults: direction (0,-1,0), angle 45, penumbra 0.25, shadow off', iSpot.stdout);
    check(/\[spot light, dir=\(0\.00,-1\.00,0\.00\).*angle=20\.0, penumbra=0\.20.*shadow=on\]/.test(iSpot.stdout), 'info shows node spot direction/angle/penumbra/shadow');
    check(iSpot.stdout.includes('[point light') && /range=9\.00, shadow=on/.test(iSpot.stdout), 'info shows point light range and shadow flag');

    const badLights = [
      ['spot angle too small', { id: 'a', type: 'spot', angle: 0.5 }, 'angle'],
      ['spot angle too big', { id: 'a', type: 'spot', angle: 95 }, 'angle'],
      ['spot penumbra too big', { id: 'a', type: 'spot', penumbra: 1.5 }, 'penumbra'],
      ['point with angle', { id: 'a', type: 'point', angle: 20 }, 'angle'],
      ['directional with penumbra', { id: 'a', type: 'directional', direction: [0, -1, 0], penumbra: 0.3 }, 'penumbra'],
      ['directional with range', { id: 'a', type: 'directional', direction: [0, -1, 0], range: 5 }, 'range'],
      ['point with direction', { id: 'a', type: 'point', direction: [0, -1, 0] }, 'direction']
    ];
    for (const [label, light, field] of badLights) {
      const bp = path.join(tmp, `bad_light_${field}_${label.replace(/\W+/g, '_')}.json`);
      fs.writeFileSync(bp, JSON.stringify({ version: 1, lights: [light], nodes: [] }));
      const rb = run(['validate', bp]);
      check(rb.status === 2 && (rb.stdout + rb.stderr).includes(`lights[0].${field}`), `light validation error: ${label}`, (rb.stdout + rb.stderr).slice(0, 180));
    }
    const tp = path.join(tmp, 'bad_spot_type.json');
    fs.writeFileSync(tp, JSON.stringify({ version: 1, lights: [{ type: 'spott' }], nodes: [] }));
    const rt = run(['validate', tp]);
    check(rt.status === 2 && /did you mean 'spot'/.test(rt.stdout + rt.stderr), 'unknown light type suggests spot');
  }

  // --- spot cone: angle narrows the beam, penumbra softens the edge ---
  const spotCone = (opts) => ({
    version: 1, render: { ...darkRender, shadows: false },
    camera: { position: [0, 14, 0.01], target: [0, 0, 0], fov: 40 },
    lights: [{ id: 'sp', type: 'spot', position: [0, 6, 0], direction: [0, -1, 0], color: '#ffffff', intensity: 6, angle: opts.angle, penumbra: opts.penumbra }],
    nodes: [{ id: 'floor', mesh: { type: 'plane', size: 40 }, material: { color: '#808080', roughness: 0.9, metallic: 0 } }]
  });
  const iHard = renderScene('spot_hard', spotCone({ angle: 20, penumbra: 0 })).img;
  const iSoft = renderScene('spot_soft', spotCone({ angle: 20, penumbra: 0.9 })).img;
  const iNarrow = renderScene('spot_narrow', spotCone({ angle: 10, penumbra: 0 })).img;
  const rHard = litRadius(iHard), rSoft = litRadius(iSoft), rNarrow = litRadius(iNarrow);
  check(iHard && iSoft && iNarrow && centerLum(iHard) > 150 && centerLum(iHard) < 250, 'spot lights the floor under the cone axis', iHard ? String(centerLum(iHard)) : 'no image');
  check(iHard.lum(3, 3) < 6 && iHard.lum(156, 3) < 6, 'spot leaves the area outside the cone dark');
  check(rHard >= 20 && rHard <= 32, `spot angle 20 at height 6 gives expected floor radius (${rHard}px)`);
  check(rNarrow > 6 && rNarrow < rHard - 8, `narrower angle gives a smaller lit disc (${rNarrow}px vs ${rHard}px)`);
  const edgePx = Math.round(rHard * 0.85);
  const hardEdge = iHard.lum(80 + edgePx, 60), softEdge = iSoft.lum(80 + edgePx, 60);
  check(hardEdge > 150 && softEdge < hardEdge - 40, `penumbra dims the cone edge (hard ${Math.round(hardEdge)} vs soft ${Math.round(softEdge)})`);
  check(centerLum(iSoft) > 170 && Math.abs(iSoft.lum(80 + Math.round(rHard * 0.25), 60) - iHard.lum(80 + Math.round(rHard * 0.25), 60)) < 12, 'penumbra keeps the cone core fully lit');

  // --- spot on a rotated node: local direction rotates with the node ---
  const spotRot = (rot) => ({
    version: 1, render: { ...darkRender, shadows: false },
    camera: { position: [0, 14, 0.01], target: [0, 0, 0], fov: 40 },
    nodes: [
      { id: 'floor', mesh: { type: 'plane', size: 40 }, material: { color: '#808080', roughness: 0.9, metallic: 0 } },
      { id: 'head', position: [0, 6, 0], rotation: [0, 0, rot], light: { type: 'spot', direction: [0, -1, 0], color: '#ffffff', intensity: 6, angle: 14, penumbra: 0 } }
    ]
  });
  const c0 = centroid(renderScene('spot_rot0', spotRot(0)).img);
  const c30 = centroid(renderScene('spot_rot30', spotRot(30)).img);
  check(c0 && c30 && Math.abs(c0[0] - 80) < 2 && c30[0] > 105 && c30[2] > 200, `spot direction follows node rotation (centroid x ${c0 ? c0[0].toFixed(1) : '?'} -> ${c30 ? c30[0].toFixed(1) : '?'})`);

  // --- shadows: point (cube map), spot (perspective map), directional (ortho map) ---
  const diffStats = (a, b, thr = 15) => {
    let darker = 0, brighter = 0, sumDrop = 0, maxDrop = 0;
    for (let y = 0; y < a.height; y++) for (let x = 0; x < a.width; x++) {
      const d = b.lum(x, y) - a.lum(x, y);
      if (d > thr) { darker++; sumDrop += d; if (d > maxDrop) maxDrop = d; }
      else if (d < -thr) brighter++;
    }
    return { darker, brighter, maxDrop, meanDrop: darker ? sumDrop / darker : 0 };
  };
  const shadowScene = (kind, shadow, renderShadows = true) => {
    const light = kind === 'point'
      ? { id: 'l', type: 'point', position: [0, 4, 2.5], color: '#ffffff', intensity: 25, shadow }
      : kind === 'spot'
        ? { id: 'l', type: 'spot', position: [0, 4, 2.5], direction: [0, -2.0, -2.5], color: '#ffffff', intensity: 24, angle: 26, penumbra: 0.15, shadow }
        : { id: 'l', type: 'directional', direction: [0, -2.0, -2.5], color: '#ffffff', intensity: 2.5, shadow };
    return {
      version: 1,
      render: { ...darkRender, width: 200, height: 150, shadows: renderShadows },
      camera: { position: [3.2, 6.0, 6.0], target: [0, 0.5, -0.8], fov: 40 },
      lights: [light],
      nodes: [
        { id: 'floor', mesh: { type: 'plane', size: 30 }, material: { color: '#808080', roughness: 0.9, metallic: 0 } },
        { id: 'box', position: [0, 1.5, 0], mesh: { type: 'box', size: [1.2, 0.6, 1.2] }, material: { color: '#aaaaaa', roughness: 0.6, metallic: 0 } }
      ]
    };
  };
  for (const [kind, minDark] of [['point', 500], ['spot', 500], ['directional', 150]]) {
    const on = renderScene(`shadow_${kind}_on`, shadowScene(kind, true, true));
    const off = renderScene(`shadow_${kind}_off`, shadowScene(kind, false, true));
    const noSh = renderScene(`shadow_${kind}_noshadows`, shadowScene(kind, true, false));
    const st = diffStats(on.img, off.img);
    check(on.r.status === 0 && off.r.status === 0 && noSh.r.status === 0, `${kind} shadow scenes render`);
    check(st.darker > minDark && st.meanDrop > 100 && st.brighter === 0, `${kind} shadow darkens the floor behind the box (${st.darker}px, mean drop ${st.meanDrop.toFixed(0)}, max ${st.maxDrop.toFixed(0)}, brighter ${st.brighter})`);
    check(!fs.readFileSync(on.pp).equals(fs.readFileSync(off.pp)), `${kind} shadow:true vs shadow:false differs`);
    check(fs.readFileSync(off.pp).equals(fs.readFileSync(noSh.pp)), `${kind} shadow:false ignores render.shadows`);
    check(!fs.readFileSync(on.pp).equals(fs.readFileSync(noSh.pp)), `${kind} render.shadows:false disables the shadow`);
    if (kind === 'directional') {
      const p = renderScene('shadow_after_dir', shadowScene('directional', true, true));
      check(fs.readFileSync(p.pp).equals(fs.readFileSync(on.pp)), 'directional-only shadow output is deterministic');
    }
  }

  // --- several shadow casters in one frame (limit is 4): directional + point ---
  const multiScene = (renderShadows, dirShadow, pointShadow) => ({
    version: 1,
    render: { ...darkRender, width: 200, height: 150, shadows: renderShadows },
    camera: { position: [3.2, 6.0, 6.0], target: [0, 0.5, -0.8], fov: 40 },
    lights: [
      { id: 'd', type: 'directional', direction: [0.7, -1, 0.25], color: '#ffffff', intensity: 2.2, shadow: dirShadow },
      { id: 'p', type: 'point', position: [0, 4, 2.5], color: '#ffffff', intensity: 7, shadow: pointShadow }
    ],
    nodes: [
      { id: 'floor', mesh: { type: 'plane', size: 30 }, material: { color: '#606060', roughness: 0.9, metallic: 0 } },
      { id: 'box', position: [0, 1.5, 0], mesh: { type: 'box', size: [1.0, 0.6, 1.0] }, material: { color: '#909090', roughness: 0.6, metallic: 0 } },
      { id: 'pole', position: [-1.3, 1.2, 0.5], mesh: { type: 'cylinder', radius: 0.12, height: 2.4 }, material: { color: '#909090', roughness: 0.6, metallic: 0 } }
    ]
  });
  const mNone = renderScene('multi_none', multiScene(true, false, false));
  const mDir = renderScene('multi_dir', multiScene(true, true, false));
  const mPoint = renderScene('multi_point', multiScene(true, false, true));
  const mBoth = renderScene('multi_both', multiScene(true, true, true));
  const mNoRender = renderScene('multi_norender', multiScene(false, true, true));
  const dDir = diffStats(mDir.img, mNone.img, 10), dPoint = diffStats(mPoint.img, mNone.img, 10);
  const dBothDir = diffStats(mBoth.img, mDir.img, 10), dBothPoint = diffStats(mBoth.img, mPoint.img, 10);
  const dBothNone = diffStats(mBoth.img, mNone.img, 10);
  check(dDir.darker > 400 && dDir.brighter === 0, `multi-light: directional shadow alone darkens ${dDir.darker}px`);
  check(dPoint.darker > 500 && dPoint.brighter === 0, `multi-light: point shadow alone darkens ${dPoint.darker}px`);
  check(dBothDir.darker > 400 && dBothPoint.darker > 400, `multi-light: both shadows render at once (adding point: ${dBothDir.darker}px; adding directional: ${dBothPoint.darker}px)`);
  check(dBothNone.darker > dDir.darker + dPoint.darker - 100, `multi-light: shadows combine (${dBothNone.darker}px total vs ${dDir.darker}+${dPoint.darker})`);
  check(diffStats(mBoth.img, mNoRender.img, 10).darker > 1000 && fs.readFileSync(mNone.pp).equals(fs.readFileSync(mNoRender.pp)), 'multi-light: render.shadows:false turns all shadows off');
}

// ---------------------------------------------------------------
section('GLB export of spot lights (KHR_lights_punctual)');
{
  const glbScene = {
    version: 1,
    lights: [
      { id: 'topspot', type: 'spot', position: [0, 5, 0], direction: [0, -1, 0], color: '#ffe2a8', intensity: 12, angle: 30, penumbra: 0.25 },
      { id: 'topdir', type: 'directional', direction: [0.3, -1, -0.2], color: '#ffffff', intensity: 2 }
    ],
    nodes: [
      { id: 'rig', position: [1, 0, 0], rotation: [0, 0, 90], children: [
        { id: 'lamp', position: [0, 2, 0], light: { type: 'spot', direction: [0, -1, 0], color: '#ffffff', intensity: 30, angle: 20, penumbra: 0.5, shadow: true } }
      ] }
    ]
  };
  const sp = path.join(tmp, 'spot_export.json');
  fs.writeFileSync(sp, JSON.stringify(glbScene));
  const glb = path.join(tmp, 'spot_export.glb');
  const r = run(['export', sp, '-o', glb]);
  check(r.status === 0 && fs.existsSync(glb), 'export scene with spot lights -> .glb', r.stderr || r.stdout);
  let doc = null;
  if (fs.existsSync(glb)) {
    const buf = fs.readFileSync(glb);
    const jsonLen = buf.readUInt32LE(12);
    try { doc = JSON.parse(buf.toString('utf8', 20, 20 + jsonLen)); } catch {}
  }
  const L = doc?.extensions?.KHR_lights_punctual?.lights || [];
  check(!!doc && doc.extensionsUsed?.includes('KHR_lights_punctual') && L.length === 3, 'KHR_lights_punctual extension lists 3 lights', String(L.length));
  const lampL = L.find(l => l.name === 'lamp_light');
  const seedL = L.find(l => l.name === 'topspot_light');
  const dirL = L.find(l => l.name === 'topdir_light');
  const rad = (deg) => deg * Math.PI / 180;
  check(lampL?.type === 'spot' && Math.abs(lampL.spot.outerConeAngle - rad(20)) < 1e-4 && Math.abs(lampL.spot.innerConeAngle - rad(10)) < 1e-4, 'node spot exported as type spot with outer 20° / inner 10° (penumbra 0.5)');
  check(seedL?.type === 'spot' && Math.abs(seedL.spot.outerConeAngle - rad(30)) < 1e-4 && Math.abs(seedL.spot.innerConeAngle - rad(22.5)) < 1e-4, 'top-level spot exported with outer 30° / inner 22.5° (penumbra 0.25)');
  check(lampL?.intensity === 30 && seedL?.intensity === 12 && Math.abs(seedL?.color?.[1] - 0.7605) < 0.01, 'spot intensity and linear color exported 1:1');
  check(dirL?.type === 'directional' && !dirL.spot, 'directional light still exported without spot cone');
  check(!!lampL?.spot && !('angle' in lampL) && !('penumbra' in lampL), 'no SceneForge-only fields leak into glTF lights');

  // node orientation: wrapper quaternion must map glTF light axis (0,0,-1) to the world travel direction
  const nodes = doc?.nodes || [];
  const parentOf = new Map();
  nodes.forEach((n, i) => (n.children || []).forEach(c => parentOf.set(c, i)));
  const qMul = (a, b) => [
    a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
    a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
    a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
    a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]
  ];
  const qRot = (q, v) => {
    const [x, y, z, w] = q, [vx, vy, vz] = v;
    const tx = 2 * (y * vz - z * vy), ty = 2 * (z * vx - x * vz), tz = 2 * (x * vy - y * vx);
    return [vx + w * tx + (y * tz - z * ty), vy + w * ty + (z * tx - x * tz), vz + w * tz + (x * ty - y * tx)];
  };
  const worldRot = (idx) => {
    const chain = [];
    for (let c = idx, guard = 0; c !== undefined && guard < 50; c = parentOf.get(c), guard++) chain.push(c);
    let q = [0, 0, 0, 1];
    for (let k = chain.length - 1; k >= 0; k--) q = qMul(q, nodes[chain[k]].rotation || [0, 0, 0, 1]);
    return q;
  };
  const near = (a, b) => a && b && a.every((v, i) => Math.abs(v - b[i]) < 0.01);
  const lampNode = nodes.find(n => n.name === 'lamp_light_node');
  const seedNode = nodes.find(n => n.name === 'topspot_light_node');
  const dirNode = nodes.find(n => n.name === 'topdir_light_node');
  check(!!lampNode && L[lampNode.extensions?.KHR_lights_punctual?.light]?.name === 'lamp_light', 'spot node references its light via KHR_lights_punctual.light');
  check(!!seedNode && L[seedNode.extensions?.KHR_lights_punctual?.light]?.name === 'topspot_light', 'top-level spot references its light via KHR_lights_punctual.light');
  check(near(qRot(worldRot(nodes.indexOf(lampNode)), [0, 0, -1]), [1, 0, 0]), 'node spot under rotated parent exports world direction (local (0,-1,0) + Z90 -> +X)');
  check(near(qRot(worldRot(nodes.indexOf(seedNode)), [0, 0, -1]), [0, -1, 0]), 'top-level spot light axis points along its direction (0,-1,0)');
  const ed = [0.3, -1, -0.2], el = Math.hypot(...ed);
  check(near(qRot(worldRot(nodes.indexOf(dirNode)), [0, 0, -1]), ed.map(v => v / el)), 'directional light orientation unchanged by parent-relative export');
}

// ---------------------------------------------------------------
section('GLB export / import');
{
  const glbPath = path.join(tmp, 'showcase.glb');
  const r = run(['export', 'examples/showcase.json', '-o', glbPath, '--fps', '10']);
  check(r.status === 0 && fs.existsSync(glbPath), 'export showcase -> .glb');
  const buf = fs.readFileSync(glbPath);
  check(buf.toString('ascii', 0, 4) === 'glTF', 'GLB magic');
  check(buf.readUInt32LE(4) === 2 && buf.readUInt32LE(8) === buf.length, 'GLB version 2 and length field');
  const jsonLen = buf.readUInt32LE(12);
  check(buf.toString('ascii', 16, 20) === 'JSON', 'first chunk is JSON');
  const doc = JSON.parse(buf.toString('utf8', 20, 20 + jsonLen));
  check(doc.asset?.version === '2.0', 'asset.version = 2.0');
  check(Array.isArray(doc.meshes) && doc.meshes.length >= 8, `meshes exported (${doc.meshes?.length})`);
  check(Array.isArray(doc.materials) && doc.materials.length >= 8, `materials exported (${doc.materials?.length})`);
  check(Array.isArray(doc.nodes) && doc.nodes.length >= 14, `nodes exported (${doc.nodes?.length})`);
  check(Array.isArray(doc.animations) && doc.animations.length === 3, `animations baked (${doc.animations?.length})`);
  const showcaseClip = doc.animations?.find(a => a.name === 'showcase');
  check(!!showcaseClip && showcaseClip.channels.length >= 8 && showcaseClip.samplers.length >= 8, 'showcase clip has baked channels');
  check(doc.extensions?.KHR_lights_punctual?.lights?.length === 4 && doc.extensionsUsed?.includes('KHR_lights_punctual'), 'KHR_lights_punctual with 4 lights');
  // every bufferView/accessor index valid and binary chunk present
  const binLen = buf.readUInt32LE(20 + jsonLen);
  check(buf.toString('ascii', 24 + jsonLen, 28 + jsonLen) === 'BIN\0' && binLen > 1000, 'BIN chunk present');
  let accessorsOk = true;
  for (const m of doc.meshes) for (const p of m.primitives) {
    const acc = doc.accessors[p.attributes.POSITION];
    if (!acc || acc.count < 3) accessorsOk = false;
    if (acc && (!doc.bufferViews[acc.bufferView] || doc.bufferViews[acc.bufferView].byteOffset + doc.bufferViews[acc.bufferView].byteLength > binLen)) accessorsOk = false;
  }
  check(accessorsOk, 'mesh accessors/bufferViews are consistent');
  // min/max on POSITION accessors (required by glTF)
  const allPosMinMax = doc.meshes.every(m => m.primitives.every(p => Array.isArray(doc.accessors[p.attributes.POSITION].min) && doc.accessors[p.attributes.POSITION].min.length === 3));
  check(allPosMinMax, 'POSITION accessors have min/max');

  // export without animations
  const basicGlb = path.join(tmp, 'basic.glb');
  const rb = run(['export', 'examples/basic.json', '-o', basicGlb]);
  const bbuf = fs.readFileSync(basicGlb);
  const bdoc = JSON.parse(bbuf.toString('utf8', 20, 20 + bbuf.readUInt32LE(12)));
  check(rb.status === 0 && bdoc.animations === undefined, 'export without animations omits animations');

  // import roundtrip: reference the exported GLB from a scene in the same folder
  const rtPath = path.join(tmp, 'roundtrip.json');
  fs.writeFileSync(rtPath, JSON.stringify({
    version: 1, name: 'roundtrip',
    nodes: [{ id: 'imported', gltf: 'showcase.glb', position: [0, 0, 0] }],
    render: { width: 240, height: 180, ssaa: 1 }
  }));
  const rv = run(['validate', rtPath]);
  check(rv.status === 0 && rv.stdout.includes('OK:'), 'scene with gltf import validates', rv.stdout + rv.stderr);
  const ri = run(['info', rtPath]);
  const importedNodes = (ri.stdout.match(/\[mesh:/g) || []).length;
  check(ri.status === 0 && importedNodes >= 8, `GLB import brings in meshes (${importedNodes} mesh nodes)`);
  const rp = path.join(tmp, 'roundtrip.png');
  const rr = run(['render', rtPath, '-o', rp]);
  check(rr.status === 0 && readPng(rp)?.width === 240, 'roundtrip scene renders');
  const rp2 = path.join(tmp, 'roundtrip_alpha.png');
  fs.writeFileSync(rtPath, JSON.stringify({
    version: 1, name: 'roundtrip-alpha',
    nodes: [{ id: 'imported', gltf: { src: 'showcase.glb' }, position: [0, -0.2, 0] }],
    camera: { position: [4, 3, 5], target: [0, 1, 0], fov: 40 },
    render: { width: 240, height: 180, ssaa: 1 }
  }));
  const rr2 = run(['render', rtPath, '-o', rp2]);
  check(rr2.status === 0 && readPng(rp2)?.width === 240, 'roundtrip scene with explicit camera renders');

  // bad glb
  const badGlb = path.join(tmp, 'bad.glb');
  fs.writeFileSync(badGlb, 'not a glb file');
  const badRt = path.join(tmp, 'badrt.json');
  fs.writeFileSync(badRt, JSON.stringify({ version: 1, nodes: [{ gltf: 'bad.glb' }] }));
  const rbad = run(['validate', badRt]);
  check(rbad.status === 2 && /failed to import/.test(rbad.stdout), 'invalid GLB import reports error');
}

// ---------------------------------------------------------------
section('MCP server (stdio JSON-RPC)');
await new Promise(async (resolve) => {
  const child = spawn(exe, ['mcp', '--root', tmp], { cwd: root, stdio: ['pipe', 'pipe', 'pipe'] });
  let buf = '';
  const pending = new Map();
  let nextId = 1;
  let stderr = '';
  child.stderr.on('data', d => { stderr += d.toString(); });
  child.stdout.on('data', (d) => {
    buf += d.toString('utf8');
    let idx;
    while ((idx = buf.indexOf('\n')) >= 0) {
      const line = buf.slice(0, idx).replace(/\r$/, '');
      buf = buf.slice(idx + 1);
      if (!line.trim()) continue;
      let msg;
      try { msg = JSON.parse(line); } catch (e) { console.log('  non-JSON line from server:', line.slice(0, 200)); continue; }
      if (msg.id !== undefined && msg.id !== null && pending.has(msg.id)) {
        const { resolve: res } = pending.get(msg.id);
        pending.delete(msg.id);
        res(msg);
      } else if (msg.id === null && pending.has(null)) {
        // error with null id
        pending.get(null).resolve(msg);
        pending.delete(null);
      }
    }
  });
  const rpc = (method, params) => new Promise((resolve, reject) => {
    const id = nextId++;
    pending.set(id, { resolve });
    const req = { jsonrpc: '2.0', id, method };
    if (params !== undefined) req.params = params;
    child.stdin.write(JSON.stringify(req) + '\n');
    setTimeout(() => { if (pending.has(id)) { pending.delete(id); reject(new Error('timeout waiting for ' + method)); } }, 30000);
  });
  const notify = (method, params) => child.stdin.write(JSON.stringify({ jsonrpc: '2.0', method, ...(params ? { params } : {}) }) + '\n');
  const raw = (line) => new Promise((resolve) => {
    pending.set(null, { resolve });
    child.stdin.write(line + '\n');
    setTimeout(() => { if (pending.has(null)) { pending.delete(null); resolve(null); } }, 3000);
  });
  const callTool = async (name, args) => {
    const r = await rpc('tools/call', { name, arguments: args || {} });
    return r.result;
  };
  const textOf = (result) => (result?.content || []).filter(c => c.type === 'text').map(c => c.text).join('\n');

  try {
    // initialize
    const init = await rpc('initialize', { protocolVersion: '2025-03-26', capabilities: {}, clientInfo: { name: 'test', version: '1' } });
    check(init.result?.protocolVersion === '2025-03-26', 'initialize echoes client protocolVersion');
    check(init.result?.serverInfo?.name === 'sceneforge' && init.result?.capabilities?.tools, 'initialize returns serverInfo and tools capability');
    notify('notifications/initialized');
    const ping = await rpc('ping');
    check(ping.result && Object.keys(ping.result).length === 0, 'ping returns empty result');

    const tools = await rpc('tools/list');
    const names = (tools.result?.tools || []).map(t => t.name);
    const expected = ['sceneforge_validate', 'sceneforge_describe', 'sceneforge_render', 'sceneforge_render_frames', 'sceneforge_export_glb', 'sceneforge_new_scene', 'sceneforge_docs', 'sceneforge_schema', 'sceneforge_save_work', 'sceneforge_list_works', 'sceneforge_load_work', 'sceneforge_view_work', 'sceneforge_delete_work'];
    check(expected.every(n => names.includes(n)) && names.length === expected.length, `tools/list returns ${expected.length} tools`, names.join(','));
    check((tools.result?.tools || []).every(t => t.description && t.inputSchema && t.inputSchema.type === 'object'), 'all tools have description + inputSchema');

    const docs = await callTool('sceneforge_docs');
    const docsText = textOf(docs);
    check(docsText.includes('SceneForge') && docsText.includes('easing') && docsText.includes('box'), 'sceneforge_docs returns guide');
    check(docsText.includes('"type": "spot"') && docsText.includes('penumbra') && docsText.includes('cube shadow'), 'sceneforge_docs documents spot lights and point/spot shadows');

    const schemaRes = await callTool('sceneforge_schema');
    const schemaText = textOf(schemaRes);
    let schemaDoc = null;
    try { schemaDoc = JSON.parse(schemaText); } catch {}
    check(!!schemaDoc && schemaDoc.$schema?.includes('2020-12') && schemaDoc.$defs?.node, 'sceneforge_schema returns valid JSON Schema 2020-12');
    const topLightProps = schemaDoc?.$defs?.topLight?.properties || {};
    check(JSON.stringify(topLightProps.type).includes('spot') && !!topLightProps.angle && !!topLightProps.penumbra, 'schema topLight includes spot, angle, penumbra');
    check(JSON.stringify(schemaDoc?.$defs?.nodeLight?.properties?.type || '').includes('spot'), 'schema nodeLight includes spot');

    const resList = await rpc('resources/list');
    const uris = (resList.result?.resources || []).map(r => r.uri);
    check(uris.includes('sceneforge://guide') && uris.includes('sceneforge://schema'), 'resources/list returns guide + schema');
    const resRead = await rpc('resources/read', { uri: 'sceneforge://guide' });
    check(resRead.result?.contents?.[0]?.text?.length > 500, 'resources/read guide returns text');
    const resRead2 = await rpc('resources/read', { uri: 'sceneforge://schema' });
    check((resRead2.result?.contents?.[0]?.text || '').includes('$defs'), 'resources/read schema returns schema');

    // new scene templates via MCP
    const tpl = await callTool('sceneforge_new_scene', { template: 'animation' });
    let tplScene = null;
    try { tplScene = JSON.parse(textOf(tpl)); } catch {}
    check(!!tplScene && tplScene.version === 1 && tplScene.animations, 'sceneforge_new_scene returns animation template JSON');

    // validate object scene
    const val = await callTool('sceneforge_validate', { scene: tplScene });
    check(!val.isError && /^OK:/m.test(textOf(val)), 'sceneforge_validate accepts scene object');
    // validate string scene
    const val2 = await callTool('sceneforge_validate', { scene: JSON.stringify(tplScene) });
    check(!val2.isError && /^OK:/m.test(textOf(val2)), 'sceneforge_validate accepts scene JSON string');
    // validate invalid scene
    const badScene = { version: 1, nodes: [{ id: 'c', mesh: { type: 'boks' } }] };
    const valBad = await callTool('sceneforge_validate', { scene: badScene });
    check(valBad.isError === true && textOf(valBad).includes("did you mean 'box'"), 'sceneforge_validate reports errors with suggestions (isError)');
    // missing scene arg
    const valMissing = await callTool('sceneforge_validate', {});
    check(valMissing.isError === true && /missing required argument 'scene'/.test(textOf(valMissing)), 'missing scene arg -> isError');

    const showcase = JSON.parse(fs.readFileSync(path.join(root, 'examples', 'showcase.json'), 'utf8'));

    // describe
    const desc = await callTool('sceneforge_describe', { scene: showcase, time: 1.0 });
    const descText = textOf(desc);
    check(!desc.isError && descText.includes('Scene: showcase') && descText.includes('World positions at t=1.000s') && descText.includes('clip \'showcase\''), 'sceneforge_describe returns summary + world positions');

    // spot lights through MCP
    const spotMcpScene = { version: 1, lights: [{ id: 'sp', type: 'spot', position: [0, 4, 0], direction: [0, -1, 0], angle: 25, penumbra: 0.3, shadow: true }], nodes: [{ id: 'floor', mesh: 'plane' }] };
    const spotVal = await callTool('sceneforge_validate', { scene: spotMcpScene });
    check(!spotVal.isError && /^OK:/m.test(textOf(spotVal)), 'MCP validate accepts a spot light scene');
    const spotDesc = await callTool('sceneforge_describe', { scene: spotMcpScene });
    check(!spotDesc.isError && textOf(spotDesc).includes('[spot dir=(0.00,-1.00,0.00)') && textOf(spotDesc).includes('angle=25.0 penumbra=0.30 shadow=on'), 'MCP describe shows spot light fields', textOf(spotDesc).slice(0, 200));
    const spotBad = await callTool('sceneforge_validate', { scene: { version: 1, lights: [{ type: 'spot', angle: 120 }], nodes: [] } });
    check(spotBad.isError === true && textOf(spotBad).includes('lights[0].angle'), 'MCP validate rejects spot angle out of range');

    // render -> image
    const rend = await callTool('sceneforge_render', { scene: showcase, time: 0, width: 160, height: 120, ssaa: 1 });
    const imgParts = (rend.content || []).filter(c => c.type === 'image');
    const txtParts = (rend.content || []).filter(c => c.type === 'text');
    check(!rend.isError && txtParts.length === 1 && imgParts.length === 1, 'sceneforge_render returns text + image');
    let info = null;
    if (imgParts[0]) {
      const png = Buffer.from(imgParts[0].data, 'base64');
      info = pngInfo(png);
      check(imgParts[0].mimeType === 'image/png' && info && info.width === 160 && info.height === 120 && png.length > 1000, 'sceneforge_render image is valid 160x120 PNG', JSON.stringify(info));
    }
    // render with out + camera override
    const rend2 = await callTool('sceneforge_render', { scene: showcase, time: 2, width: 128, height: 96, ssaa: 1, out: 'mcp_render.png', camera: { position: [5, 3, 6], target: [0, 1, 0], fov: 40 } });
    check(!rend2.isError && fs.existsSync(path.join(tmp, 'mcp_render.png')) && readPng(path.join(tmp, 'mcp_render.png'))?.width === 128, 'sceneforge_render saves PNG via out and applies camera override');

    // camera override validation
    const rendBadCam = await callTool('sceneforge_render', { scene: showcase, width: 96, height: 72, ssaa: 1, camera: { target: [0, 0, 0] } });
    check(rendBadCam.isError === true && /camera\.target requires camera\.position/.test(textOf(rendBadCam)), 'camera.target without position on auto-framed scene -> isError');
    const rendBadFov = await callTool('sceneforge_render', { scene: showcase, width: 96, height: 72, ssaa: 1, camera: { fov: 500 } });
    check(rendBadFov.isError === true && /fov must be in 1\.\.179/.test(textOf(rendBadFov)), 'invalid camera.fov -> isError');

    // render_frames
    const frames = await callTool('sceneforge_render_frames', { scene: showcase, times: [0, 1.5, 3.0], width: 96, height: 72, ssaa: 1, outDir: 'frames', prefix: 'sh' });
    const fImgs = (frames.content || []).filter(c => c.type === 'image');
    const fTxt = textOf(frames);
    check(!frames.isError && fImgs.length === 3 && fTxt.includes('frame 2: t=3.000s'), 'sceneforge_render_frames returns 3 images + summary');
    const fPng0 = fImgs[0] ? Buffer.from(fImgs[0].data, 'base64') : null;
    const fPng1 = fImgs[1] ? Buffer.from(fImgs[1].data, 'base64') : null;
    check(fPng0 && fPng1 && !fPng0.equals(fPng1), 'render_frames images differ over time');
    check(fs.existsSync(path.join(tmp, 'frames', 'sh_00.png')) && fs.existsSync(path.join(tmp, 'frames', 'sh_02.png')), 'render_frames saves frames to outDir');
    const framesBad = await callTool('sceneforge_render_frames', { scene: showcase, times: [] });
    check(framesBad.isError === true, 'render_frames rejects empty times');

    // export via MCP
    const exp = await callTool('sceneforge_export_glb', { scene: showcase, out: 'mcp_out/scene.glb', fps: 12 });
    check(!exp.isError && fs.existsSync(path.join(tmp, 'mcp_out', 'scene.glb')) && textOf(exp).includes('Exported GLB'), 'sceneforge_export_glb writes .glb relative to root');

    // errors
    const unk = await rpc('tools/call', { name: 'sceneforge_nope', arguments: {} });
    check(unk.error?.code === -32602, 'unknown tool returns JSON-RPC -32602');
    const unkM = await rpc('no/such/method');
    check(unkM.error?.code === -32601, 'unknown method returns -32601');
    const badLine = await raw('{ this is not json');
    check(badLine && badLine.error?.code === -32700, 'malformed JSON line returns parse error -32700');
    // server still alive after errors
    const ping2 = await rpc('ping');
    check(!!ping2.result, 'server stays alive after errors');
  } catch (e) {
    check(false, 'MCP test harness exception', String(e));
  } finally {
    child.stdin.end();
    child.kill();
  }
  if (stderr.trim()) { failed++; failures.push('MCP server wrote to stderr: ' + stderr.slice(0, 300)); console.log('  FAIL stderr not empty: ' + stderr.slice(0, 300)); }
  resolve();
});

// ---------------------------------------------------------------
// Minimal line-delimited JSON-RPC client for spawned MCP processes
function startRpc(bin, args) {
  const child = spawn(bin, args, { cwd: root, stdio: ['pipe', 'pipe', 'pipe'] });
  let buf = '';
  let stderr = '';
  let nextId = 1;
  const pending = new Map();
  child.stderr.on('data', d => { stderr += d.toString(); });
  child.stdout.on('data', (d) => {
    buf += d.toString('utf8');
    let idx;
    while ((idx = buf.indexOf('\n')) >= 0) {
      const line = buf.slice(0, idx).replace(/\r$/, '');
      buf = buf.slice(idx + 1);
      if (!line.trim()) continue;
      let msg;
      try { msg = JSON.parse(line); } catch (e) { console.log('  non-JSON line from server:', line.slice(0, 200)); continue; }
      if (msg.id !== undefined && msg.id !== null && pending.has(msg.id)) {
        const p = pending.get(msg.id); pending.delete(msg.id); p.resolve(msg);
      } else if (msg.id === null && pending.has(null)) {
        pending.get(null).resolve(msg); pending.delete(null);
      }
    }
  });
  const rpc = (method, params, timeoutMs = 60000) => new Promise((resolve, reject) => {
    const id = nextId++;
    const timer = setTimeout(() => { if (pending.has(id)) { pending.delete(id); reject(new Error('timeout waiting for ' + method)); } }, timeoutMs);
    pending.set(id, { resolve: (m) => { clearTimeout(timer); resolve(m); } });
    const req = { jsonrpc: '2.0', id, method };
    if (params !== undefined) req.params = params;
    child.stdin.write(JSON.stringify(req) + '\n');
  });
  const notify = (method, params) => child.stdin.write(JSON.stringify({ jsonrpc: '2.0', method, ...(params ? { params } : {}) }) + '\n');
  const raw = (line) => new Promise((resolve) => {
    pending.set(null, { resolve });
    child.stdin.write(line + '\n');
    setTimeout(() => { if (pending.has(null)) { pending.delete(null); resolve(null); } }, 3000);
  });
  const callTool = async (name, args) => (await rpc('tools/call', { name, arguments: args || {} })).result;
  const textOf = (result) => (result?.content || []).filter(c => c.type === 'text').map(c => c.text).join('\n');
  const imgsOf = (result) => (result?.content || []).filter(c => c.type === 'image');
  const close = () => new Promise((resolve) => {
    child.on('exit', (code) => resolve(code));
    child.stdin.end();
    setTimeout(() => { try { child.kill(); } catch {} }, 8000);
  });
  return { child, rpc, notify, raw, callTool, textOf, imgsOf, close, getStderr: () => stderr };
}

// ---------------------------------------------------------------
section('Headless MCP server (sceneforge-mcp.exe)');
{
  const v = runExe(exeMcp, ['--version']);
  check(v.status === 0 && /SceneForge MCP 1\.1\.0 \(headless\)/.test(v.stdout), 'sceneforge-mcp --version');
  const c = runExe(exeMcp, ['--check']);
  check(c.status === 0 && /OK: headless MCP server/.test(c.stdout) && c.stdout.includes('13 tool(s)'), 'sceneforge-mcp --check');
  const lt = runExe(exeMcp, ['--list-tools']);
  check(lt.status === 0 && lt.stdout.includes('sceneforge_render') && lt.stdout.includes('sceneforge_save_work') && lt.stdout.includes('Total: 13 tool(s)'), 'sceneforge-mcp --list-tools');
  const h = runExe(exeMcp, ['--help']);
  check(h.status === 0 && h.stdout.includes('--root') && h.stdout.includes('--list-tools') && h.stdout.includes('--works') && h.stdout.includes('--settings'), 'sceneforge-mcp --help');
  // no GUI/OpenGL imports in the headless binary (PE import table: only system DLLs)
  const binBuf = fs.readFileSync(exeMcp);
  check(!binBuf.includes(Buffer.from('opengl32.dll', 'latin1')) && !binBuf.includes(Buffer.from('user32.dll', 'latin1')) && !binBuf.includes(Buffer.from('gdi32.dll', 'latin1')), 'sceneforge-mcp.exe has no OpenGL/User32/GDI32 imports (fully headless)');
  const gi = runExe(exeGui, ['--version']);
  check(gi.status === 0 && /SceneForge GUI 1\.1\.0/.test(gi.stdout), 'sceneforge-gui --version');
  const gh = runExe(exeGui, ['--help']);
  check(gh.status === 0 && gh.stdout.includes('--mcp') && gh.stdout.includes('--shot') && gh.stdout.includes('sceneforge_gui_open') && gh.stdout.includes('--works') && gh.stdout.includes('--settings') && gh.stdout.includes('--open-work') && gh.stdout.includes('--shot-window') && gh.stdout.includes('sceneforge_gui_works'), 'sceneforge-gui --help');
  const gu = runExe(exeGui, ['--nope']);
  check(gu.status === 1 && /unknown option/.test(gu.stderr), 'sceneforge-gui rejects unknown option');

  const cli = startRpc(exeMcp, ['--root', tmp]);
  try {
    const init = await cli.rpc('initialize', { protocolVersion: '2025-06-18', capabilities: {}, clientInfo: { name: 'test', version: '1' } });
    check(init.result?.serverInfo?.name === 'sceneforge' && init.result?.protocolVersion === '2025-06-18' && init.result?.instructions?.length > 100, 'mcp: initialize returns serverInfo/protocolVersion/instructions');
    cli.notify('notifications/initialized');
    const tools = await cli.rpc('tools/list');
    const names = (tools.result?.tools || []).map(t => t.name);
    check(names.length === 13 && names.includes('sceneforge_render') && names.includes('sceneforge_validate') && names.includes('sceneforge_save_work') && names.includes('sceneforge_list_works') && names.includes('sceneforge_load_work') && names.includes('sceneforge_view_work') && names.includes('sceneforge_delete_work'), 'mcp: tools/list returns the 13 shared tools', names.join(','));
    const pistol = JSON.parse(fs.readFileSync(path.join(root, 'examples', 'pistol.json'), 'utf8'));
    const val = await cli.callTool('sceneforge_validate', { scene: pistol });
    check(!val.isError && /^OK:/m.test(cli.textOf(val)) && cli.textOf(val).includes('77 node(s)'), 'mcp: sceneforge_validate validates the 77-node pistol');
    const desc = await cli.callTool('sceneforge_describe', { scene: pistol, time: 2.0 });
    check(!desc.isError && cli.textOf(desc).includes('reload') && cli.textOf(desc).includes('fire'), 'mcp: sceneforge_describe lists pistol clips');
    const rend = await cli.callTool('sceneforge_render', { scene: pistol, time: 0.35, width: 160, height: 120, ssaa: 1, out: 'pistol_mcp.png' });
    const rimgs = cli.imgsOf(rend);
    let rinfo = null;
    if (rimgs[0]) rinfo = pngInfo(Buffer.from(rimgs[0].data, 'base64'));
    check(!rend.isError && rimgs.length === 1 && rinfo?.width === 160 && rinfo?.height === 120 && fs.existsSync(path.join(tmp, 'pistol_mcp.png')), 'mcp: sceneforge_render renders pistol -> PNG image + out file');
    const docs = await cli.callTool('sceneforge_docs');
    check(cli.textOf(docs).includes('sceneforge-mcp.exe') && cli.textOf(docs).includes('sceneforge-gui.exe') && cli.textOf(docs).includes('extrude'), 'mcp: docs mention both programs and new mesh types');
    const resList = await cli.rpc('resources/list');
    check((resList.result?.resources || []).length === 2, 'mcp: resources/list returns 2 resources');
    const unk = await cli.rpc('no/such/method');
    check(unk.error?.code === -32601, 'mcp: unknown method -> -32601');
  } catch (e) {
    check(false, 'headless MCP test harness exception', String(e));
  }
  const code = await cli.close();
  check(code === 0, 'mcp: exits with code 0 on stdin EOF', String(code));
  check(cli.getStderr().trim() === '', 'mcp: writes nothing to stderr', cli.getStderr().slice(0, 200));
}

// ---------------------------------------------------------------
section('GUI application (sceneforge-gui.exe: --shot and live --mcp)');
{
  // 1) automated offscreen frame -> PNG
  const shot = path.join(tmp, 'gui_shot.png');
  const rs = runExe(exeGui, ['examples/pistol.json', '--shot', shot, '--width', '480', '--height', '320', '--clip', 'reload', '--time', '1.2']);
  const sinfo = readPng(shot);
  check(rs.status === 0 && sinfo?.width === 480 && sinfo?.height === 320 && rs.stderr.trim() === '', 'gui --shot renders pistol@reload -> 480x320 PNG', rs.stderr.slice(0, 200));
  const shot2 = path.join(tmp, 'gui_shot_fire.png');
  const rs2 = runExe(exeGui, ['examples/pistol.json', '--shot', shot2, '--width', '480', '--height', '320', '--clip', 'fire', '--time', '0.35', '--pause']);
  check(rs2.status === 0 && readPng(shot2)?.width === 480 && fs.existsSync(shot) && !fs.readFileSync(shot).equals(fs.readFileSync(shot2)), 'gui --shot differs between clips (reload vs fire)');
  const rsBad = runExe(exeGui, ['examples/does_not_exist.json', '--shot', path.join(tmp, 'nope.png')]);
  check(rsBad.status !== 0, 'gui --shot with missing scene fails');
  const rsBadClip = runExe(exeGui, ['examples/pistol.json', '--shot', path.join(tmp, 'gui_shot_badclip.png'), '--clip', 'nosuch', '--width', '320', '--height', '200']);
  check(rsBadClip.status === 0 && /unknown clip 'nosuch'/.test(rsBadClip.stderr), 'gui --shot with unknown clip warns but still renders');

  // GL preview supports spot lights (cone + perspective shadow map in the OpenGL shader)
  const guiSpot = (shadow) => ({
    version: 1,
    render: { width: 240, height: 180, ssaa: 1, background: '#000000', ambient: { color: '#000000', intensity: 0 }, environment: false, shadows: true, exposure: 1 },
    camera: { position: [3.2, 6.0, 6.0], target: [0, 0.5, -0.8], fov: 40 },
    lights: [{ id: 'l', type: 'spot', position: [0, 4, 2.5], direction: [0, -2.0, -2.5], color: '#ffffff', intensity: 24, angle: 26, penumbra: 0.15, shadow }],
    nodes: [
      { id: 'floor', mesh: { type: 'plane', size: 30 }, material: { color: '#808080', roughness: 0.9, metallic: 0 } },
      { id: 'box', position: [0, 1.5, 0], mesh: { type: 'box', size: [1.2, 0.6, 1.2] }, material: { color: '#aaaaaa', roughness: 0.6, metallic: 0 } }
    ]
  });
  const gsOn = path.join(tmp, 'gui_spot_on.json'), gsOff = path.join(tmp, 'gui_spot_off.json');
  fs.writeFileSync(gsOn, JSON.stringify(guiSpot(true)));
  fs.writeFileSync(gsOff, JSON.stringify(guiSpot(false)));
  const gsOnPng = path.join(tmp, 'gui_spot_on.png'), gsOffPng = path.join(tmp, 'gui_spot_off.png');
  const gsOnR = runExe(exeGui, [gsOn, '--shot', gsOnPng, '--width', '360', '--height', '280', '--pause']);
  const gsOffR = runExe(exeGui, [gsOff, '--shot', gsOffPng, '--width', '360', '--height', '280', '--pause']);
  check(gsOnR.status === 0 && gsOffR.status === 0 && readPng(gsOnPng)?.width === 360 && gsOnR.stderr.trim() === '' && gsOffR.stderr.trim() === '', 'GUI GL preview renders spot light (shader compiles, no errors)', gsOnR.stderr.slice(0, 200));
  check(fs.existsSync(gsOnPng) && fs.existsSync(gsOffPng) && !fs.readFileSync(gsOnPng).equals(fs.readFileSync(gsOffPng)), 'GUI GL preview: spot shadow differs from unshadowed spot');
  const gsImg = decodePng(gsOnPng);
  let gsLitPx = 0, gsMaxLum = 0;
  if (gsImg) for (let y = 0; y < gsImg.height; y++) for (let x = 0; x < gsImg.width; x++) { const l = gsImg.lum(x, y); if (l > 20) gsLitPx++; if (l > gsMaxLum) gsMaxLum = l; }
  check(!!gsImg && gsLitPx > 5000 && gsMaxLum > 150 && gsImg.lum(4, 4) < 20 && gsImg.lum(gsImg.width - 5, 4) < 20 && gsImg.lum(4, gsImg.height - 5) < 20 && gsImg.lum(gsImg.width - 5, gsImg.height - 5) < 20, `GUI GL preview: spot cone lights the floor (${gsLitPx}px, max ${Math.round(gsMaxLum)}) and leaves the corners dark`);

  // 2) live window driven over MCP
  const cli = startRpc(exeGui, ['--mcp', '--width', '640', '--height', '420', '--root', root]);
  try {
    const init = await cli.rpc('initialize', { protocolVersion: '2025-06-18', capabilities: {}, clientInfo: { name: 'test', version: '1' } });
    check(init.result?.serverInfo?.name === 'sceneforge-gui' && init.result?.instructions?.includes('sceneforge_gui_open'), 'gui mcp: initialize serverInfo sceneforge-gui');
    cli.notify('notifications/initialized');
    const tools = await cli.rpc('tools/list');
    const names = (tools.result?.tools || []).map(t => t.name);
    check(names.length === 19 && names.includes('sceneforge_gui_open') && names.includes('sceneforge_gui_control') && names.includes('sceneforge_gui_state') && names.includes('sceneforge_gui_screenshot') && names.includes('sceneforge_gui_render') && names.includes('sceneforge_gui_works') && names.includes('sceneforge_render') && names.includes('sceneforge_list_works'), 'gui mcp: tools/list returns 13 shared + 6 GUI tools', names.join(','));

    let r = await cli.callTool('sceneforge_gui_state', {});
    let st = JSON.parse(cli.textOf(r));
    check(st.open === true && st.canvas?.width === 640 && st.canvas?.height === 420 && (st.clips || []).length === 4, 'gui mcp: default scene (pistol) open in 640x420 canvas');
    check(st.worksEnabled === false && st.worksViewOnly === true && st.worksDir === '' && st.work === null, 'gui mcp: without a works folder the GUI starts in view-only mode (worksEnabled:false, worksViewOnly:true)');

    r = await cli.callTool('sceneforge_gui_open', { scene: 'examples/showcase.json' });
    st = JSON.parse(cli.textOf(r));
    check(st.open === true && st.label === 'showcase.json' && st.nodes === 14, 'gui mcp: sceneforge_gui_open by path');

    const pistol = JSON.parse(fs.readFileSync(path.join(root, 'examples', 'pistol.json'), 'utf8'));
    r = await cli.callTool('sceneforge_gui_open', { scene: pistol, clip: 'reload' });
    st = JSON.parse(cli.textOf(r));
    check(st.open === true && st.mode === 'clip' && st.clip === 'reload' && st.playing === true && st.path === '', 'gui mcp: sceneforge_gui_open by JSON object + clip=reload');

    r = await cli.callTool('sceneforge_gui_control', { action: 'pause', time: 4.2, camera: { yaw: 30, pitch: 20, dist: 1.2, target: [0, 0.1, 0], fov: 30 } });
    st = JSON.parse(cli.textOf(r));
    check(st.playing === false && Math.abs(st.time - 4.2) < 1e-6 && st.clip === 'reload', 'gui mcp: control pause + time=4.2');
    check(Math.abs(st.camera.yaw - 30) < 0.01 && Math.abs(st.camera.pitch - 20) < 0.01 && Math.abs(st.camera.dist - 1.2) < 0.01 && Math.abs(st.camera.target[1] - 0.1) < 1e-4 && Math.abs(st.camera.fov - 30) < 0.01, 'gui mcp: camera yaw/pitch/dist/target/fov applied');

    r = await cli.callTool('sceneforge_gui_screenshot', { out: 'gui_live_shot.png' });
    let im = cli.imgsOf(r)[0];
    let ib = im ? Buffer.from(im.data, 'base64') : null;
    check(!!im && im.mimeType === 'image/png' && ib && pngInfo(ib)?.width === 640 && pngInfo(ib)?.height === 420, 'gui mcp: sceneforge_gui_screenshot returns live GL framebuffer PNG 640x420');
    check(fs.existsSync(path.join(root, 'gui_live_shot.png')) && fs.readFileSync(path.join(root, 'gui_live_shot.png')).equals(ib), 'gui mcp: screenshot saved to out (relative to root)');
    try { fs.unlinkSync(path.join(root, 'gui_live_shot.png')); } catch {}

    r = await cli.callTool('sceneforge_gui_render', { width: 320, height: 240, ssaa: 1, out: 'gui_live_render.png' });
    im = cli.imgsOf(r)[0];
    ib = im ? Buffer.from(im.data, 'base64') : null;
    check(!!im && pngInfo(ib)?.width === 320 && pngInfo(ib)?.height === 240 && cli.textOf(r).includes("Software render of the GUI scene: 'pistol' (clip 'reload', t=4.200s)"), 'gui mcp: sceneforge_gui_render software-renders current GUI view (clip reload, t=4.2)');
    check(fs.existsSync(path.join(root, 'gui_live_render.png')) && fs.readFileSync(path.join(root, 'gui_live_render.png')).equals(ib), 'gui mcp: gui_render saved to out');
    try { fs.unlinkSync(path.join(root, 'gui_live_render.png')); } catch {}

    r = await cli.callTool('sceneforge_gui_control', { clip: 'inspect' });
    st = JSON.parse(cli.textOf(r));
    check(st.mode === 'clip' && st.clip === 'inspect' && st.playing === true, 'gui mcp: clip switch to inspect');
    r = await cli.callTool('sceneforge_gui_control', { clip: 3 });
    st = JSON.parse(cli.textOf(r));
    check(st.mode === 'clip' && st.clip === 'reload', 'gui mcp: clip by index 3 => reload');
    r = await cli.callTool('sceneforge_gui_control', { clip: 'nope' });
    st = JSON.parse(cli.textOf(r));
    check(!!st.warning && st.warning.includes('unknown clip'), 'gui mcp: unknown clip -> warning in state');
    r = await cli.callTool('sceneforge_gui_control', { action: 'timeline', time: 2.0, playing: false, camera: { fit: true } });
    st = JSON.parse(cli.textOf(r));
    check(st.mode === 'timeline' && st.clip === null && st.playing === false && Math.abs(st.time - 2.0) < 1e-6 && st.camera.dist > 0.1, 'gui mcp: action=timeline + time=2.0 + playing=false + camera.fit');
    r = await cli.callTool('sceneforge_gui_control', { action: 'step', step: 0.1 });
    st = JSON.parse(cli.textOf(r));
    check(st.playing === false && Math.abs(st.time - 2.1) < 1e-6, 'gui mcp: action=step +0.1 => time 2.1');
    r = await cli.callTool('sceneforge_gui_control', { action: 'restart' });
    st = JSON.parse(cli.textOf(r));
    check(st.playing === true && st.time === 0, 'gui mcp: action=restart => time 0, playing');

    r = await cli.callTool('sceneforge_gui_open', { scene: '{"version":1,"name":"tiny","nodes":[{"id":"c","mesh":"box"}]}' });
    st = JSON.parse(cli.textOf(r));
    check(st.open === true && st.label === 'tiny' && st.nodes === 1, 'gui mcp: sceneforge_gui_open from JSON string');
    r = await cli.callTool('sceneforge_gui_open', { scene: 'no_such_file.json' });
    check(r.isError === true && cli.textOf(r).includes('no_such_file.json'), 'gui mcp: gui_open missing file -> isError');

    r = await cli.callTool('sceneforge_validate', { scene: pistol });
    check(!r.isError && cli.textOf(r).startsWith('OK: valid scene'), 'gui mcp: shared tool sceneforge_validate works inside GUI host');
    r = await cli.callTool('sceneforge_render', { scene: pistol, time: 0.35, width: 128, height: 96, ssaa: 1 });
    check(!r.isError && cli.imgsOf(r).length === 1 && pngInfo(Buffer.from(cli.imgsOf(r)[0].data, 'base64'))?.width === 128, 'gui mcp: shared tool sceneforge_render works inside GUI host');
    r = await cli.rpc('tools/call', { name: 'no_such_tool', arguments: {} });
    check(r.error?.code === -32602, 'gui mcp: unknown tool -> -32602');
  } catch (e) {
    check(false, 'GUI MCP test harness exception', String(e));
  }
  const code = await cli.close();
  check(code === 0, 'gui mcp: window closes and exits 0 on stdin EOF', String(code));
  check(cli.getStderr().trim() === '', 'gui mcp: writes nothing to stderr', cli.getStderr().slice(0, 200));
}

// ---------------------------------------------------------------
section('AI works library (works folder, one file per work, MCP/CLI work tools, GUI tabs)');
{
  const wcli = path.join(tmp, 'works_cli');
  const wp = path.join(wcli, 'pistol-work.sfwork.json');
  // --- CLI: save a scene/animation as one self-contained work file
  const s1 = run(['work', 'save', 'examples/pistol.json', '--works', wcli, '--title', 'Pistol Work']);
  check(s1.status === 0 && s1.stdout.includes("Saved work 'Pistol Work'") && s1.stdout.includes('id: pistol-work') && s1.stdout.includes('uri: sceneforge://works/pistol-work'), 'work save: prints id/file/uri', s1.stderr || s1.stdout);
  check(fs.existsSync(wp) && fs.readdirSync(wcli).sort().join(',') === ['pistol-work.sfwork.json', 'sceneforge-mcp.json'].sort().join(','), 'work save: one <id>.sfwork.json file in the works folder (folder is created on demand) + universal sceneforge-mcp.json', fs.readdirSync(wcli).join(','));
  let wenv = null; try { wenv = JSON.parse(fs.readFileSync(wp, 'utf8')); } catch {}
  const wprev = wenv?.preview ? Buffer.from(wenv.preview, 'base64') : null;
  const wprevInfo = wprev ? pngInfo(wprev) : null;
  check(!!wenv && wenv.format === 'sceneforge.work' && wenv.version === 1 && wenv.id === 'pistol-work' && wenv.title === 'Pistol Work' && wenv.kind === 'animation' && wenv.source === 'json' && wenv.nodes === 77 && wenv.clips === 4 && Math.abs(wenv.duration - 13.05) < 0.05 && !!wenv.scene && wenv.scene.name === 'pistol' && wenv.scene.nodes?.length === 6 && Object.keys(wenv.scene.animations?.clips || {}).length === 4 && wenv.scene.animations?.timeline?.length === 6, 'work file: self-contained envelope (format/id/title/kind/source/counts + original scene JSON)', JSON.stringify(Object.keys(wenv || {})));
  check(!!wprevInfo && wprevInfo.width === 160 && wprevInfo.height >= 60 && wprevInfo.height <= 160, 'work file: embedded base64 PNG preview', JSON.stringify(wprevInfo));
  const wscene = path.join(tmp, 'work_roundtrip.json');
  fs.writeFileSync(wscene, JSON.stringify(wenv.scene));
  const wrv = run(['validate', wscene]);
  check(wrv.status === 0 && wrv.stdout.includes('77 node(s)'), 'work file: the stored scene JSON re-validates to the same 77-node scene', wrv.stdout.slice(0, 120));
  // re-saving the same title updates the same work (keeps "created", updates "updated", explicit kind)
  wenv.created = '2020-01-01T00:00:00Z';
  fs.writeFileSync(wp, JSON.stringify(wenv));
  const s2 = run(['work', 'save', 'examples/pistol.json', '--works', wcli, '--title', 'Pistol Work', '--kind', 'scene']);
  let wenv2 = null; try { wenv2 = JSON.parse(fs.readFileSync(wp, 'utf8')); } catch {}
  check(s2.status === 0 && s2.stdout.includes("Updated work 'Pistol Work'") && fs.readdirSync(wcli).filter(f => f.endsWith('.sfwork.json')).length === 1 && fs.readdirSync(wcli).sort().join(',') === ['pistol-work.sfwork.json', 'sceneforge-mcp.json'].sort().join(',') && !!wenv2 && wenv2.created === '2020-01-01T00:00:00Z' && wenv2.updated !== '2020-01-01T00:00:00Z' && wenv2.kind === 'scene' && wenv2.source === 'json', 'work save: same title updates in place (keeps created, updates updated, explicit kind)');
  // list / show / delete
  const l1 = run(['work', 'list', '--works', wcli, '--json']);
  let lj = null; try { lj = JSON.parse(l1.stdout); } catch {}
  check(l1.status === 0 && lj?.count === 1 && lj.worksDir === wcli && lj.works?.[0]?.id === 'pistol-work' && lj.works[0].uri === 'sceneforge://works/pistol-work' && lj.works[0].kind === 'scene' && lj.works[0].hasPreview === true && lj.works[0].nodes === 77, 'work list --json: metadata + MCP uri', l1.stderr || l1.stdout.slice(0, 160));
  const l1t = run(['work', 'list', '--works', wcli]);
  check(l1t.status === 0 && l1t.stdout.includes('Works folder:') && l1t.stdout.includes('pistol-work') && l1t.stdout.includes('Pistol Work'), 'work list: human-readable table');
  const sh1 = run(['work', 'show', 'Pistol Work', '--works', wcli]);
  let shj = null; try { shj = JSON.parse(sh1.stdout); } catch {}
  check(sh1.status === 0 && shj?.format === 'sceneforge.work' && shj.scene?.name === 'pistol' && shj.scene?.nodes?.length === 6, 'work show <title> returns the work JSON envelope');
  const d1 = run(['work', 'delete', 'pistol-work', '--works', wcli]);
  check(d1.status === 0 && d1.stdout.includes("Deleted work 'Pistol Work'") && !fs.existsSync(wp) && fs.readdirSync(wcli).sort().join(',') === 'sceneforge-mcp.json', 'work delete: removes the work file from the folder (MCP config stays)', fs.readdirSync(wcli).join(','));
  const dmiss = run(['work', 'delete', 'pistol-work', '--works', wcli]);
  check(dmiss.status === 1 && /work not found/.test(dmiss.stderr), 'work delete: missing work -> exit 1');
  // invalid scene -> validation error, nothing written
  const badScene = path.join(tmp, 'work_bad.json');
  fs.writeFileSync(badScene, JSON.stringify({ version: 1, nodes: [{ id: 'a', mesh: { type: 'boks' } }] }));
  const sb = run(['work', 'save', badScene, '--works', wcli, '--title', 'Bad Work']);
  check(sb.status === 1 && /scene validation failed/.test(sb.stderr) && !fs.existsSync(path.join(wcli, 'bad-work.sfwork.json')), 'work save: invalid scene fails validation and writes nothing');
  // settings file with "worksDir" (the same file the GUI writes) is used when --works is not passed
  const wset = path.join(tmp, 'works_settings');
  const setFile = path.join(tmp, 'gui_settings.json');
  fs.writeFileSync(setFile, JSON.stringify({ version: 1, worksDir: wset }, null, 2));
  const ss = run(['work', 'save', 'examples/basic.json', '--settings', setFile, '--title', 'From Settings']);
  check(ss.status === 0 && fs.existsSync(path.join(wset, 'from-settings.sfwork.json')), 'work save --settings: uses "worksDir" from the settings file (same file as the GUI)', ss.stderr);
  const sw = run(['work', 'list', '--works', wcli, '--settings', setFile, '--json']);
  let swj = null; try { swj = JSON.parse(sw.stdout); } catch {}
  check(sw.status === 0 && swj?.worksDir === wcli, 'work --works overrides the settings file');
  const sn = run(['work', 'list']);
  check(sn.status === 1 && /no works folder/.test(sn.stderr), 'work list: no works folder selected -> exit 1 with hint');

  // --- universal MCP config in the works folder: one file for all AI clients ("mcpServers" + "mcp")
  const wcfg = path.join(wcli, 'sceneforge-mcp.json');
  const cExe = path.join(root, 'build', 'sceneforge-mcp.exe');
  const cArgs = ['--root', root, '--works', wcli];
  let cj = null; try { cj = JSON.parse(fs.readFileSync(wcfg, 'utf8')); } catch {}
  check(!!cj && cj.format === 'sceneforge.mcp' && cj.version === 1 && cj.worksDir === wcli && cj.root === root && cj.mcpServers?.sceneforge?.command === cExe && JSON.stringify(cj.mcpServers.sceneforge.args) === JSON.stringify(cArgs) && cj.mcp?.sceneforge?.type === 'local' && JSON.stringify(cj.mcp.sceneforge.command) === JSON.stringify([cExe, ...cArgs]) && cj.mcp.sceneforge.enabled === true, 'universal MCP config: sceneforge-mcp.json has mcpServers (mcp-client/Claude/Cursor) and mcp (OpenCode) with --root/--works', JSON.stringify(cj && { s: cj.mcpServers, m: cj.mcp }));
  const cfgList = runExe(exeMcpClient, ['--config', wcfg, '--list']);
  const cfgListTxt = cfgList.stdout.replace(/\r/g, '');
  check(cfgList.status === 0 && /^sceneforge\s+stdio\s+.*sceneforge-mcp\.exe --root/m.test(cfgListTxt) && cfgListTxt.includes('--works ' + wcli), 'universal MCP config: mcp-client --list reads sceneforge-mcp.json as a stdio server with --root/--works', cfgList.stderr.trim() + ' ' + cfgListTxt.slice(0, 160));
  const cfgChk = runExe(exeMcpClient, ['--config', wcfg, '--check']);
  check(cfgChk.status === 0 && /OK: 1 server\(s\)/.test(cfgChk.stdout), 'universal MCP config: mcp-client --check accepts sceneforge-mcp.json', cfgChk.stderr.trim());
  const cfgTools = runExe(exeMcpClient, ['--config', wcfg, '--tools', 'sceneforge', '--json']);
  let cfgTj = null; try { cfgTj = JSON.parse(cfgTools.stdout); } catch {}
  check(cfgTools.status === 0 && cfgTj?.tools?.length === 13 && cfgTj.tools.some(t => t.name === 'sceneforge_list_works'), 'universal MCP config: mcp-client launches sceneforge-mcp.exe from sceneforge-mcp.json and lists 13 tools', cfgTools.stderr.trim() + ' ' + cfgTools.stdout.slice(0, 120));
  // CLI: sceneforge work mcp (creates the folder on demand, writes/refreshes the config in place)
  const wmcpCfg = path.join(tmp, 'works_mcp_cmd');
  const sMcp = run(['work', 'mcp', '--works', wmcpCfg, '--json']);
  let smj = null; try { smj = JSON.parse(sMcp.stdout); } catch {}
  const smPath = path.join(wmcpCfg, 'sceneforge-mcp.json');
  check(sMcp.status === 0 && smj?.worksDir === wmcpCfg && smj?.mcpConfig === smPath && fs.existsSync(smPath), 'work mcp --json: creates the folder on demand, writes sceneforge-mcp.json and prints its path', sMcp.stderr || sMcp.stdout.slice(0, 160));
  const sMcpT = run(['work', 'mcp', '--works', wmcpCfg]);
  check(sMcpT.status === 0 && sMcpT.stdout.includes(smPath) && sMcpT.stdout.includes('mcpServers') && sMcpT.stdout.includes('OpenCode') && fs.readdirSync(wmcpCfg).length === 1, 'work mcp: human-readable output, re-run updates the same file in place', sMcpT.stderr || sMcpT.stdout.slice(0, 160));
  const lMcp = run(['work', 'list', '--works', wmcpCfg, '--json']);
  let lmj = null; try { lmj = JSON.parse(lMcp.stdout); } catch {}
  check(lMcp.status === 0 && lmj?.mcpConfig === smPath && lmj.count === 0, 'work list --json: reports mcpConfig of the universal MCP config in the works folder');
  // a foreign sceneforge-mcp.json (no "format": "sceneforge.mcp" marker) is never overwritten
  const wForeign = path.join(tmp, 'works_foreign_cfg');
  fs.mkdirSync(wForeign, { recursive: true });
  const foreignCfg = JSON.stringify({ mcpServers: { mine: { command: 'other.exe', args: [] } } }, null, 2);
  fs.writeFileSync(path.join(wForeign, 'sceneforge-mcp.json'), foreignCfg);
  const f1 = run(['work', 'mcp', '--works', wForeign, '--json']);
  let f1j = null; try { f1j = JSON.parse(f1.stdout); } catch {}
  const fAlt = path.join(wForeign, 'sceneforge-mcp-1.json');
  check(f1.status === 0 && f1j?.mcpConfig === fAlt && fs.existsSync(fAlt) && fs.readFileSync(path.join(wForeign, 'sceneforge-mcp.json'), 'utf8') === foreignCfg, 'universal MCP config: a foreign sceneforge-mcp.json is never overwritten (alternative sceneforge-mcp-1.json is used)', f1.stderr || f1.stdout.slice(0, 160));
  const f2 = run(['work', 'mcp', '--works', wForeign, '--json']);
  let f2j = null; try { f2j = JSON.parse(f2.stdout); } catch {}
  check(f2.status === 0 && f2j?.mcpConfig === fAlt && fs.readdirSync(wForeign).sort().join(',') === 'sceneforge-mcp-1.json,sceneforge-mcp.json' && fs.readFileSync(path.join(wForeign, 'sceneforge-mcp.json'), 'utf8') === foreignCfg, 'universal MCP config: re-run updates its own alt config in place, foreign file untouched', fs.readdirSync(wForeign).join(','));

  // --- headless MCP: sceneforge_save_work / list_works / load_work / delete_work + resources
  const wmcp = path.join(tmp, 'works_mcp');
  fs.mkdirSync(wmcp, { recursive: true });
  // foreign/unrelated files in the same folder must be ignored (only SceneForge works are listed)
  fs.writeFileSync(path.join(wmcp, 'notes.txt'), 'not a work');
  fs.writeFileSync(path.join(wmcp, 'other.json'), JSON.stringify({ hello: 'world' }));
  fs.writeFileSync(path.join(wmcp, 'alien.sfwork.json'), JSON.stringify({ format: 'someone.else', version: 1, id: 'alien', nodes: [] }));
  fs.writeFileSync(path.join(wmcp, 'broken.sfwork.json'), '{ this is not json');
  const mcp = startRpc(exeMcp, ['--root', root, '--works', wmcp]);
  try {
    await mcp.rpc('initialize', { protocolVersion: '2025-06-18', capabilities: {}, clientInfo: { name: 'test', version: '1' } });
    mcp.notify('notifications/initialized');
    const pistol = JSON.parse(fs.readFileSync(path.join(root, 'examples', 'pistol.json'), 'utf8'));
    const simple = JSON.parse(fs.readFileSync(path.join(root, 'examples', 'basic.json'), 'utf8'));
    let rl = await mcp.rpc('resources/list');
    let uris = (rl.result?.resources || []).map(x => x.uri);
    check(uris.length === 3 && uris.includes('sceneforge://works') && uris.includes('sceneforge://guide') && uris.includes('sceneforge://schema'), 'works mcp: resources/list adds sceneforge://works when a folder is set (foreign files ignored)', uris.join(','));
    let r = await mcp.callTool('sceneforge_list_works', {});
    let lw = null; try { lw = JSON.parse(mcp.textOf(r)); } catch {}
    check(!r.isError && lw?.count === 0 && lw.worksDir === wmcp && Array.isArray(lw.works) && lw.mcpConfig === path.join(wmcp, 'sceneforge-mcp.json') && fs.existsSync(lw.mcpConfig), 'works mcp: list_works ignores foreign/broken files in the folder and reports the universal mcpConfig', mcp.textOf(r).slice(0, 200));
    // invalid scene -> isError, nothing written
    r = await mcp.callTool('sceneforge_save_work', { scene: { version: 1, nodes: [{ id: 'a', mesh: { type: 'boks' } }, { id: 'a', mesh: 'box' }] }, title: 'Bad' });
    check(r.isError === true && mcp.textOf(r).includes('scene validation failed') && !fs.existsSync(path.join(wmcp, 'bad.sfwork.json')), 'works mcp: save_work validates the scene and writes nothing on errors');
    // save from a JSON object (pistol = animation) -> one file, source mcp, embedded preview
    r = await mcp.callTool('sceneforge_save_work', { scene: pistol, title: 'MCP Pistol' });
    const mp = path.join(wmcp, 'mcp-pistol.sfwork.json');
    let menv = null; try { menv = JSON.parse(fs.readFileSync(mp, 'utf8')); } catch {}
    const mprev = menv?.preview ? pngInfo(Buffer.from(menv.preview, 'base64')) : null;
    check(!r.isError && mcp.textOf(r).includes("Saved work 'MCP Pistol'") && mcp.textOf(r).includes('id: mcp-pistol') && mcp.textOf(r).includes('uri: sceneforge://works/mcp-pistol') && mcp.textOf(r).includes('file: ' + mp), 'works mcp: save_work returns id/file/uri', mcp.textOf(r).slice(0, 200));
    const savImgs = mcp.imgsOf(r);
    const savPrev = savImgs[0] ? pngInfo(Buffer.from(savImgs[0].data, 'base64')) : null;
    check(!r.isError && savImgs.length === 1 && savImgs[0].mimeType === 'image/png' && !!savPrev && savPrev.width === 160 && Buffer.from(savImgs[0].data, 'base64').equals(Buffer.from(menv.preview, 'base64')), 'works mcp: save_work returns the embedded preview as a PNG image (AI sees what it saved)', JSON.stringify(savPrev));
    check(!!menv && menv.format === 'sceneforge.work' && menv.source === 'mcp' && menv.kind === 'animation' && menv.nodes === 77 && menv.clips === 4 && menv.scene?.name === 'pistol' && menv.scene?.nodes?.length === 6 && !!mprev && mprev.width === 160, 'works mcp: saved work file has format/source=mcp/kind=animation/embedded preview/scene', JSON.stringify(mprev));
    // save from a JSON object (scene without clips -> kind=scene), from a .json path and from a JSON string
    r = await mcp.callTool('sceneforge_save_work', { scene: simple, title: 'MCP Simple' });
    const msp = path.join(wmcp, 'mcp-simple.sfwork.json');
    check(!r.isError && fs.existsSync(msp) && JSON.parse(fs.readFileSync(msp, 'utf8')).kind === 'scene', 'works mcp: save_work auto kind=scene for a scene without clips');
    r = await mcp.callTool('sceneforge_save_work', { scene: 'examples/product.json', title: 'MCP Product', id: 'prod-custom' });
    check(!r.isError && fs.existsSync(path.join(wmcp, 'prod-custom.sfwork.json')) && mcp.textOf(r).includes('id: prod-custom'), 'works mcp: save_work accepts a .json path relative to --root and an explicit id');
    r = await mcp.callTool('sceneforge_save_work', { scene: JSON.stringify({ version: 1, name: 'tiny', nodes: [{ id: 'c', mesh: 'box' }] }), title: 'MCP Tiny', preview: false });
    const mtp = path.join(wmcp, 'mcp-tiny.sfwork.json');
    const mtj = fs.existsSync(mtp) ? JSON.parse(fs.readFileSync(mtp, 'utf8')) : null;
    check(!r.isError && !!mtj && mtj.title === 'MCP Tiny' && mtj.clips === 0 && !mtj.preview, 'works mcp: save_work accepts a JSON string and preview:false (no embedded thumbnail)');
    // re-save the same title -> updated in place, single file, created preserved
    menv.created = '2020-02-02T00:00:00Z';
    fs.writeFileSync(mp, JSON.stringify(menv));
    r = await mcp.callTool('sceneforge_save_work', { scene: pistol, title: 'MCP Pistol' });
    let menv2 = null; try { menv2 = JSON.parse(fs.readFileSync(mp, 'utf8')); } catch {}
    check(!r.isError && mcp.textOf(r).includes("Updated work 'MCP Pistol'") && !!menv2 && menv2.created === '2020-02-02T00:00:00Z' && menv2.updated !== menv2.created && fs.existsSync(mp) && fs.readdirSync(wmcp).sort().join(',') === ['alien.sfwork.json', 'broken.sfwork.json', 'mcp-pistol.sfwork.json', 'mcp-simple.sfwork.json', 'mcp-tiny.sfwork.json', 'notes.txt', 'other.json', 'prod-custom.sfwork.json', 'sceneforge-mcp.json'].sort().join(','), 'works mcp: save_work with the same title updates the work in place (keeps created, no duplicate file)', (r.stderr || '') + mcp.textOf(r).slice(0, 120));
    // list_works: only our 4 works (foreign files ignored)
    r = await mcp.callTool('sceneforge_list_works', {});
    let lj2 = null; try { lj2 = JSON.parse(mcp.textOf(r)); } catch {}
    check(!r.isError && lj2?.count === 4 && lj2.works.every(x => x.id !== 'alien' && x.uri === 'sceneforge://works/' + x.id) && lj2.works.some(x => x.id === 'mcp-pistol' && x.source === 'mcp' && x.kind === 'animation' && x.hasPreview === true) && lj2.works.some(x => x.id === 'mcp-tiny' && x.hasPreview === false), 'works mcp: list_works returns only SceneForge works with metadata + uris', JSON.stringify(lj2?.works?.map(x => x.id)));
    check(!!lj2 && lj2.works.every((x, i, a) => i === 0 || a[i - 1].updated >= x.updated) && lj2.works[0].id === 'mcp-pistol', 'works mcp: list_works is sorted by updated (newest first)', JSON.stringify(lj2?.works?.map(x => x.updated)));
    // resources: sceneforge://works + one per work
    rl = await mcp.rpc('resources/list');
    uris = (rl.result?.resources || []).map(x => x.uri);
    check(uris.length === 7 && uris.includes('sceneforge://works') && uris.includes('sceneforge://works/mcp-pistol') && uris.includes('sceneforge://works/prod-custom') && !uris.some(u => u.includes('alien')), 'works mcp: resources/list exposes sceneforge://works + sceneforge://works/<id>', uris.join(','));
    let rr = await mcp.rpc('resources/read', { uri: 'sceneforge://works' });
    let wr = null; try { wr = JSON.parse(rr.result?.contents?.[0]?.text || ''); } catch {}
    check(!!wr && wr.count === 4 && wr.worksDir === wmcp && rr.result?.contents?.[0]?.mimeType === 'application/json', 'works mcp: resources/read sceneforge://works returns the JSON list');
    rr = await mcp.rpc('resources/read', { uri: 'sceneforge://works/mcp-pistol' });
    let we = null; try { we = JSON.parse(rr.result?.contents?.[0]?.text || ''); } catch {}
    check(!!we && we.format === 'sceneforge.work' && we.id === 'mcp-pistol' && we.scene?.name === 'pistol' && we.scene?.nodes?.length === 6, 'works mcp: resources/read sceneforge://works/<id> returns the work envelope');
    // load_work by id, title, file name
    r = await mcp.callTool('sceneforge_load_work', { work: 'mcp-pistol' });
    let le = null; try { le = JSON.parse(mcp.textOf(r)); } catch {}
    check(!r.isError && le?.id === 'mcp-pistol' && le.nodes === 77 && le.scene?.name === 'pistol' && le.scene?.nodes?.length === 6 && le.preview?.length > 100, 'works mcp: load_work by id returns the full work JSON');
    const loadImgs = mcp.imgsOf(r);
    const loadPrev = loadImgs[0] ? pngInfo(Buffer.from(loadImgs[0].data, 'base64')) : null;
    check(!r.isError && loadImgs.length === 1 && loadImgs[0].mimeType === 'image/png' && !!loadPrev && loadPrev.width === 160 && Buffer.from(loadImgs[0].data, 'base64').equals(Buffer.from(le.preview, 'base64')), 'works mcp: load_work also returns the embedded preview PNG image', JSON.stringify(loadPrev));
    r = await mcp.callTool('sceneforge_load_work', { work: 'MCP Simple' });
    let le2 = null; try { le2 = JSON.parse(mcp.textOf(r)); } catch {}
    check(!r.isError && le2?.id === 'mcp-simple', 'works mcp: load_work by title');
    r = await mcp.callTool('sceneforge_load_work', { work: 'prod-custom.sfwork.json' });
    check(!r.isError && mcp.textOf(r).includes('"id": "prod-custom"'), 'works mcp: load_work by file name');
    r = await mcp.callTool('sceneforge_load_work', { work: 'nosuch' });
    check(r.isError === true && /work not found/.test(mcp.textOf(r)), 'works mcp: load_work unknown -> isError');
    // view_work: render any saved work (by id/title/clip) into PNG image(s) so the AI can see what it made
    r = await mcp.callTool('sceneforge_view_work', { work: 'mcp-pistol', time: 0.5, width: 192, height: 128, ssaa: 1 });
    const vw1 = mcp.imgsOf(r);
    const vw1i = vw1[0] ? pngInfo(Buffer.from(vw1[0].data, 'base64')) : null;
    check(!r.isError && vw1.length === 1 && vw1[0].mimeType === 'image/png' && vw1i?.width === 192 && vw1i?.height === 128 && mcp.textOf(r).includes("Work 'MCP Pistol'") && mcp.textOf(r).includes('clips: 4'), 'works mcp: view_work renders a saved work (by id) into a PNG image', mcp.textOf(r).slice(0, 200));
    const vOutDir = path.join(tmp, 'view_out');
    r = await mcp.callTool('sceneforge_view_work', { work: 'MCP Pistol', times: [0, 0.6], width: 128, height: 96, ssaa: 1, outDir: vOutDir, prefix: 'vw' });
    const vw2 = mcp.imgsOf(r);
    const vw2a = vw2[0] ? Buffer.from(vw2[0].data, 'base64') : null, vw2b = vw2[1] ? Buffer.from(vw2[1].data, 'base64') : null;
    check(!r.isError && vw2.length === 2 && !!vw2a && !!vw2b && !vw2a.equals(vw2b) && pngInfo(vw2a)?.width === 128 && fs.existsSync(path.join(vOutDir, 'vw_00.png')) && fs.existsSync(path.join(vOutDir, 'vw_01.png')), 'works mcp: view_work with times returns several differing PNG frames (animation check) and saves them to outDir', mcp.textOf(r).slice(0, 200));
    const vClipPng = path.join(tmp, 'view_clip.png');
    r = await mcp.callTool('sceneforge_view_work', { work: 'mcp-pistol', clip: 'reload', time: 0.2, width: 128, height: 96, ssaa: 1, out: vClipPng });
    check(!r.isError && mcp.imgsOf(r).length === 1 && mcp.textOf(r).includes("Playing clip 'reload'") && fs.existsSync(vClipPng) && readPng(vClipPng)?.width === 128, 'works mcp: view_work with clip plays only that clip and saves the frame to out', mcp.textOf(r).slice(0, 200));
    r = await mcp.callTool('sceneforge_view_work', { work: 'mcp-pistol', clip: 'nosuch' });
    check(r.isError === true && /unknown clip 'nosuch' \(available clips: 'idle', 'fire', 'inspect', 'reload'\)/.test(mcp.textOf(r)), 'works mcp: view_work unknown clip -> isError with available clips', mcp.textOf(r).slice(0, 160));
    r = await mcp.callTool('sceneforge_view_work', { work: 'nosuch' });
    check(r.isError === true && /work not found/.test(mcp.textOf(r)), 'works mcp: view_work unknown work -> isError');
    r = await mcp.callTool('sceneforge_view_work', {});
    check(r.isError === true && /missing required argument 'work'/.test(mcp.textOf(r)), 'works mcp: view_work without work -> isError');
    // delete_work removes only the work file
    r = await mcp.callTool('sceneforge_delete_work', { work: 'MCP Tiny' });
    check(!r.isError && !fs.existsSync(mtp) && fs.existsSync(path.join(wmcp, 'notes.txt')), 'works mcp: delete_work removes the work file (foreign files untouched)');
    await mcp.callTool('sceneforge_delete_work', { work: 'MCP Simple' });
    check(!fs.existsSync(msp) && fs.existsSync(path.join(wmcp, 'alien.sfwork.json')), 'works mcp: delete_work leaves unrelated files in the folder');
    r = await mcp.callTool('sceneforge_delete_work', { work: 'MCP Tiny' });
    check(r.isError === true, 'works mcp: delete_work missing work -> isError');
    rl = await mcp.rpc('resources/list');
    uris = (rl.result?.resources || []).map(x => x.uri);
    check(uris.length === 5 && !uris.includes('sceneforge://works/mcp-tiny') && uris.includes('sceneforge://works/mcp-pistol'), 'works mcp: deleted works disappear from resources/list', uris.join(','));
  } catch (e) {
    check(false, 'works mcp test harness exception', String(e));
  }
  const wcode = await mcp.close();
  check(wcode === 0 && mcp.getStderr().trim() === '', 'works mcp: exits 0 with empty stderr', mcp.getStderr().slice(0, 200));

  // --- without a works folder / with --settings
  const mcpNo = startRpc(exeMcp, ['--root', root]);
  try {
    await mcpNo.rpc('initialize', { protocolVersion: '2025-06-18', capabilities: {}, clientInfo: { name: 'test', version: '1' } });
    mcpNo.notify('notifications/initialized');
    let r = await mcpNo.callTool('sceneforge_list_works', {});
    check(r.isError === true && /works folder is not selected/.test(mcpNo.textOf(r)), 'works mcp: list_works without a works folder -> isError with hint');
    r = await mcpNo.callTool('sceneforge_save_work', { scene: 'examples/basic.json' });
    check(r.isError === true && /works folder is not selected/.test(mcpNo.textOf(r)), 'works mcp: save_work without a works folder -> isError with hint');
    r = await mcpNo.callTool('sceneforge_view_work', { work: 'anything' });
    check(r.isError === true && /works folder is not selected/.test(mcpNo.textOf(r)), 'works mcp: view_work without a works folder -> isError with hint');
    const rl = await mcpNo.rpc('resources/list');
    check((rl.result?.resources || []).length === 2, 'works mcp: resources/list stays 2 without a works folder');
    const rr = await mcpNo.rpc('resources/read', { uri: 'sceneforge://works' });
    check(rr.error?.code === -32602, 'works mcp: resources/read sceneforge://works without a folder -> -32602');
  } catch (e) {
    check(false, 'works mcp (no folder) harness exception', String(e));
  }
  await mcpNo.close();
  const mcpSet = startRpc(exeMcp, ['--root', root, '--settings', setFile]);
  try {
    await mcpSet.rpc('initialize', { protocolVersion: '2025-06-18', capabilities: {}, clientInfo: { name: 'test', version: '1' } });
    mcpSet.notify('notifications/initialized');
    const r = await mcpSet.callTool('sceneforge_list_works', {});
    let lj3 = null; try { lj3 = JSON.parse(mcpSet.textOf(r)); } catch {}
    check(!r.isError && lj3?.worksDir === wset && lj3.count === 1 && lj3.works?.[0]?.id === 'from-settings' && lj3.works[0].source === 'json', 'works mcp --settings: uses the works folder chosen by the GUI (worksDir in settings)', mcpSet.textOf(r).slice(0, 160));
  } catch (e) {
    check(false, 'works mcp (--settings) harness exception', String(e));
  }
  await mcpSet.close();

  // --- GUI: works tabs bar above the 3D canvas (--shot-window captures the whole client area)
  const wgui = path.join(tmp, 'works_gui');
  run(['work', 'save', 'examples/pistol.json', '--works', wgui, '--title', 'GUI Pistol']);
  run(['work', 'save', 'examples/showcase.json', '--works', wgui, '--title', 'GUI Showcase']);
  const gset = path.join(tmp, 'gui_settings_live.json');
  fs.writeFileSync(gset, JSON.stringify({ version: 1, worksDir: wgui }, null, 2));
  const wsAll = path.join(tmp, 'gui_win_tabs.png');
  const wsOpen = path.join(tmp, 'gui_win_open.png');
  const wsOnly = path.join(tmp, 'gui_win_viewonly.png');
  const rsW = runExe(exeGui, ['--works', wgui, '--shot-window', wsAll, '--width', '640', '--height', '420']);
  const wiAll = readPng(wsAll);
  check(rsW.status === 0 && rsW.stderr.trim() === '' && wiAll?.width === 640 && wiAll?.height === 420 + 96 + 26, 'gui --shot-window: client = 3D canvas (640x420) + works tabs bar (96) + status (26) = 640x542', rsW.stderr.slice(0, 200));
  const wsSet = runExe(exeGui, ['--settings', gset, '--shot-window', wsAll.replace('gui_win_tabs', 'gui_win_settings'), '--width', '480', '--height', '300']);
  check(wsSet.status === 0 && wsSet.stderr.trim() === '' && readPng(path.join(tmp, 'gui_win_settings.png'))?.width === 480 && readPng(path.join(tmp, 'gui_win_settings.png'))?.height === 300 + 96 + 26, 'gui --settings: reads "worksDir" from the settings file and shows the works tabs', wsSet.stderr.slice(0, 200));
  const wsNo = runExe(exeGui, ['--shot-window', wsOnly, '--width', '480', '--height', '300']);
  check(wsNo.status === 0 && wsNo.stderr.trim() === '' && readPng(wsOnly)?.width === 480 && readPng(wsOnly)?.height === 300 + 30 + 26, 'gui --shot-window without settings: view-only bar (30px), no modal dialogs');
  const wsNoWorks = path.join(tmp, 'gui_win_noworks.png');
  const rsNW = runExe(exeGui, ['--works', wgui, '--no-works', '--shot-window', wsNoWorks, '--width', '480', '--height', '300']);
  check(rsNW.status === 0 && readPng(wsNoWorks)?.height === 300 + 30 + 26, 'gui --no-works: view-only mode even when --works is given');
  const shotW = path.join(tmp, 'gui_shot_with_works.png');
  const rsShotW = runExe(exeGui, ['--works', wgui, '--shot', shotW, '--width', '480', '--height', '320']);
  check(rsShotW.status === 0 && rsShotW.stderr.trim() === '' && readPng(shotW)?.width === 480 && readPng(shotW)?.height === 320, 'gui --shot: 3D canvas PNG stays exactly width x height even with the works bar');
  // pixel checks: tabs with thumbnails in the top bar, 3D canvas below
  const wiDec = decodePng(wsAll);
  let tabBg = 0, thumbPx = 0, canvasPx = 0, delX = 0, resetPx = 0;
  if (wiDec && wiDec.channels >= 3) {
    const px = (x, y) => { const i = (y * wiDec.width + x) * wiDec.channels; return [wiDec.data[i], wiDec.data[i + 1], wiDec.data[i + 2]]; };
    for (let y = 0; y < 96; y++) for (let x = 0; x < wiDec.width; x++) { const [r, g, b] = px(x, y); if (Math.abs(r - 24) < 6 && Math.abs(g - 28) < 6 && Math.abs(b - 38) < 6) tabBg++; }
    // "Сбросить" button: right strip of the works bar (W=640 -> x 562..634, y 36..60), bg RGB(40,48,66)
    for (let y = 36; y < 60; y++) for (let x = 562; x < 634; x++) { const [r, g, b] = px(x, y); if (Math.abs(r - 40) < 6 && Math.abs(g - 48) < 6 && Math.abs(b - 66) < 6) resetPx++; }
    for (const tx of [6, 6 + 170]) for (let y = 13; y < 69; y++) for (let x = tx + 8; x < tx + 8 + 76; x++) { const [r, g, b] = px(x, y); if (Math.abs(r - g) + Math.abs(g - b) > 40 && r + g + b > 120) thumbPx++; }
    for (let y = 100; y < 500; y += 2) for (let x = 0; x < wiDec.width; x += 2) { const [r, g, b] = px(x, y); if (Math.abs(r - g) + Math.abs(g - b) > 30) canvasPx++; }
    // delete button glyph "x" of the first tab (dim grey on the tab) - just require some text pixels inside the delete rect
    for (let y = 11; y < 29; y++) for (let x = 6 + 164 - 24; x < 6 + 164 - 6; x++) { const [r, g, b] = px(x, y); if (r > 120 && Math.abs(r - b) < 60) delX++; }
  }
  check(!!wiDec && tabBg > 1000 && thumbPx > 800 && delX > 5 && canvasPx > 5000, `gui works bar: tabs with preview thumbnails and delete buttons above the 3D canvas (bg=${tabBg} thumb=${thumbPx} del=${delX} canvas=${canvasPx})`);
  check(resetPx > 600, `gui works bar: visible "Сбросить" button on the right side (button bg pixels=${resetPx})`);
  // opening a work at startup (--open-work): its tab is highlighted and the work is loaded into the 3D viewer
  const rsWO = runExe(exeGui, ['--works', wgui, '--open-work', 'GUI Showcase', '--shot-window', wsOpen, '--width', '640', '--height', '420']);
  const wiODec = decodePng(wsOpen);
  let openOrange = 0, openThumb = 0;
  if (wiODec && wiODec.channels >= 3) {
    const px = (x, y) => { const i = (y * wiODec.width + x) * wiODec.channels; return [wiODec.data[i], wiODec.data[i + 1], wiODec.data[i + 2]]; };
    for (let y = 0; y < 96; y++) for (let x = 0; x < wiODec.width; x++) { const [r, g, b] = px(x, y); if (r > 230 && g > 120 && g < 190 && b < 100) openOrange++; }
    for (let y = 13; y < 69; y++) for (let x = 6 + 170 + 8; x < 6 + 170 + 8 + 76; x++) { const [r, g, b] = px(x, y); if (Math.abs(r - g) + Math.abs(g - b) > 40 && r + g + b > 120) openThumb++; }
  }
  check(rsWO.status === 0 && rsWO.stderr.trim() === '' && readPng(wsOpen)?.height === 542 && openOrange > 300 && openThumb > 200 && !fs.readFileSync(wsOpen).equals(fs.readFileSync(wsAll)), `gui --open-work: the opened work tab is highlighted (accent frame ${openOrange}px) and loaded into the 3D viewer`);
  const wsBad = runExe(exeGui, ['--works', wgui, '--open-work', 'nosuch', '--shot-window', path.join(tmp, 'gui_win_bad.png'), '--width', '320', '--height', '200']);
  check(wsBad.status === 2 && /work not found/.test(wsBad.stderr), 'gui --open-work with an unknown work fails (exit 2)', wsBad.stderr.slice(0, 200));
  const wsBadSc = runExe(exeGui, ['examples/does_not_exist.json', '--works', wgui, '--shot-window', path.join(tmp, 'gui_win_bad2.png')]);
  check(wsBadSc.status === 2, 'gui --shot-window with a missing scene fails');
  // unavailable folder in settings (view-only fallback, no dialogs in automation)
  const gsetBad = path.join(tmp, 'gui_settings_bad.json');
  fs.writeFileSync(gsetBad, JSON.stringify({ version: 1, worksDir: path.join(tmp, 'no_such_drive_dir', 'Z:\\nope\\works') }, null, 2));
  const wsUnav = path.join(tmp, 'gui_win_unavail.png');
  const rsUnav = runExe(exeGui, ['--settings', gsetBad, '--shot-window', wsUnav, '--width', '480', '--height', '300']);
  check(rsUnav.status === 0 && rsUnav.stderr.trim() === '' && readPng(wsUnav)?.height === 300 + 30 + 26, 'gui --settings with an unavailable folder: view-only bar, no dialogs in automation');

  // --- GUI live MCP: works tabs driven by the AI (shared tools + sceneforge_gui_works)
  const rpcG = startRpc(exeGui, ['--mcp', '--width', '640', '--height', '420', '--root', root, '--settings', gset]);
  try {
    await rpcG.rpc('initialize', { protocolVersion: '2025-06-18', capabilities: {}, clientInfo: { name: 'test', version: '1' } });
    rpcG.notify('notifications/initialized');
    let r = await rpcG.callTool('sceneforge_gui_state', {});
    let st = JSON.parse(rpcG.textOf(r));
    check(st.worksEnabled === true && st.worksViewOnly === false && st.worksDir === wgui && st.work === null && st.canvas?.width === 640 && st.canvas?.height === 420, 'gui works: state reports the works folder from settings (canvas stays 640x420)', JSON.stringify({ dir: st.worksDir, en: st.worksEnabled, vo: st.worksViewOnly }));
    r = await rpcG.callTool('sceneforge_gui_works', { action: 'list' });
    let wl = JSON.parse(rpcG.textOf(r));
    check(!r.isError && wl.enabled === true && wl.count === 2 && wl.works.some(w => w.id === 'gui-pistol' && w.hasPreview === true && w.uri === 'sceneforge://works/gui-pistol') && wl.works.some(w => w.id === 'gui-showcase') && wl.active === null, 'gui works: list returns tabs with ids/previews/uris', rpcG.textOf(r).slice(0, 200));
    // shared tool: save_work inside the GUI process creates a work file and refreshes the live tabs
    const pistol = JSON.parse(fs.readFileSync(path.join(root, 'examples', 'pistol.json'), 'utf8'));
    r = await rpcG.callTool('sceneforge_save_work', { scene: pistol, title: 'Live Pistol', id: 'live-pistol' });
    check(!r.isError && rpcG.textOf(r).includes('id: live-pistol') && fs.existsSync(path.join(wgui, 'live-pistol.sfwork.json')), 'gui works: shared sceneforge_save_work in the GUI process writes the work file');
    r = await rpcG.callTool('sceneforge_gui_works', { action: 'list' });
    wl = JSON.parse(rpcG.textOf(r));
    check(wl.count === 3 && wl.works.some(w => w.id === 'live-pistol' && w.source === 'mcp' && w.kind === 'animation'), 'gui works: the live tabs refresh after save_work (worksChanged)');
    // open the work from the AI: loads the scene into the 3D viewer, its tab becomes active
    r = await rpcG.callTool('sceneforge_gui_works', { action: 'open', work: 'live-pistol' });
    st = JSON.parse(rpcG.textOf(r));
    check(!r.isError && st.open === true && st.work === 'live-pistol' && st.label === 'Live Pistol' && st.nodes === 77 && (st.clips || []).length === 4 && st.works?.some(w => w.id === 'live-pistol' && w.open === true), 'gui works: open loads the work into the 3D viewer and marks its tab active', rpcG.textOf(r).slice(0, 240));
    r = await rpcG.callTool('sceneforge_gui_screenshot', {});
    const gim = rpcG.imgsOf(r)[0];
    const gib = gim ? Buffer.from(gim.data, 'base64') : null;
    check(!!gib && pngInfo(gib)?.width === 640 && pngInfo(gib)?.height === 420, 'gui works: GL screenshot of an opened work stays 640x420 (works bar is outside the canvas)');
    // save the currently open GUI scene as a work (source = gui)
    r = await rpcG.callTool('sceneforge_gui_works', { action: 'save', title: 'From GUI', id: 'from-gui' });
    let sv = JSON.parse(rpcG.textOf(r));
    const fg = path.join(wgui, 'from-gui.sfwork.json');
    let fgj = null; try { fgj = JSON.parse(fs.readFileSync(fg, 'utf8')); } catch {}
    check(!r.isError && sv.saved === 'from-gui' && sv.count === 4 && !!fgj && fgj.source === 'gui' && fgj.title === 'From GUI' && fgj.kind === 'animation' && fgj.scene?.name === 'pistol' && fgj.scene?.nodes?.length === 6 && fgj.preview?.length > 100, 'gui works: save stores the open GUI scene with source=gui and a preview', rpcG.textOf(r).slice(0, 200) + ' file=' + JSON.stringify(fgj && { source: fgj.source, title: fgj.title, kind: fgj.kind, nodes: fgj.nodes, prev: (fgj.preview || '').length, sc: fgj.scene && fgj.scene.name }));
    // reload reloads the opened work from its file
    r = await rpcG.callTool('sceneforge_gui_control', { reload: true });
    st = JSON.parse(rpcG.textOf(r));
    check(st.open === true && st.work === 'from-gui' && st.label === 'From GUI' && st.nodes === 77, 'gui works: control reload reloads the opened work from its file');
    // delete a work from the AI: the file is removed and the tab disappears
    r = await rpcG.callTool('sceneforge_gui_works', { action: 'delete', work: 'gui-pistol' });
    sv = JSON.parse(rpcG.textOf(r));
    check(!r.isError && sv.deleted === 'gui-pistol' && !fs.existsSync(path.join(wgui, 'gui-pistol.sfwork.json')) && sv.count === 3 && !sv.works.some(w => w.id === 'gui-pistol'), 'gui works: delete removes the work file and its tab', rpcG.textOf(r).slice(0, 200));
    // shared delete_work of the currently open work
    r = await rpcG.callTool('sceneforge_delete_work', { work: 'from-gui' });
    check(!r.isError && !fs.existsSync(fg), 'gui works: shared sceneforge_delete_work removes the work file');
    r = await rpcG.callTool('sceneforge_gui_works', { action: 'list' });
    wl = JSON.parse(rpcG.textOf(r));
    check(wl.count === 2 && wl.works.some(w => w.id === 'live-pistol') && wl.works.some(w => w.id === 'gui-showcase') && wl.active === null, 'gui works: tabs update after shared delete_work (open work closed)', rpcG.textOf(r).slice(0, 200));
    // a work saved by an external process (CLI) appears in the live window automatically
    const extR = run(['work', 'save', 'examples/basic.json', '--works', wgui, '--title', 'External Work']);
    await new Promise(res => setTimeout(res, 1800));
    r = await rpcG.callTool('sceneforge_gui_works', { action: 'list' });
    wl = JSON.parse(rpcG.textOf(r));
    check(extR.status === 0 && wl.count === 3 && wl.works.some(w => w.id === 'external-work' && w.kind === 'scene' && w.source === 'json'), 'gui works: external saves (CLI/MCP) are picked up automatically by the open window', rpcG.textOf(r).slice(0, 200));
    r = await rpcG.callTool('sceneforge_gui_works', { action: 'refresh' });
    wl = JSON.parse(rpcG.textOf(r));
    check(!r.isError && wl.count === 3, 'gui works: refresh action re-reads the folder');
    // open by title, errors
    r = await rpcG.callTool('sceneforge_gui_works', { action: 'open', work: 'External Work' });
    st = JSON.parse(rpcG.textOf(r));
    check(!r.isError && st.work === 'external-work' && st.nodes === 3 && st.label === 'External Work', 'gui works: open by title');
    r = await rpcG.callTool('sceneforge_gui_works', { action: 'open', work: 'nope' });
    check(r.isError === true && /work not found/.test(rpcG.textOf(r)), 'gui works: open unknown -> isError');
    r = await rpcG.callTool('sceneforge_gui_works', { action: 'whatever' });
    check(r.isError === true && /unknown action/.test(rpcG.textOf(r)), 'gui works: unknown action -> isError');
    r = await rpcG.callTool('sceneforge_gui_works', { action: 'delete', work: 'nope' });
    check(r.isError === true && /work not found/.test(rpcG.textOf(r)), 'gui works: delete unknown -> isError');
    // universal MCP config in the GUI-selected works folder + reset action (same as the "Сбросить" button)
    const gCfg = path.join(wgui, 'sceneforge-mcp.json');
    r = await rpcG.callTool('sceneforge_gui_works', { action: 'list' });
    wl = JSON.parse(rpcG.textOf(r));
    check(!r.isError && wl.mcpConfig === gCfg && fs.existsSync(gCfg) && wl.enabled === true && wl.worksDir === wgui, 'gui works: list reports mcpConfig (universal sceneforge-mcp.json in the works folder)', rpcG.textOf(r).slice(0, 200));
    r = await rpcG.callTool('sceneforge_gui_state', {});
    st = JSON.parse(rpcG.textOf(r));
    check(st.mcpConfig === gCfg && st.worksDir === wgui, 'gui works: state reports mcpConfig');
    r = await rpcG.callTool('sceneforge_gui_works', { action: 'reset' });
    sv = JSON.parse(rpcG.textOf(r));
    let gsetAfter = null; try { gsetAfter = JSON.parse(fs.readFileSync(gset, 'utf8')); } catch {}
    check(!r.isError && sv.reset === true && sv.previousWorksDir === wgui && sv.worksDir === '' && sv.enabled === false && sv.viewOnly === true && sv.count === 0 && sv.mcpConfig === '' && Array.isArray(sv.removedMcpConfigs) && sv.removedMcpConfigs.includes(gCfg) && !fs.existsSync(gCfg) && gsetAfter?.worksDir === '', 'gui works: reset forgets the works folder, deletes only the generated MCP config, clears settings and returns to view-only', rpcG.textOf(r).slice(0, 300));
    check(fs.existsSync(path.join(wgui, 'live-pistol.sfwork.json')) && fs.existsSync(path.join(wgui, 'gui-showcase.sfwork.json')) && fs.existsSync(path.join(wgui, 'external-work.sfwork.json')), 'gui works: reset never deletes work files (.sfwork.json stay in the folder)');
    r = await rpcG.callTool('sceneforge_gui_state', {});
    st = JSON.parse(rpcG.textOf(r));
    check(st.open === true && st.work === null && st.worksEnabled === false && st.worksViewOnly === true && st.worksDir === '' && st.canvas?.width === 640 && st.canvas?.height === 420 + (96 - 30), 'gui works: after reset the scene stays open in view-only mode (bar shrinks 96->30, canvas grows to 640x486 in the same window)', JSON.stringify({ en: st.worksEnabled, vo: st.worksViewOnly, dir: st.worksDir, work: st.work, open: st.open, canvas: st.canvas }));
    r = await rpcG.callTool('sceneforge_list_works', {});
    check(r.isError === true && /works folder is not selected/.test(rpcG.textOf(r)), 'gui works: after reset shared list_works reports no works folder');
  } catch (e) {
    check(false, 'gui works MCP harness exception', String(e));
  }
  const wgcode = await rpcG.close();
  check(wgcode === 0 && rpcG.getStderr().trim() === '', 'gui works: exits 0 with empty stderr', rpcG.getStderr().slice(0, 200));
  // --- after reset: saving a work or starting the GUI with --works recreates the universal MCP config
  const wAfter = run(['work', 'save', 'examples/basic.json', '--works', wgui, '--title', 'After Reset']);
  const gCfg2 = path.join(wgui, 'sceneforge-mcp.json');
  check(wAfter.status === 0 && fs.existsSync(gCfg2) && JSON.parse(fs.readFileSync(gCfg2, 'utf8')).format === 'sceneforge.mcp', 'after reset: work save recreates sceneforge-mcp.json for the works folder', wAfter.stderr.slice(0, 200));
  fs.rmSync(gCfg2, { force: true });
  const rsRe = runExe(exeGui, ['--works', wgui, '--shot-window', path.join(tmp, 'gui_win_after_reset.png'), '--width', '640', '--height', '420']);
  let reCfg = null; try { reCfg = JSON.parse(fs.readFileSync(gCfg2, 'utf8')); } catch {}
  check(rsRe.status === 0 && rsRe.stderr.trim() === '' && !!reCfg && reCfg.mcpServers?.sceneforge?.args?.[3] === wgui && reCfg.mcp?.sceneforge?.command?.[0] === path.join(root, 'build', 'sceneforge-mcp.exe'), 'gui --works: selecting a folder again recreates the universal MCP config', rsRe.stderr.slice(0, 200));
  const wlRe = run(['work', 'list', '--works', wgui, '--json']);
  let wlReJ = null; try { wlReJ = JSON.parse(wlRe.stdout); } catch {}
  check(wlRe.status === 0 && wlReJ?.count === 4 && wlReJ.mcpConfig === gCfg2 && !wlReJ.works.some(w => w.id === 'from-gui' || w.id === 'gui-pistol'), 'after reset: the 3 surviving works + the new one are listed, deleted works stay deleted', wlRe.stdout.slice(0, 200));
}

// ---------------------------------------------------------------
section('Installer (sceneforge-setup.exe: everything into the chosen folder + all MCP configs)');
{
  // --- CLI basics
  const v = runExe(exeSetup, ['--version']);
  check(v.status === 0 && /SceneForge Setup 1\.1\.0/.test(v.stdout), 'setup: --version');
  const h = runExe(exeSetup, ['--help']);
  check(h.status === 0 && ['--dir', '--works', '--existing', '--silent', '--json', '--check-update', '--update', '--update-url', 'sceneforge-mcp.json', 'mcp_servers.json', 'opencode.json', 'opencode', 'Обновление', 'sceneforge-setup.exe'].every(s => h.stdout.includes(s)), 'setup: --help lists options (install, existing engine, updates) and everything that is installed');
  const u = runExe(exeSetup, ['--frobnicate']);
  check(u.status === 1 && /unknown option/.test(u.stderr), 'setup: unknown option -> exit 1');
  const noDir = runExe(exeSetup, ['--silent']);
  check(noDir.status === 1 && /--dir/.test(noDir.stderr), 'setup: --silent without --dir -> exit 1');
  check(fs.readFileSync(exeSetup).includes(Buffer.from('Microsoft.Windows.Common-Controls', 'latin1')), 'setup: exe embeds the Win32 manifest (visual styles + DPI awareness)');

  // --- fresh install into a folder chosen by the user (works folder outside the install folder)
  const inst = path.join(tmp, 'inst');
  const app = path.join(inst, 'app');
  const works = path.join(inst, 'myworks');
  const r = runExe(exeSetup, ['--dir', app, '--works', works, '--silent', '--json']);
  let rep = null; try { rep = JSON.parse(r.stdout); } catch {}
  check(r.status === 0 && r.stderr.trim() === '' && rep?.ok === true && rep.error === '' && rep.target === app && rep.worksDir === works && rep.settingsPreserved === false && rep.files.length === 15 && rep.mcpConfigs.length === 4, 'setup: silent install writes a JSON report (target, worksDir, 15 files, 4 MCP configs)', r.stderr.slice(0, 200) + ' ' + r.stdout.slice(0, 200));
  const exes = ['sceneforge.exe', 'sceneforge-mcp.exe', 'sceneforge-gui.exe', 'sceneforge-connect.exe', 'mcp-client.exe'];
  check(exes.every(n => fs.existsSync(path.join(app, n)) && fs.statSync(path.join(app, n)).size === fs.statSync(path.join(root, 'build', n)).size), 'setup: all five programs are embedded in the installer and extracted with exact sizes');
  const exFiles = ['basic.json', 'animation.json', 'mcp_servers.json', 'pistol.json', 'product.json', 'robot.json', 'showcase.json'];
  check(exFiles.every(n => fs.existsSync(path.join(app, 'examples', n)) && fs.readFileSync(path.join(app, 'examples', n)).equals(fs.readFileSync(path.join(root, 'examples', n)))) && fs.readFileSync(path.join(app, 'schema', 'scene.schema.json')).equals(fs.readFileSync(path.join(root, 'schema', 'scene.schema.json'))) && fs.readFileSync(path.join(app, 'README.md')).equals(fs.readFileSync(path.join(root, 'README.md'))) && fs.readFileSync(path.join(app, 'AGENTS.md')).equals(fs.readFileSync(path.join(root, 'AGENTS.md'))), 'setup: examples, schema, README.md and AGENTS.md are installed byte-for-byte');
  const settings = JSON.parse(fs.readFileSync(path.join(app, 'sceneforge-gui.settings.json'), 'utf8'));
  check(settings.version === 1 && settings.worksDir === works, 'setup: sceneforge-gui.settings.json remembers the chosen works folder');
  const mcpExe = path.join(app, 'sceneforge-mcp.exe');
  const uc = JSON.parse(fs.readFileSync(path.join(works, 'sceneforge-mcp.json'), 'utf8'));
  const ucRoot = JSON.parse(fs.readFileSync(path.join(app, 'sceneforge-mcp.json'), 'utf8'));
  check(uc.format === 'sceneforge.mcp' && uc.root === app && uc.worksDir === works && uc.mcpServers?.sceneforge?.command === mcpExe && JSON.stringify(uc.mcpServers.sceneforge.args) === JSON.stringify(['--root', app, '--works', works]) && uc.mcpServers.sceneforge.cwd === app && uc.mcpServers.sceneforge.timeout === 120 && uc.mcp?.sceneforge?.type === 'local' && JSON.stringify(uc.mcp.sceneforge.command) === JSON.stringify([mcpExe, '--root', app, '--works', works]) && uc.mcp.sceneforge.enabled === true, 'setup: universal sceneforge-mcp.json in the works folder points to the installed exe/root/works');
  check(JSON.stringify(ucRoot) === JSON.stringify(uc) && rep.mcpConfig === path.join(works, 'sceneforge-mcp.json') && rep.targetMcpConfig === path.join(app, 'sceneforge-mcp.json'), 'setup: identical universal config in the install folder too');
  const msCfg = JSON.parse(fs.readFileSync(path.join(app, 'mcp_servers.json'), 'utf8'));
  const ocCfg = JSON.parse(fs.readFileSync(path.join(app, 'opencode.json'), 'utf8'));
  check(msCfg.mcpServers?.sceneforge?.command === mcpExe && JSON.stringify(msCfg.mcpServers.sceneforge.args) === JSON.stringify(['--root', app, '--works', works]) && ocCfg.mcp?.sceneforge?.type === 'local' && ocCfg.mcp.sceneforge.command[0] === mcpExe && ocCfg.mcp.sceneforge.command.includes(works) && ocCfg.mcp.sceneforge.enabled === true && rep.mcpServersConfig === path.join(app, 'mcp_servers.json') && rep.opencodeConfig === path.join(app, 'opencode.json'), 'setup: mcp_servers.json (mcp-client/Claude/Cursor) and opencode.json (OpenCode) are generated');

  // --- installed programs really work together (no project files involved: cwd = install folder, env cleared)
  const cleanEnv = { ...process.env }; delete cleanEnv.SCENEFORGE_SETTINGS; delete cleanEnv.SCENEFORGE_WORKS;
  const appRun = (bin, args, o = {}) => runExe(path.join(app, bin), args, { cwd: app, env: cleanEnv, ...o });
  const c1 = appRun('mcp-client.exe', ['--config', path.join(works, 'sceneforge-mcp.json'), '--check']);
  const c2 = appRun('mcp-client.exe', ['--config', path.join(works, 'sceneforge-mcp.json'), '--tools', 'sceneforge']);
  const c2lines = c2.stdout.replace(/\r/g, '').split('\n').filter(Boolean);
  check(c1.status === 0 && /^OK: 1 server\(s\)/.test(c1.stdout) && c1.stderr === '' && c2.status === 0 && c2lines.length === 13 && c2.stderr === '', 'setup: mcp-client --check/--tools with the installed universal config launches the installed MCP server (13 tools)', c1.stderr + c2.stderr);
  const basicScene = JSON.parse(fs.readFileSync(path.join(app, 'examples', 'basic.json'), 'utf8'));
  const c3 = runExe(path.join(app, 'mcp-client.exe'), ['--call', 'sceneforge', 'sceneforge_validate', '--args', JSON.stringify({ scene: basicScene })], { cwd: app, env: cleanEnv });
  const c3b = runExe(path.join(app, 'mcp-client.exe'), ['--call', 'sceneforge', 'sceneforge_list_works', '--args', '{}'], { cwd: app, env: cleanEnv });
  let c3bj = null; try { c3bj = JSON.parse(c3b.stdout); } catch {}
  check(c3.status === 0 && /OK: valid scene/.test(c3.stdout) && c3.stderr === '' && c3b.status === 0 && c3bj?.worksDir === works && c3bj?.mcpConfig === path.join(works, 'sceneforge-mcp.json'), 'setup: installed mcp-client default config (mcp_servers.json) launches the installed MCP server with --root/--works and validates a scene', c3.stderr.slice(0, 200) + c3.stdout.slice(0, 200) + ' ' + c3b.stderr.slice(0, 200));
  const wlI = appRun('sceneforge.exe', ['work', 'list', '--json']);
  let wlIJ = null; try { wlIJ = JSON.parse(wlI.stdout); } catch {}
  check(wlI.status === 0 && wlIJ?.worksDir === works && wlIJ.mcpConfig === path.join(works, 'sceneforge-mcp.json') && wlIJ.count === 0, 'setup: installed CLI picks up the installed settings (works folder + universal MCP config)', wlI.stderr + wlI.stdout.slice(0, 200));
  const wsave = appRun('sceneforge.exe', ['work', 'save', 'examples/basic.json', '--title', 'Installed Work']);
  const wf = path.join(works, 'installed-work.sfwork.json');
  check(wsave.status === 0 && fs.existsSync(wf) && JSON.parse(fs.readFileSync(wf, 'utf8')).title === 'Installed Work', 'setup: installed CLI saves a work into the chosen works folder', wsave.stderr);
  const si = path.join(tmp, 'inst_shot.png');
  const gi = appRun('sceneforge-gui.exe', ['--shot-window', si, '--width', '480', '--height', '300']);
  const ginfo = readPng(si);
  check(gi.status === 0 && gi.stderr.trim() === '' && ginfo?.width === 480 && ginfo?.height === 300 + 96 + 26, 'setup: installed GUI starts with the installed settings and shows the works tab bar', gi.stderr.slice(0, 200) + ' ' + JSON.stringify(ginfo));

  // --- reinstall: restores missing programs, keeps works, foreign files and the previous works folder
  fs.rmSync(path.join(app, 'sceneforge-connect.exe'));
  fs.writeFileSync(path.join(app, 'my_notes.txt'), 'не трогать');
  const r2 = runExe(exeSetup, ['--dir', app, '--silent', '--json']);
  let rep2 = null; try { rep2 = JSON.parse(r2.stdout); } catch {}
  const settings2 = JSON.parse(fs.readFileSync(path.join(app, 'sceneforge-gui.settings.json'), 'utf8'));
  check(r2.status === 0 && rep2?.ok === true && rep2.settingsPreserved === true && rep2.worksDir === works && rep2.target === app && settings2.worksDir === works && fs.existsSync(path.join(app, 'sceneforge-connect.exe')) && fs.existsSync(wf) && fs.readFileSync(path.join(app, 'my_notes.txt'), 'utf8') === 'не трогать' && rep2.skipped.length === 0 && rep2.mcpServersConfig === path.join(app, 'mcp_servers.json') && rep2.opencodeConfig === path.join(app, 'opencode.json'), 'setup: reinstall restores missing programs, preserves the works folder from settings, works and foreign files, refreshes its own configs', r2.stderr.slice(0, 200) + ' ' + r2.stdout.slice(0, 300));

  // --- fresh install without --works: works folder defaults to <install folder>\works
  const app2 = path.join(inst, 'app2');
  const r3 = runExe(exeSetup, ['--dir', app2, '--silent', '--json']);
  let rep3 = null; try { rep3 = JSON.parse(r3.stdout); } catch {}
  check(r3.status === 0 && rep3?.ok === true && rep3.worksDir === path.join(app2, 'works') && fs.existsSync(path.join(app2, 'works', 'sceneforge-mcp.json')) && JSON.parse(fs.readFileSync(path.join(app2, 'sceneforge-gui.settings.json'), 'utf8')).worksDir === path.join(app2, 'works'), 'setup: without --works the works folder is <install folder>\\works', r3.stderr + r3.stdout.slice(0, 200));

  // --- foreign files with config names are never overwritten or deleted
  const app3 = path.join(inst, 'app3');
  const works3 = path.join(inst, 'works3');
  fs.mkdirSync(app3, { recursive: true });
  fs.mkdirSync(works3, { recursive: true });
  const foreignMs = '{"mcpServers":{"mine":{"url":"http://127.0.0.1:9/mcp"}}}';
  const foreignOc = '{"mcp":{"mine":{"type":"remote","url":"http://127.0.0.1:9/mcp"}}}';
  const foreignRootUni = '{"mcpServers":{"keep":{"command":"x"}}}';
  const foreignWorksUni = '{"note":"чужой файл"}';
  fs.writeFileSync(path.join(app3, 'mcp_servers.json'), foreignMs);
  fs.writeFileSync(path.join(app3, 'opencode.json'), foreignOc);
  fs.writeFileSync(path.join(app3, 'sceneforge-mcp.json'), foreignRootUni);
  fs.writeFileSync(path.join(works3, 'sceneforge-mcp.json'), foreignWorksUni);
  const r4 = runExe(exeSetup, ['--dir', app3, '--works', works3, '--silent', '--json']);
  let rep4 = null; try { rep4 = JSON.parse(r4.stdout); } catch {}
  check(r4.status === 0 && rep4?.ok === true && fs.readFileSync(path.join(app3, 'mcp_servers.json'), 'utf8') === foreignMs && fs.readFileSync(path.join(app3, 'opencode.json'), 'utf8') === foreignOc && fs.readFileSync(path.join(app3, 'sceneforge-mcp.json'), 'utf8') === foreignRootUni && fs.readFileSync(path.join(works3, 'sceneforge-mcp.json'), 'utf8') === foreignWorksUni && rep4.mcpServersConfig === '' && rep4.opencodeConfig === '' && rep4.skipped.includes('mcp_servers.json') && rep4.skipped.includes('opencode.json') && rep4.targetMcpConfig === path.join(app3, 'sceneforge-mcp-1.json') && rep4.mcpConfig === path.join(works3, 'sceneforge-mcp-1.json') && fs.existsSync(rep4.mcpConfig) && fs.existsSync(rep4.targetMcpConfig), 'setup: foreign mcp_servers.json / opencode.json / sceneforge-mcp.json are never overwritten (universal config goes to sceneforge-mcp-1.json)', JSON.stringify(rep4 && { skipped: rep4.skipped, mc: rep4.mcpConfig, tc: rep4.targetMcpConfig }));
  const c4 = runExe(exeMcpClient, ['--config', rep4.mcpConfig, '--check'], { cwd: app3, env: cleanEnv });
  check(c4.status === 0 && /^OK: 1 server\(s\)/.test(c4.stdout), 'setup: the fallback sceneforge-mcp-1.json is a valid MCP config for the installed exe', c4.stderr);

  // --- error path: install folder points to a file
  const badTarget = path.join(tmp, 'inst_file_target.txt');
  fs.writeFileSync(badTarget, 'x');
  const r5 = runExe(exeSetup, ['--dir', badTarget, '--silent', '--json']);
  let rep5 = null; try { rep5 = JSON.parse(r5.stdout); } catch {}
  check(r5.status === 1 && rep5?.ok === false && rep5.error.length > 0 && fs.readFileSync(badTarget, 'utf8') === 'x', 'setup: target pointing to a file fails cleanly (exit 1, ok:false, file untouched)');

  // --- existing engine mode: --existing requires SceneForge files, then refreshes them keeping works/foreign files
  const noEngine = path.join(inst, 'empty_target');
  fs.mkdirSync(noEngine, { recursive: true });
  const exBad = runExe(exeSetup, ['--existing', noEngine, '--silent', '--json']);
  let exBadJ = null; try { exBadJ = JSON.parse(exBad.stdout); } catch {}
  check(exBad.status === 1 && exBadJ?.ok === false && exBadJ.mode === 'existing' && /не найдены файлы SceneForge/.test(exBadJ.error) && fs.readdirSync(noEngine).length === 0, 'setup --existing: folder without SceneForge files fails cleanly (nothing written)', exBad.stderr.slice(0, 200) + ' ' + exBad.stdout.slice(0, 200));
  fs.rmSync(path.join(app, 'sceneforge-connect.exe'));
  const exRun = runExe(exeSetup, ['--existing', app, '--silent', '--json']);
  let exRep = null; try { exRep = JSON.parse(exRun.stdout); } catch {}
  const setupCopyApp = path.join(app, 'sceneforge-setup.exe');
  check(exRun.status === 0 && exRun.stderr === '' && exRep?.ok === true && exRep.mode === 'existing' && exRep.engineFiles.includes('sceneforge.exe') && exRep.engineFiles.includes('sceneforge-mcp.exe') && exRep.settingsPreserved === true && exRep.worksDir === works && fs.existsSync(path.join(app, 'sceneforge-connect.exe')) && fs.existsSync(wf) && fs.readFileSync(path.join(app, 'my_notes.txt'), 'utf8') === 'не трогать' && exRep.setupCopy === setupCopyApp && fs.existsSync(setupCopyApp) && fs.statSync(setupCopyApp).size === fs.statSync(exeSetup).size, 'setup --existing: refreshes an existing engine folder (restores missing exe, keeps works/notes/works folder) and copies sceneforge-setup.exe there', exRun.stderr.slice(0, 200) + ' ' + exRun.stdout.slice(0, 300));

  // --- GitHub-style updates: --check-update / --update against a local HTTP release server
  const setupBytes = fs.readFileSync(exeSetup);
  const setupSha = crypto.createHash('sha256').update(setupBytes).digest('hex');
  const updateSrv = http.createServer((req, res) => {
    const base = `http://127.0.0.1:${updateSrv.address().port}`;
    const sendJson = (code, obj) => { res.writeHead(code, { 'Content-Type': 'application/json' }); res.end(JSON.stringify(obj)); };
    if (req.url === '/latest.json') {
      sendJson(200, { tag_name: 'v9.9.0', name: 'SceneForge 9.9.0', body: 'Тестовое обновление', html_url: 'https://example.invalid/release', assets: [{ name: 'sceneforge-setup.exe', browser_download_url: `${base}/asset/setup.exe`, size: setupBytes.length, digest: 'sha256:' + setupSha }] });
    } else if (req.url === '/latest-same.json') {
      sendJson(200, { tag_name: 'v1.1.0', name: 'Current', assets: [{ name: 'sceneforge-setup.exe', browser_download_url: `${base}/asset/setup.exe`, size: setupBytes.length, digest: 'sha256:' + setupSha }] });
    } else if (req.url === '/latest-nodigest.json') {
      sendJson(200, { tag_name: 'v9.9.1', assets: [{ name: 'sceneforge-setup.exe', browser_download_url: `${base}/redirect/setup.exe`, size: setupBytes.length }] });
    } else if (req.url === '/latest-baddigest.json') {
      sendJson(200, { tag_name: 'v9.9.2', assets: [{ name: 'sceneforge-setup.exe', browser_download_url: `${base}/asset/setup.exe`, size: setupBytes.length, digest: 'sha256:' + '0'.repeat(64) }] });
    } else if (req.url === '/latest-noasset.json') {
      sendJson(200, { tag_name: 'v9.9.3', assets: [] });
    } else if (req.url === '/redirect/setup.exe') {
      res.writeHead(302, { Location: `${base}/asset/setup.exe` }); res.end();
    } else if (req.url === '/asset/setup.exe') {
      res.writeHead(200, { 'Content-Type': 'application/octet-stream', 'Content-Length': setupBytes.length }); res.end(setupBytes);
    } else {
      sendJson(404, { message: 'Not Found' });
    }
  });
  await new Promise((resolve) => updateSrv.listen(0, '127.0.0.1', resolve));
  const updBase = `http://127.0.0.1:${updateSrv.address().port}`;
  try {
    const cu = await runExeAsync(exeSetup, ['--check-update', '--json', '--update-url', updBase + '/latest.json']);
    let cuJ = null; try { cuJ = JSON.parse(cu.stdout); } catch {}
    check(cu.status === 0 && cu.stderr === '' && cuJ?.ok === true && cuJ.currentVersion === '1.1.0' && cuJ.latestVersion === '9.9.0' && cuJ.updateAvailable === true && cuJ.asset?.name === 'sceneforge-setup.exe' && cuJ.asset?.url === updBase + '/asset/setup.exe' && cuJ.asset?.size === setupBytes.length && cuJ.asset?.digest === 'sha256:' + setupSha && cuJ.notes === 'Тестовое обновление', 'setup --check-update: reports a newer GitHub release (version, asset url/size/digest)', cu.stderr + cu.stdout.slice(0, 300));
    const cuText = await runExeAsync(exeSetup, ['--check-update', '--update-url', updBase + '/latest.json']);
    check(cuText.status === 0 && cuText.stdout.includes('Текущая версия: 1.1.0') && cuText.stdout.includes('Доступно обновление: 9.9.0 (sceneforge-setup.exe, ' + setupBytes.length + ' байт)'), 'setup --check-update: human-readable output', cuText.stdout.slice(0, 300));
    const cuSame = await runExeAsync(exeSetup, ['--check-update', '--json', '--update-url', updBase + '/latest-same.json']);
    let cuSameJ = null; try { cuSameJ = JSON.parse(cuSame.stdout); } catch {}
    check(cuSame.status === 0 && cuSameJ?.ok === true && cuSameJ.updateAvailable === false && cuSameJ.latestVersion === '1.1.0', 'setup --check-update: same version -> updateAvailable=false');
    const cuSameT = await runExeAsync(exeSetup, ['--check-update', '--update-url', updBase + '/latest-same.json']);
    check(cuSameT.status === 0 && cuSameT.stdout.includes('Обновлений нет: установлена последняя версия 1.1.0.'), 'setup --check-update: human output when up to date', cuSameT.stdout.slice(0, 200));
    const cu404 = await runExeAsync(exeSetup, ['--check-update', '--json', '--update-url', updBase + '/missing.json']);
    let cu404J = null; try { cu404J = JSON.parse(cu404.stdout); } catch {}
    check(cu404.status === 1 && cu404J?.ok === false && /HTTP 404/.test(cu404J.error), 'setup --check-update: HTTP 404 -> exit 1 with error in JSON', cu404.stderr + cu404.stdout.slice(0, 200));

    // --update into a fresh target: downloads the setup, verifies SHA-256, runs it silently
    const updTarget = path.join(inst, 'upd_target');
    const updRes = await runExeAsync(exeSetup, ['--update', '--dir', updTarget, '--json', '--update-url', updBase + '/latest.json']);
    let updJ = null; try { updJ = JSON.parse(updRes.stdout); } catch {}
    check(updRes.status === 0 && updRes.stderr === '' && updJ?.ok === true && updJ.updated === true && updJ.updateAvailable === true && updJ.currentVersion === '1.1.0' && updJ.latestVersion === '9.9.0' && updJ.downloadedBytes === setupBytes.length && updJ.install?.ok === true && updJ.install?.files?.length === 15 && fs.existsSync(path.join(updTarget, 'sceneforge.exe')) && fs.existsSync(path.join(updTarget, 'sceneforge-setup.exe')) && fs.readFileSync(path.join(updTarget, 'sceneforge-setup.exe')).equals(setupBytes) && fs.existsSync(path.join(updTarget, 'works', 'sceneforge-mcp.json')), 'setup --update: downloads the new setup, verifies SHA-256, installs it into the target and updates the setup copy', updRes.stderr.slice(0, 200) + ' ' + updRes.stdout.slice(0, 400));

    // --update with no newer release: ok, updated=false, nothing downloaded
    const updNone = await runExeAsync(exeSetup, ['--update', '--dir', updTarget, '--json', '--update-url', updBase + '/latest-same.json']);
    let updNoneJ = null; try { updNoneJ = JSON.parse(updNone.stdout); } catch {}
    check(updNone.status === 0 && updNoneJ?.ok === true && updNoneJ.updated === false && updNoneJ.updateAvailable === false && updNoneJ.downloadedBytes === 0, 'setup --update: no newer release -> ok=true, updated=false');

    // digest mismatch -> download rejected, target untouched
    const badTarget2 = path.join(inst, 'upd_bad');
    const updBad = await runExeAsync(exeSetup, ['--update', '--dir', badTarget2, '--json', '--update-url', updBase + '/latest-baddigest.json']);
    let updBadJ = null; try { updBadJ = JSON.parse(updBad.stdout); } catch {}
    check(updBad.status === 1 && updBadJ?.ok === false && updBadJ.updated === false && /контрольная сумма/.test(updBadJ.error) && !fs.existsSync(badTarget2), 'setup --update: SHA-256 mismatch aborts before installing', updBad.stderr.slice(0, 200) + ' ' + updBad.stdout.slice(0, 300));

    // no asset -> clear error; redirect asset URL -> followed
    const updNoAsset = await runExeAsync(exeSetup, ['--update', '--dir', path.join(inst, 'upd_noasset'), '--json', '--update-url', updBase + '/latest-noasset.json']);
    let updNoAssetJ = null; try { updNoAssetJ = JSON.parse(updNoAsset.stdout); } catch {}
    check(updNoAsset.status === 1 && updNoAssetJ?.ok === false && /нет файла sceneforge-setup\.exe/.test(updNoAssetJ.error), 'setup --update: release without the setup asset -> clear error', updNoAsset.stderr.slice(0, 200) + ' ' + updNoAsset.stdout.slice(0, 200));
    const redirTarget = path.join(inst, 'upd_redir');
    const updRedir = await runExeAsync(exeSetup, ['--update', '--dir', redirTarget, '--json', '--update-url', updBase + '/latest-nodigest.json']);
    let updRedirJ = null; try { updRedirJ = JSON.parse(updRedir.stdout); } catch {}
    check(updRedir.status === 0 && updRedirJ?.ok === true && updRedirJ.updated === true && updRedirJ.latestVersion === '9.9.1' && fs.existsSync(path.join(redirTarget, 'sceneforge.exe')), 'setup --update: follows an HTTP redirect for the asset and works without a digest', updRedir.stderr.slice(0, 200) + ' ' + updRedir.stdout.slice(0, 300));

    // self-update: the setup lives INSIDE the target folder and is running from there (rename-self path)
    const selfDir = path.join(inst, 'selfupdate');
    const selfSetup = path.join(selfDir, 'sceneforge-setup.exe');
    const selfInit = await runExeAsync(exeSetup, ['--dir', selfDir, '--silent', '--json']);   // installs the engine + copies the setup into selfDir
    check(selfInit.status === 0 && fs.existsSync(selfSetup) && fs.existsSync(path.join(selfDir, 'sceneforge.exe')), 'setup self-update: initial install puts sceneforge-setup.exe into the target folder', selfInit.stderr.slice(0, 200) + selfInit.stdout.slice(0, 300));
    const selfRes = await runExeAsync(selfSetup, ['--update', '--existing', selfDir, '--json', '--update-url', updBase + '/latest.json']);
    let selfJ = null; try { selfJ = JSON.parse(selfRes.stdout); } catch {}
    check(selfRes.status === 0 && selfJ?.ok === true && selfJ.updated === true && fs.existsSync(path.join(selfDir, 'sceneforge.exe')) && fs.existsSync(selfSetup) && fs.readFileSync(selfSetup).equals(setupBytes), 'setup --update: running setup from inside the target folder updates the folder AND replaces its own exe (rename-self)', selfRes.stderr.slice(0, 200) + ' ' + selfRes.stdout.slice(0, 400));
    const selfVer = runExe(selfSetup, ['--version']);
    check(selfVer.status === 0 && /SceneForge Setup 1\.1\.0/.test(selfVer.stdout) && !fs.existsSync(selfSetup + '.old'), 'setup self-update: next launch cleans up sceneforge-setup.exe.old and the replaced setup still runs', selfVer.stderr);
  } finally {
    try { if (updateSrv.closeAllConnections) updateSrv.closeAllConnections(); } catch {}
    await new Promise((resolve) => updateSrv.close(() => resolve()));
  }
}

// ---------------------------------------------------------------
section('Remote MCP connector (sceneforge-connect.exe)');
{
  // --- CLI-level checks (no server needed)
  const v = runExe(exeConnect, ['--version']);
  check(v.status === 0 && /SceneForge Connect 1\.1\.0/.test(v.stdout), 'connect: --version');
  const h = runExe(exeConnect, ['--help']);
  check(h.status === 0 && h.stdout.includes('--console') && h.stdout.includes('--no-tunnel') && h.stdout.includes('--qr') && h.stdout.includes('--token') && h.stdout.includes('--tunnel'), 'connect: --help lists options');
  const bad = runExe(exeConnect, ['--nope']);
  check(bad.status === 1 && /unknown option/.test(bad.stderr), 'connect: unknown option -> exit 1');
  const badTok = runExe(exeConnect, ['--token', 'ab', '--console', '--no-tunnel']);
  check(badTok.status === 1 && /invalid --token/.test(badTok.stderr), 'connect: rejects too-short --token');
  const badTok2 = runExe(exeConnect, ['--token', 'bad token!', '--console', '--no-tunnel']);
  check(badTok2.status === 1 && /invalid --token/.test(badTok2.stderr), 'connect: rejects --token with invalid characters');
  const badTun = runExe(exeConnect, ['--tunnel', 'nope', '--console']);
  check(badTun.status === 1 && /invalid --tunnel/.test(badTun.stderr), 'connect: rejects unknown --tunnel');
  const badPort = runExe(exeConnect, ['--port', 'abc', '--console']);
  check(badPort.status === 1 && /invalid --port/.test(badPort.stderr), 'connect: rejects invalid --port');
  const manifest = fs.readFileSync(exeConnect);
  check(manifest.includes(Buffer.from('Microsoft.Windows.Common-Controls', 'latin1')), 'connect: exe embeds the Win32 manifest (visual styles + DPI awareness)');

  // --- --qr <text>
  const qr = runExe(exeConnect, ['--qr', 'https://example.com/abc']);
  const qrLines = qr.stdout.replace(/\r/g, '').split('\n');
  while (qrLines.length && qrLines[qrLines.length - 1] === '') qrLines.pop();
  check(qr.status === 0 && qrLines.length >= 29 && qrLines.every(l => /^[# ]+$/.test(l)) && new Set(qrLines.map(l => l.length)).size === 1 && qr.stdout.includes('##'), 'connect --qr: prints a square ASCII QR matrix', `status=${qr.status} lines=${qrLines.length}`);
  const qr213 = runExe(exeConnect, ['--qr', 'x'.repeat(213)]);
  const qr213Lines = qr213.stdout.replace(/\r/g, '').split('\n').filter(l => l.length);
  check(qr213.status === 0 && qr213Lines.length === 57 + 8, 'connect --qr: 213 bytes fits version 10 (57+8 modules)', `lines=${qr213Lines.length}`);
  const qrLong = runExe(exeConnect, ['--qr', 'x'.repeat(214)]);
  check(qrLong.status === 1 && /too long/.test(qrLong.stderr), 'connect --qr: >213 bytes rejected with exit 1');

  // --- immediate EOF with --no-tunnel
  const eof = runExe(exeConnect, ['--console', '--no-tunnel', '--port', '0'], { input: '' });
  check(eof.status === 0 && /^READY$/m.test(eof.stdout) && /^TUNNEL=none$/m.test(eof.stdout) && /^MCP_URL=http:\/\/127\.0\.0\.1:\d+\/[0-9a-f]{32}\/mcp$/m.test(eof.stdout), 'connect: --console --no-tunnel prints READY and exits 0 on stdin EOF', `status=${eof.status} out=${JSON.stringify(eof.stdout.slice(0, 200))}`);

  // --- spawn helper for console mode
  function startConnect(args, timeoutMs = 90000) {
    return new Promise((resolve, reject) => {
      const p = spawn(exeConnect, ['--console', ...args], { cwd: root, stdio: ['pipe', 'pipe', 'pipe'] });
      let out = '', err = '', settled = false;
      const timer = setTimeout(() => { if (!settled) { settled = true; try { p.kill(); } catch {} reject(new Error('connect: timeout waiting READY\n' + out + '\n' + err)); } }, timeoutMs);
      p.stdout.on('data', (d) => {
        out += d.toString('utf8');
        if (!settled && /^READY$/m.test(out)) {
          settled = true; clearTimeout(timer);
          const kv = {};
          for (const line of out.split(/\r?\n/)) { const m = line.match(/^([A-Z_]+)=(.*)$/); if (m) kv[m[1]] = m[2]; }
          resolve({ p, kv, getOut: () => out, getErr: () => err });
        }
      });
      p.stderr.on('data', (d) => { err += d.toString('utf8'); });
      p.on('exit', (code) => { if (!settled) { settled = true; clearTimeout(timer); reject(new Error(`connect exited ${code} before READY\nOUT:\n${out}\nERR:\n${err}`)); } });
    });
  }
  function stopConnect(s) {
    return new Promise((resolve) => {
      let done = false;
      const finish = (code) => { if (!done) { done = true; resolve(code); } };
      s.p.on('exit', finish);
      try { s.p.stdin.end(); } catch {}
      setTimeout(() => { if (!done) { try { s.p.kill(); } catch {} finish(-999); } }, 10000);
    });
  }
  async function http(url, opts = {}) {
    const r = await fetch(url, { signal: AbortSignal.timeout(90000), ...opts });
    const text = await r.text();
    return { status: r.status, headers: r.headers, text };
  }
  const post = (url, body, headers = {}) => http(url, {
    method: 'POST',
    headers: { 'content-type': 'application/json', ...headers },
    body: typeof body === 'string' ? body : JSON.stringify(body),
  });

  const srv = await startConnect(['--no-tunnel', '--port', '0']);
  try {
    const kv = srv.kv;
    const m = kv.MCP_URL.match(/^http:\/\/127\.0\.0\.1:(\d+)\/([A-Za-z0-9_-]+)\/mcp$/);
    const token = m ? m[2] : '';
    const base = `http://127.0.0.1:${kv.PORT}`;
    check(!!m && kv.MCP_URL === kv.LOCAL_MCP_URL && kv.HELPER_URL === kv.LOCAL_HELPER_URL && kv.HELPER_URL === `${base}/${token}/` && kv.TUNNEL === 'none' && kv.PORT === m[1], 'connect: --no-tunnel prints PORT, LOCAL/MCP/HELPER URLs, TUNNEL=none, READY');
    check(/^[0-9a-f]{32}$/.test(token), 'connect: auto-generated token is 128-bit lowercase hex (32 chars)', token);
    check(kv.ROOT === root, 'connect: default --root resolves to the project root', kv.ROOT);

    // Busy port -> next free port, custom --token honored
    const srv2 = await startConnect(['--no-tunnel', '--port', kv.PORT, '--token', 'fixed-token-123']);
    check(srv2.kv.PORT !== kv.PORT && Number(srv2.kv.PORT) === Number(kv.PORT) + 1 && srv2.kv.MCP_URL === `http://127.0.0.1:${srv2.kv.PORT}/fixed-token-123/mcp`, 'connect: busy --port moves to the next free port and keeps custom --token', `${srv2.kv.PORT} vs ${kv.PORT}`);
    const code2 = await stopConnect(srv2);
    check(code2 === 0, 'connect: second instance exits 0 on stdin EOF', String(code2));

    // --- plain HTTP endpoints
    const hz = await http(base + '/healthz');
    check(hz.status === 200 && hz.text === 'ok\n', 'http: GET /healthz -> 200 ok');
    const ph = await http(base + '/healthz', { method: 'POST' });
    check(ph.status === 405, 'http: POST /healthz -> 405');
    const landing = await http(base + '/');
    check(landing.status === 200 && /text\/html/.test(landing.headers.get('content-type') || '') && !landing.text.includes(token) && landing.text.includes('SceneForge'), 'http: GET / landing page works and does not leak the token');
    check((landing.headers.get('content-security-policy') || '').includes("default-src 'none'"), 'http: landing page sends a restrictive CSP');
    const helper = await http(kv.HELPER_URL);
    check(helper.status === 200 && helper.text.includes(kv.MCP_URL) && helper.text.includes('Скопировать URL') && helper.text.includes('No sign-in') && helper.text.includes('Настройки'), 'http: helper page has the MCP URL, copy button and Claude instructions (UTF-8)');
    check((helper.headers.get('content-security-policy') || '').includes("script-src 'unsafe-inline'") && helper.text.includes('name="referrer" content="no-referrer"'), 'http: helper page has CSP + no-referrer and no external resources');
    const helperBare = await http(`${base}/${token}`);
    check(helperBare.status === 200 && helperBare.text.includes(kv.MCP_URL), 'http: helper page also available without trailing slash');
    const wrong = await post(`${base}/00000000000000000000000000000000/mcp`, { jsonrpc: '2.0', id: 1, method: 'ping' });
    check(wrong.status === 404, 'http: wrong token on MCP path -> 404');
    const wrongHelper = await http(`${base}/wrongtoken12345/`);
    check(wrongHelper.status === 404, 'http: wrong token on helper path -> 404');
    const nf = await http(base + '/nope');
    check(nf.status === 404 && /not found/.test(nf.text), 'http: unknown path -> 404 JSON');

    // --- Streamable HTTP MCP
    const mcpUrl = kv.MCP_URL;
    const initBody = { jsonrpc: '2.0', id: 1, method: 'initialize', params: { protocolVersion: '2025-06-18', capabilities: {}, clientInfo: { name: 'run_tests', version: '1.0' } } };
    const init = await post(mcpUrl, initBody, { accept: 'application/json, text/event-stream' });
    let ij = null; try { ij = JSON.parse(init.text); } catch {}
    check(init.status === 200 && /application\/json/.test(init.headers.get('content-type') || '') && ij?.result?.serverInfo?.name === 'sceneforge' && ij?.result?.protocolVersion === '2025-06-18' && (ij?.result?.instructions || '').includes('sceneforge'), 'http mcp: initialize -> JSON with serverInfo, protocolVersion, instructions');
    const notif = await post(mcpUrl, { jsonrpc: '2.0', method: 'notifications/initialized' });
    check(notif.status === 202 && notif.text === '', 'http mcp: notification -> 202 with empty body');
    const tl = await post(mcpUrl, { jsonrpc: '2.0', id: 2, method: 'tools/list' });
    const tj = JSON.parse(tl.text);
    const tools = tj.result?.tools || [];
    const tmap = Object.fromEntries(tools.map(t => [t.name, t]));
    const annOk = tools.length === 13 && tools.every(t => t.annotations && typeof t.annotations.readOnlyHint === 'boolean' && typeof t.annotations.destructiveHint === 'boolean' && t.annotations.openWorldHint === false);
    check(annOk && tmap.sceneforge_validate?.annotations.readOnlyHint === true && tmap.sceneforge_render?.annotations.readOnlyHint === false && tmap.sceneforge_render?.annotations.destructiveHint === false && tmap.sceneforge_save_work?.annotations.readOnlyHint === false && tmap.sceneforge_save_work?.annotations.destructiveHint === false && tmap.sceneforge_delete_work?.annotations.readOnlyHint === false && tmap.sceneforge_delete_work?.annotations.destructiveHint === true && tmap.sceneforge_list_works?.annotations.readOnlyHint === true && tmap.sceneforge_view_work?.annotations.readOnlyHint === true && tmap.sceneforge_view_work?.annotations.destructiveHint === false, 'http mcp: tools/list -> 13 tools with annotations (readOnlyHint / destructiveHint / openWorldHint)');
    const getMcp = await http(mcpUrl);
    check(getMcp.status === 405 && /POST/.test(getMcp.headers.get('allow') || ''), 'http mcp: GET -> 405 with Allow header');
    const delMcp = await http(mcpUrl, { method: 'DELETE' });
    let dj = null; try { dj = JSON.parse(delMcp.text); } catch {}
    check(delMcp.status === 200 && dj?.ok === true, 'http mcp: DELETE -> 200 {"ok":true} (stateless)');
    const opt = await http(mcpUrl, { method: 'OPTIONS' });
    check(opt.status === 204 && (opt.headers.get('access-control-allow-methods') || '').includes('POST') && (opt.headers.get('access-control-allow-methods') || '').includes('DELETE'), 'http mcp: OPTIONS -> 204 CORS preflight');
    const sse = await post(mcpUrl, { jsonrpc: '2.0', id: 3, method: 'ping' }, { accept: 'text/event-stream' });
    const sseData = sse.text.split('\n').find(l => l.startsWith('data: '));
    let sseJson = null; try { sseJson = JSON.parse(sseData ? sseData.slice(6) : ''); } catch {}
    check(sse.status === 200 && /text\/event-stream/.test(sse.headers.get('content-type') || '') && sse.text.startsWith('event: message\ndata: ') && sseJson?.id === 3, 'http mcp: Accept text/event-stream -> SSE "event: message" response');
    const badJson = await post(mcpUrl, '{not json');
    let bj = null; try { bj = JSON.parse(badJson.text); } catch {}
    check(badJson.status === 200 && bj?.error?.code === -32700, 'http mcp: malformed JSON -> JSON-RPC parse error -32700');
    const unkMethod = await post(mcpUrl, { jsonrpc: '2.0', id: 4, method: 'no/such' });
    check(JSON.parse(unkMethod.text).error?.code === -32601, 'http mcp: unknown method -> -32601');
    const unkTool = await post(mcpUrl, { jsonrpc: '2.0', id: 5, method: 'tools/call', params: { name: 'no_such_tool', arguments: {} } });
    check(JSON.parse(unkTool.text).error?.code === -32602, 'http mcp: unknown tool -> -32602');

    // Chunked request body (no Content-Length) must be decoded
    try {
      const chunkedBody = { jsonrpc: '2.0', id: 6, method: 'ping' };
      const enc = new TextEncoder().encode(JSON.stringify(chunkedBody));
      const stream = new ReadableStream({ start(c) { c.enqueue(enc.slice(0, 7)); c.enqueue(enc.slice(7, 20)); c.enqueue(enc.slice(20)); c.close(); } });
      const cr = await fetch(mcpUrl, { method: 'POST', headers: { 'content-type': 'application/json' }, body: stream, duplex: 'half', signal: AbortSignal.timeout(30000) });
      const cj = JSON.parse(await cr.text());
      check(cr.status === 200 && cj.id === 6, 'http mcp: chunked request body decoded');
    } catch (e) { check(false, 'http mcp: chunked request body decoded', String(e)); }

    // --- Tools through HTTP
    const callTool = async (name, args = {}) => JSON.parse((await post(mcpUrl, { jsonrpc: '2.0', id: 100, method: 'tools/call', params: { name, arguments: args } })).text);
    const textOf = (r) => (r?.result?.content || []).filter(c => c.type === 'text').map(c => c.text).join('\n');
    const imgsOf = (r) => (r?.result?.content || []).filter(c => c.type === 'image');
    const basic = JSON.parse(fs.readFileSync(path.join(root, 'examples', 'basic.json'), 'utf8'));
    const pistol = JSON.parse(fs.readFileSync(path.join(root, 'examples', 'pistol.json'), 'utf8'));

    const val = await callTool('sceneforge_validate', { scene: basic });
    check(!val.result?.isError && /^OK:/m.test(textOf(val)) && textOf(val).includes('basic'), 'http mcp: sceneforge_validate accepts a scene object');
    const cyr = { version: 1, name: 'Сцена «Кириллица»', nodes: [{ id: 'c', mesh: 'box' }] };
    const cv = await callTool('sceneforge_validate', { scene: cyr });
    check(!cv.result?.isError && textOf(cv).includes('Кириллица'), 'http mcp: UTF-8 Cyrillic survives the JSON-RPC round-trip');
    const badScene = await callTool('sceneforge_validate', { scene: { version: 1, name: 'bad', nodes: [{ id: 'x', mesh: 'nope' }] } });
    check(badScene.result?.isError === true && textOf(badScene).length > 10, 'http mcp: invalid scene -> isError result');
    const docs = await callTool('sceneforge_docs', {});
    check(textOf(docs).includes('sceneforge-connect.exe') && textOf(docs).includes('Remote-режим'), 'http mcp: docs mention sceneforge-connect.exe and remote mode');

    // Remote-mode render: huge request -> auto-adapted 480x360, response stays under Claude's ~150k chars
    const tR = Date.now();
    const ren = await callTool('sceneforge_render', { scene: pistol, time: 0.35, width: 1200, height: 900, ssaa: 1 });
    const renChars = JSON.stringify(ren).length;
    const rimgs = imgsOf(ren);
    const rpng = rimgs[0] ? Buffer.from(rimgs[0].data, 'base64') : null;
    const rinfo = rpng ? pngInfo(rpng) : null;
    check(!ren.result?.isError && rimgs.length === 1 && rinfo?.width === 480 && rinfo?.height === 360, 'http mcp: remote render auto-fits 1200x900 -> 480x360 PNG', `${rinfo?.width}x${rinfo?.height} t=${Date.now() - tR}ms`);
    check(/Remote mode: image adapted to 480x360, ssaa=1/.test(textOf(ren)) && textOf(ren).includes("Rendered 'pistol'"), 'http mcp: remote render reports the adapted size in text');
    check(renChars <= 150000, 'http mcp: remote render result fits Claude limit (~150k chars)', `chars=${renChars} bytes=${rpng?.length}`);

    // Remote frames: budget shared between frames, still under the limit
    const tF = Date.now();
    const fr = await callTool('sceneforge_render_frames', { scene: pistol, times: [0.35, 1.2], width: 480, height: 360, ssaa: 1 });
    const frChars = JSON.stringify(fr).length;
    const fimgs = imgsOf(fr);
    const frinfo = fimgs.map(im => pngInfo(Buffer.from(im.data, 'base64')));
    check(!fr.result?.isError && fimgs.length === 2 && frinfo.every(i => i && i.width < 480 && i.width >= 48) && /Remote mode: frames adapted to \d+x\d+, ssaa=1/.test(textOf(fr)), 'http mcp: remote render_frames adapts multiple frames', `${frinfo.map(i => i?.width + 'x' + i?.height).join(',')} t=${Date.now() - tF}ms`);
    check(frChars <= 150000, 'http mcp: remote render_frames result fits Claude limit (~150k chars)', `chars=${frChars}`);

    // Small local render: still wrapped with Remote mode note (connect always runs as remote server)
    const sm = await callTool('sceneforge_render', { scene: basic, width: 128, height: 96, ssaa: 1 });
    const sim = imgsOf(sm)[0];
    check(!sm.result?.isError && pngInfo(Buffer.from(sim.data, 'base64'))?.width === 128 && textOf(sm).includes('Remote mode: image adapted to 128x96'), 'http mcp: small remote render keeps requested size 128x96');

    // Concurrency: mcpProcessLine is serialized, all parallel calls succeed
    const par = await Promise.all([0, 1, 2, 3, 4].map(i => callTool('sceneforge_validate', { scene: { version: 1, name: 'parallel-' + i, nodes: [{ id: 'c', mesh: 'box' }] } })));
    check(par.every(r => !r.result?.isError && /^OK:/m.test(textOf(r))) && par.map(r => textOf(r).match(/parallel-\d/)?.[0]).join(',') === 'parallel-0,parallel-1,parallel-2,parallel-3,parallel-4', 'http mcp: 5 concurrent tool calls all succeed (serialized MCP core)');
  } catch (e) {
    check(false, 'connect test harness exception', String(e));
  }
  const code = await stopConnect(srv);
  check(code === 0, 'connect: --console exits 0 on stdin EOF after serving', String(code));
  let down = false;
  try { await fetch(`http://127.0.0.1:${srv.kv.PORT}/healthz`, { signal: AbortSignal.timeout(2000) }); } catch { down = true; }
  check(down, 'connect: HTTP server is shut down after exit');

  // --- optional live tunnel check (network dependent): SCENEFORGE_TEST_TUNNEL=1
  if (process.env.SCENEFORGE_TEST_TUNNEL === '1') {
    let live = null;
    try {
      live = await startConnect(['--port', '0', '--tunnel', 'ssh'], 120000);
      const k = live.kv;
      const tok = k.MCP_URL.split('/')[3];
      check(k.TUNNEL === 'ssh' && /^https:\/\/[a-z0-9-]+\.(app\.)?lhr\.(life|rocks)$/.test(k.PUBLIC_URL || '') && k.MCP_URL === `${k.PUBLIC_URL}/${tok}/mcp` && k.HELPER_URL === `${k.PUBLIC_URL}/${tok}/`, 'connect live: ssh tunnel publishes https URL and MCP/HELPER URLs', k.PUBLIC_URL);
      const ph = await http(`${k.PUBLIC_URL}/healthz`);
      check(ph.status === 200 && ph.text === 'ok\n', 'connect live: public /healthz reachable through tunnel', `status=${ph.status}`);
      const pi = await post(k.MCP_URL, { jsonrpc: '2.0', id: 1, method: 'initialize', params: { protocolVersion: '2025-06-18', capabilities: {}, clientInfo: { name: 'run_tests', version: '1.0' } } });
      let pj = null; try { pj = JSON.parse(pi.text); } catch {}
      check(pi.status === 200 && pj?.result?.serverInfo?.name === 'sceneforge', 'connect live: MCP initialize works through the public URL');
      const phelp = await http(k.HELPER_URL);
      check(phelp.status === 200 && phelp.text.includes(k.MCP_URL), 'connect live: helper page over public URL shows the public MCP URL');

      // --- mcp-client.exe against the public HTTPS URL (config snippet: { "mcpServers": { "sceneforge": { "url": ... } } })
      const liveCli = path.join(tmp, 'mc_cfg_live.json');
      fs.writeFileSync(liveCli, JSON.stringify({ mcpServers: { sceneforge: { url: k.MCP_URL, timeout: 60 } } }, null, 2));
      const linfo = await runExeAsync(exeMcpClient, ['--config', liveCli, '--info', 'sceneforge']);
      check(linfo.status === 0 && linfo.stdout.includes('Transport: http') && linfo.stdout.includes('Target: ' + k.MCP_URL) && linfo.stdout.includes('Server info: sceneforge 1.1.0') && linfo.stdout.includes('Protocol: 2025-03-26'), 'connect live: mcp-client connects over public HTTPS (WinHTTP + TLS) and reads serverInfo', linfo.stderr.trim());
      const ltools = await runExeAsync(exeMcpClient, ['--config', liveCli, '--tools', 'sceneforge', '--json']);
      let ltj = null; try { ltj = JSON.parse(ltools.stdout); } catch {}
      check(ltools.status === 0 && ltj && Array.isArray(ltj.tools) && ltj.tools.length === 13, 'connect live: mcp-client tools/list over HTTPS returns 13 tools', ltools.stderr.trim() + ' ' + ltools.stdout.slice(0, 120));
      const lscene = { version: 1, render: { width: 96, height: 72, ssaa: 1 }, nodes: [{ id: 'b', mesh: { type: 'box' } }] };
      const largs = path.join(tmp, 'mc_args_live.json');
      fs.writeFileSync(largs, JSON.stringify({ scene: lscene }));
      const lout = path.join(tmp, 'mc_out_live');
      const lren = await runExeAsync(exeMcpClient, ['--config', liveCli, '--call', 'sceneforge', 'sceneforge_render', '--args-file', largs, '--out', lout], { timeout: 180000 });
      const lpng = pngInfo(fs.existsSync(path.join(lout, 'image_1.png')) ? fs.readFileSync(path.join(lout, 'image_1.png')) : Buffer.alloc(0));
      check(lren.status === 0 && lren.stdout.includes("Rendered 'untitled'") && lpng && lpng.width === 96 && lpng.height === 72 && lren.stdout.includes('[saved: '), 'connect live: mcp-client sceneforge_render over HTTPS saves the PNG (96x72)', lren.stderr.trim() + ' ' + lren.stdout.slice(0, 160));
      const lval = await runExeAsync(exeMcpClient, ['--config', liveCli, '--call', 'sceneforge', 'sceneforge_validate', '--args', JSON.stringify({ scene: lscene })]);
      check(lval.status === 0 && /^OK: valid scene/m.test(lval.stdout), 'connect live: mcp-client tools/call over HTTPS (validate)', lval.stderr.trim());
      const ltok = k.MCP_URL.split('/')[3];
      const lbad = path.join(tmp, 'mc_cfg_live_bad.json');
      fs.writeFileSync(lbad, JSON.stringify({ mcpServers: { sceneforge: { url: k.MCP_URL.replace('/' + ltok + '/', '/' + '0'.repeat(32) + '/'), timeout: 30 } } }));
      const lbadr = await runExeAsync(exeMcpClient, ['--config', lbad, '--info', 'sceneforge']);
      check(lbadr.status === 1 && /HTTP 404/.test(lbadr.stderr), 'connect live: mcp-client wrong token over HTTPS -> HTTP 404', lbadr.stderr.trim());
    } catch (e) {
      check(false, 'connect live tunnel exception', String(e));
    }
    if (live) {
      const lc = await stopConnect(live);
      check(lc === 0, 'connect live: exits 0 on stdin EOF and stops the tunnel', String(lc));
    }
  } else {
    console.log('  note live tunnel check skipped (set SCENEFORGE_TEST_TUNNEL=1 to run it)');
  }
}

// ---------------------------------------------------------------
section('MCP client (mcp-client.exe)');
{
  const cli = exeMcpClient;
  const runCli = (args, opts = {}) => runExe(cli, args, { timeout: 120000, ...opts });
  const wfile = (name, content) => {
    const p = path.join(tmp, name);
    fs.mkdirSync(path.dirname(p), { recursive: true });
    fs.writeFileSync(p, typeof content === 'string' || Buffer.isBuffer(content) ? content : JSON.stringify(content, null, 2));
    return p;
  };
  const sceneSmall = { version: 1, render: { width: 64, height: 48, ssaa: 1 }, nodes: [{ id: 'b', mesh: { type: 'box' } }] };
  const sceneColor = {
    version: 1,
    render: { width: 160, height: 120, ssaa: 1, background: { top: '#2a3f6a', bottom: '#101522' } },
    lights: [{ id: 'key', type: 'directional', direction: [-0.6, -1, -0.5], color: '#fff4e0', intensity: 2.4, shadow: true }],
    nodes: [
      { id: 'ground', mesh: { type: 'plane', size: 5 }, material: { color: '#445566', roughness: 0.9 } },
      { id: 'box1', position: [0, 0.5, 0], rotation: [0, 30, 0], mesh: { type: 'box' }, material: { color: '#ff8844', metallic: 0.2, roughness: 0.4 } },
      { id: 'ball', position: [1.1, 0.45, 0.3], mesh: { type: 'sphere', radius: 0.45 }, material: { color: '#c8ccd8', metallic: 1.0, roughness: 0.25 } },
    ],
  };
  const countPx = (img, pred) => {
    let n = 0;
    if (!img) return 0;
    for (let i = 0; i < img.width * img.height; i++) {
      const r = img.data[i * img.channels], g = img.data[i * img.channels + 1], b = img.data[i * img.channels + 2];
      if (pred(r, g, b)) n++;
    }
    return n;
  };

  // --- CLI basics
  const v = runCli(['--version']);
  check(v.status === 0 && /MCP Client 1\.1\.0/.test(v.stdout), 'mcp-client: --version');
  const h = runCli(['--help']);
  check(h.status === 0 && ['--config', '--list', '--info', '--tools', '--call', '--out', '--json', '--shot', '--connect', 'mcpServers', 'Streamable HTTP'].every(s => h.stdout.includes(s)), 'mcp-client: --help lists commands, options and the mcpServers config format');
  const unk = runCli(['--nope']);
  check(unk.status === 2 && /unknown option '--nope'/.test(unk.stderr), 'mcp-client: unknown option -> exit 2');
  const miss = runCli(['--info']);
  check(miss.status === 2 && /missing value for --info/.test(miss.stderr), 'mcp-client: missing option value -> exit 2');
  const need2 = runCli(['--call', 'local']);
  check(need2.status === 2 && /--call requires <server> <tool>/.test(need2.stderr), 'mcp-client: --call without tool -> exit 2');
  const two = runCli(['--list', '--check']);
  check(two.status === 2 && /only one command at a time/.test(two.stderr), 'mcp-client: two commands at once -> exit 2');
  const bt = runCli(['--timeout', '0', '--list']);
  check(bt.status === 2 && /invalid --timeout/.test(bt.stderr), 'mcp-client: invalid --timeout -> exit 2');
  const bw = runCli(['--width', '100']);
  check(bw.status === 2 && /invalid --width/.test(bw.stderr), 'mcp-client: --width below minimum -> exit 2');
  check(fs.readFileSync(cli).includes(Buffer.from('Microsoft.Windows.Common-Controls', 'latin1')), 'mcp-client: exe embeds the Win32 manifest (visual styles + DPI awareness)');
  const exChk = runCli(['--config', path.join(root, 'examples', 'mcp_servers.json'), '--list']);
  const exTxt = exChk.stdout.replace(/\r/g, '');
  check(exChk.status === 0 && /^sceneforge\s+http\s+https:\/\//m.test(exTxt) && /^sceneforge-local\s+stdio\s+.*sceneforge-mcp\.exe/m.test(exTxt) && !/remote-with-token/.test(exTxt), 'mcp-client: examples/mcp_servers.json lists enabled servers and skips the disabled one', exChk.stderr.trim());
  const rootCfg = runCli(['--check', '--config', path.join(root, 'mcp_servers.json')]);
  check(rootCfg.status === 0 && /OK: 1 server\(s\)/.test(rootCfg.stdout), 'mcp-client: default mcp_servers.json in the project root passes --check');
  const defCfg = runCli(['--check']);
  check(defCfg.status === 0 && /OK: 1 server\(s\)/.test(defCfg.stdout), 'mcp-client: without --config the default ./mcp_servers.json is used');
  const defList = runCli(['--list']);
  check(defList.status === 0 && /sceneforge-local\s+stdio\s+.*sceneforge-mcp\.exe --root/.test(defList.stdout.replace(/\r/g, '')), 'mcp-client: default config points to the local headless server');

  // --- config parsing ("mcpServers" + OpenCode "mcp")
  const cfgFull = wfile('mc_cfg_full.json', {
    mcpServers: {
      remote1: { url: 'https://example.com/mcp', token: 'tok', headers: { 'X-A': '1' }, timeout: 45 },
      local1: { command: 'C:\\Tools\\srv.exe', args: ['--port', '0'], env: { A: '1', B: 2, C: true }, cwd: 'C:\\Work', timeout: 7 },
      off1: { url: 'https://off.example/mcp', enabled: false },
      off2: { command: 'x', args: [], disabled: true },
    },
  });
  const lst = runCli(['--config', cfgFull, '--list', '--json']);
  let lj = null; try { lj = JSON.parse(lst.stdout); } catch {}
  check(lst.status === 0 && Array.isArray(lj) && lj.length === 2 && lj[0].name === 'remote1' && lj[0].transport === 'http' && lj[0].url === 'https://example.com/mcp' && lj[0].timeout === 45 && lj[1].name === 'local1' && lj[1].transport === 'stdio' && lj[1].command.join('|') === 'C:\\Tools\\srv.exe|--port|0' && lj[1].cwd === 'C:\\Work' && lj[1].timeout === 7, 'mcp-client: mcpServers config (url / command+args / env / cwd / timeout / enabled:false / disabled)');
  const chkFull = runCli(['--config', cfgFull, '--check']);
  check(chkFull.status === 0 && /OK: 2 server\(s\)/.test(chkFull.stdout), 'mcp-client: --check reports the number of enabled servers');
  const bom = wfile('mc_cfg_bom.json', Buffer.concat([Buffer.from([0xEF, 0xBB, 0xBF]), Buffer.from(JSON.stringify({ mcpServers: { only: { command: 'node', args: ['x.js'] } } }))]));
  const bomR = runCli(['--config', bom, '--list']);
  check(bomR.status === 0 && /^only\s+stdio\s+node x\.js$/m.test(bomR.stdout.replace(/\r/g, '')), 'mcp-client: config with UTF-8 BOM is accepted');
  const oc = wfile('mc_cfg_oc.json', {
    mcp: {
      rem: { type: 'remote', url: 'https://example.org/mcp', enabled: true },
      loc: { type: 'local', command: ['node', 'server.js', '--stdio'], environment: { LEVEL: 'debug' } },
      skip: { type: 'remote', url: 'https://skip.example/mcp', enabled: false },
    },
  });
  const ocR = runCli(['--config', oc, '--list']);
  const ocTxt = ocR.stdout.replace(/\r/g, '');
  check(ocR.status === 0 && /^rem\s+http\s+https:\/\/example\.org\/mcp$/m.test(ocTxt) && /^loc\s+stdio\s+node server\.js --stdio$/m.test(ocTxt) && !/skip/.test(ocTxt), 'mcp-client: OpenCode-style "mcp" config (type remote/local, command array, enabled) is accepted');
  const single1 = runCli(['--config', wfile('mc_cfg_single1.json', { url: 'https://single.example/mcp' }), '--list']);
  const single2 = runCli(['--config', wfile('mc_cfg_single2.json', { command: 'node', args: ['s.js'] }), '--list']);
  check(single1.status === 0 && /^server\s+http\s+https:\/\/single\.example\/mcp$/m.test(single1.stdout.replace(/\r/g, '')) && single2.status === 0 && /^server\s+stdio\s+node s\.js$/m.test(single2.stdout.replace(/\r/g, '')), 'mcp-client: a lone server entry ({url} or {command,args}) is accepted');
  const errCases = [
    ['{"mcpServers": {', /JSON parse error at line 1, col 17/],
    [{ servers: {} }, /root: missing 'mcpServers' object/],
    [{ mcpServers: [] }, /mcpServers: expected an object/],
    [{ mcpServers: { '': { url: 'https://x.example/mcp' } } }, /empty server name/],
    [{ mcpServers: { a: 'http://x.example/mcp' } }, /mcpServers\.a: expected an object/],
    [{ mcpServers: { a: { url: 'https://x.example/mcp', command: 'node' } } }, /mcpServers\.a: has both 'url' and 'command'/],
    [{ mcpServers: { a: {} } }, /mcpServers\.a: missing 'url' or 'command'/],
    [{ mcpServers: { a: { url: 42 } } }, /mcpServers\.a\.url: expected a string/],
    [{ mcpServers: { a: { url: 'ftp://x.example/mcp' } } }, /mcpServers\.a\.url: expected an http:\/\/ or https:\/\/ URL/],
    [{ mcpServers: { a: { url: 'https://x.example/mcp', headers: { 'X-A': 5 } } } }, /mcpServers\.a\.headers\.X-A: expected a string/],
    [{ mcpServers: { a: { url: 'https://x.example/mcp', token: 5 } } }, /mcpServers\.a\.token: expected a string/],
    [{ mcpServers: { a: { command: 'node', args: [1] } } }, /mcpServers\.a\.args\[0\]: expected a string/],
    [{ mcpServers: { a: { command: 'node', args: 'x' } } }, /mcpServers\.a\.args: expected an array/],
    [{ mcpServers: { a: { command: 7 } } }, /mcpServers\.a\.command: expected a string or an array/],
    [{ mcpServers: { a: { command: ['node', 5] } } }, /mcpServers\.a\.command\[1\]: expected a string/],
    [{ mcpServers: { a: { command: 'node', env: { A: { b: 1 } } } } }, /mcpServers\.a\.env\.A: expected a string/],
    [{ mcpServers: { a: { command: 'node', env: [] } } }, /mcpServers\.a\.env: expected an object/],
    [{ mcpServers: { a: { command: 'node', cwd: 5 } } }, /mcpServers\.a\.cwd: expected a string/],
    [{ mcpServers: { a: { command: 'node', timeout: 0 } } }, /mcpServers\.a\.timeout: expected 1\.\.3600 seconds/],
    [{ mcpServers: { a: { command: 'node', timeout: 'fast' } } }, /mcpServers\.a\.timeout: expected a number/],
    [{ mcpServers: { a: { url: 'https://x.example/mcp', enabled: false } } }, /no enabled servers/],
    [{ mcp: { a: { type: 'remote' } } }, /mcp\.a: remote server has no 'url'/],
    [{ mcp: { a: { type: 'local', url: 'https://x.example/mcp' } } }, /mcp\.a: type 'local' requires 'command'/],
    [{ mcp: { a: { type: 'local', url: 'https://x.example/mcp', command: 'node' } } }, /mcp\.a: has both 'url' and 'command'/],
    [{ mcp: { a: { type: 'remote', url: 'https://x.example/mcp', command: 'node' } } }, /mcp\.a: has both 'url' and 'command'/],
  ];
  let errPass = 0; const errNotes = [];
  for (const [content, re] of errCases) {
    const r = runCli(['--config', wfile('mc_err.json', content), '--check']);
    if (r.status === 1 && re.test(r.stderr)) errPass++; else errNotes.push(`${JSON.stringify(content).slice(0, 60)} -> ${r.status} ${r.stderr.trim()}`);
  }
  check(errPass === errCases.length, `mcp-client: config validation errors carry the exact entry path (${errPass}/${errCases.length})`, errNotes.slice(0, 3).join(' ; '));
  const noCfg = runCli(['--config', path.join(tmp, 'nope.json'), '--check']);
  check(noCfg.status === 1 && /cannot read config file/.test(noCfg.stderr), 'mcp-client: missing config file -> exit 1');
  const unkSrv = runCli(['--config', cfgFull, '--info', 'zzz']);
  check(unkSrv.status === 1 && /unknown server 'zzz' \(available: remote1, local1\)/.test(unkSrv.stderr), 'mcp-client: unknown server name lists available servers');

  // --- built-in PNG decoder (--png-info), verified against an independent JS reference (FNV-1a of RGBA rows)
  const fnv1a = (buf) => { let hh = 0x811c9dc5; for (let i = 0; i < buf.length; i++) { hh ^= buf[i]; hh = Math.imul(hh, 0x01000193) >>> 0; } return hh.toString(16).padStart(8, '0'); };
  const crcTable = (() => { const t = new Uint32Array(256); for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = (c & 1) ? (0xedb88320 ^ (c >>> 1)) : (c >>> 1); t[n] = c >>> 0; } return t; })();
  const crc32 = (b) => { let c = 0xffffffff; for (let i = 0; i < b.length; i++) c = crcTable[(c ^ b[i]) & 0xff] ^ (c >>> 8); return (c ^ 0xffffffff) >>> 0; };
  const pngChunk = (type, data) => { const len = Buffer.alloc(4); len.writeUInt32BE(data.length, 0); const td = Buffer.concat([Buffer.from(type, 'ascii'), data]); const crc = Buffer.alloc(4); crc.writeUInt32BE(crc32(td), 0); return Buffer.concat([len, td, crc]); };
  const makePng = ({ width, height, colorType, bitDepth = 8, interlace = 0, palette, trns, raw, deflate = (b) => zlib.deflateSync(b), withIdat = true, sig = [137, 80, 78, 71, 13, 10, 26, 10] }) => {
    const parts = [Buffer.from(sig)];
    if (colorType !== undefined) {
      const ihdr = Buffer.alloc(13);
      ihdr.writeUInt32BE(width, 0); ihdr.writeUInt32BE(height, 4); ihdr[8] = bitDepth; ihdr[9] = colorType; ihdr[12] = interlace;
      parts.push(pngChunk('IHDR', ihdr));
    }
    if (palette) parts.push(pngChunk('PLTE', palette));
    if (trns) parts.push(pngChunk('tRNS', trns));
    if (raw && withIdat) parts.push(pngChunk('IDAT', deflate(raw)));
    parts.push(pngChunk('IEND', Buffer.alloc(0)));
    return Buffer.concat(parts);
  };
  const paethRef = (a, b, c) => { const q = a + b - c, pa = Math.abs(q - a), pb = Math.abs(q - b), pc = Math.abs(q - c); return pa <= pb && pa <= pc ? a : pb <= pc ? b : c; };
  const filterRows = (rawRows, channels, ft) => {
    const rb = rawRows[0].length;
    const out = [];
    let prev = Buffer.alloc(rb);
    for (let y = 0; y < rawRows.length; y++) {
      const cur = rawRows[y];
      const f = typeof ft === 'function' ? ft(y) : ft;
      const row = Buffer.alloc(rb);
      for (let x = 0; x < rb; x++) {
        const a = x >= channels ? cur[x - channels] : 0, b = prev[x], c = x >= channels ? prev[x - channels] : 0;
        const pred = [0, a, b, (a + b) >> 1, paethRef(a, b, c)][f];
        row[x] = (cur[x] - pred) & 255;
      }
      out.push(Buffer.from([f]), row);
      prev = cur;
    }
    return Buffer.concat(out);
  };
  const pngInfoCli = (name, buf) => { const p = wfile(name, buf); const r = runCli(['--png-info', p, '--json']); let j = null; try { j = JSON.parse(r.stdout); } catch {} return { r, j }; };
  {
    const W = 5, H = 4;
    const rows = [], exp = [];
    for (let y = 0; y < H; y++) {
      const row = [];
      for (let x = 0; x < W; x++) { const r = (x * 50 + y * 7) & 255, g = (y * 60 + x * 17) & 255, b = (x * 37 + y * 29 + 11) & 255; row.push(r, g, b); exp.push(r, g, b, 255); }
      rows.push(Buffer.from(row));
    }
    const raw = filterRows(rows, 3, (y) => y % 5);
    const expect = fnv1a(Buffer.from(exp));
    const deflaters = [
      ['mc_png_rgb_dyn.png', (b) => zlib.deflateSync(b)],
      ['mc_png_rgb_stored.png', (b) => zlib.deflateSync(b, { level: 0 })],
      ['mc_png_rgb_fixed.png', (b) => zlib.deflateSync(b, { strategy: zlib.constants.Z_FIXED })],
    ];
    let okAll = true; const notes = [];
    for (const [name, deflate] of deflaters) {
      const { r, j } = pngInfoCli(name, makePng({ width: W, height: H, colorType: 2, raw, deflate }));
      if (!(r.status === 0 && j && j.width === W && j.height === H && j.hash === expect)) { okAll = false; notes.push(`${name}: ${r.status} ${r.stdout.trim()} ${r.stderr.trim()} want ${expect}`); }
    }
    check(okAll, 'mcp-client png: RGB image with PNG filters 0..4 decodes identically for dynamic, stored and fixed Huffman deflate', notes.join(' ; '));
    const plain = runCli(['--png-info', wfile('mc_png_plain.png', makePng({ width: W, height: H, colorType: 2, raw, deflate: deflaters[0][1] }))]);
    check(plain.status === 0 && plain.stdout.trim() === `${W}x${H}`, 'mcp-client png: --png-info prints WxH');
  }
  {
    const rows = [Buffer.from([255, 0, 0, 255, 0, 255, 0, 128, 0, 0, 255, 0]), Buffer.from([10, 20, 30, 40, 200, 150, 100, 50, 1, 2, 3, 4])];
    const a = pngInfoCli('mc_png_rgba.png', makePng({ width: 3, height: 2, colorType: 6, raw: filterRows(rows, 4, (y) => y ? 4 : 1) }));
    check(a.r.status === 0 && a.j && a.j.width === 3 && a.j.height === 2 && a.j.hash === fnv1a(Buffer.concat(rows)), 'mcp-client png: RGBA (color type 6) keeps alpha and applies Sub/Paeth filters');
    const g = Buffer.from([0, 63, 128, 255]);
    const gr = pngInfoCli('mc_png_gray.png', makePng({ width: 4, height: 1, colorType: 0, raw: Buffer.concat([Buffer.from([0]), g]) }));
    const gexp = []; for (const val of g) gexp.push(val, val, val, 255);
    check(gr.r.status === 0 && gr.j && gr.j.hash === fnv1a(Buffer.from(gexp)), 'mcp-client png: 8-bit grayscale (color type 0) expands to RGB');
    const ga = Buffer.from([100, 255, 50, 128, 0, 0, 200, 64]);
    const gar = pngInfoCli('mc_png_ga.png', makePng({ width: 2, height: 2, colorType: 4, raw: Buffer.concat([Buffer.from([0]), ga.subarray(0, 4), Buffer.from([0]), ga.subarray(4)]) }));
    const gaexp = [100, 100, 100, 255, 50, 50, 50, 128, 0, 0, 0, 0, 200, 200, 200, 64];
    check(gar.r.status === 0 && gar.j && gar.j.hash === fnv1a(Buffer.from(gaexp)), 'mcp-client png: grayscale+alpha (color type 4) expands to RGBA');
    const plte = Buffer.from([255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 0]);
    const trns = Buffer.from([0, 128]);
    const pr = pngInfoCli('mc_png_pal.png', makePng({ width: 4, height: 1, colorType: 3, palette: plte, trns, raw: Buffer.concat([Buffer.from([0]), Buffer.from([0, 1, 2, 3])]) }));
    const pexp = [255, 0, 0, 0, 0, 255, 0, 128, 0, 0, 255, 255, 255, 255, 0, 255];
    check(pr.r.status === 0 && pr.j && pr.j.hash === fnv1a(Buffer.from(pexp)), 'mcp-client png: palette (color type 3) + PLTE + tRNS');
  }
  {
    const W = 200, H = 150;
    const rows = [], exp = Buffer.alloc(W * H * 4);
    for (let y = 0; y < H; y++) {
      const row = Buffer.alloc(W * 3);
      for (let x = 0; x < W; x++) {
        const r = (x * 3 + y) & 255, g = (x ^ y) & 255, b = (x + y * 5) & 255;
        row[x * 3] = r; row[x * 3 + 1] = g; row[x * 3 + 2] = b;
        const o = (y * W + x) * 4; exp[o] = r; exp[o + 1] = g; exp[o + 2] = b; exp[o + 3] = 255;
      }
      rows.push(row);
    }
    const raw = filterRows(rows, 3, (y) => [0, 1, 2, 3, 4][y % 5]);
    const big = pngInfoCli('mc_png_big.png', makePng({ width: W, height: H, colorType: 2, raw, deflate: (b) => zlib.deflateSync(b, { level: 0 }) }));
    check(big.r.status === 0 && big.j && big.j.width === W && big.j.height === H && big.j.hash === fnv1a(exp), 'mcp-client png: 200x150 image in multiple stored deflate blocks decodes exactly', `${big.r.status} ${big.r.stdout.trim()} ${big.r.stderr.trim()}`);
  }
  const pngErrs = [
    ['not a PNG', makePng({ width: 1, height: 1, colorType: 2, raw: Buffer.from([0, 0, 0, 0]), sig: [0, 0, 0, 0, 0, 0, 0, 0] }), /not a PNG file/],
    ['short file', Buffer.from([137, 80, 78, 71, 13, 10, 26, 10, 1, 2, 3]), /not a PNG file/],
    ['interlaced', makePng({ width: 1, height: 1, colorType: 2, interlace: 1, raw: Buffer.from([0, 0, 0, 0]) }), /interlaced PNG is not supported/],
    ['16-bit', makePng({ width: 1, height: 1, colorType: 2, bitDepth: 16, raw: Buffer.from([0, 0, 0, 0]) }), /bit depth/],
    ['bad color type', makePng({ width: 1, height: 1, colorType: 1, raw: Buffer.from([0, 0]) }), /unsupported PNG color type/],
    ['no IDAT', makePng({ width: 1, height: 1, colorType: 2, withIdat: false }), /missing IDAT/],
    ['no IHDR', makePng({ width: 1, height: 1, colorType: undefined, raw: null }), /not a PNG file|missing IHDR/],
    ['bad filter', makePng({ width: 1, height: 1, colorType: 2, raw: Buffer.from([9, 1, 2, 3]) }), /bad PNG row filter/],
    ['bad zlib', makePng({ width: 1, height: 1, colorType: 2, raw: Buffer.from([0, 1, 2, 3]), deflate: () => Buffer.from([0x12, 0x34, 0x56, 0x78]) }), /zlib/],
    ['truncated deflate', makePng({ width: 4, height: 4, colorType: 2, raw: Buffer.concat([Buffer.from([0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12])]), deflate: (b) => zlib.deflateSync(b).subarray(0, 6) }), /zlib|not enough image data|deflate/],
    ['huge dims', makePng({ width: 20000, height: 10, colorType: 2, raw: null }), /unsupported PNG dimensions/],
  ];
  let pe = 0; const pn = [];
  for (const [label, buf, re] of pngErrs) {
    const r = runCli(['--png-info', wfile('mc_png_bad_' + label.replace(/\W+/g, '_') + '.png', buf)]);
    if (r.status === 1 && re.test(r.stderr)) pe++; else pn.push(`${label}: ${r.status} ${(r.stderr.trim() || r.stdout.trim()).slice(0, 120)}`);
  }
  check(pe === pngErrs.length, `mcp-client png: invalid PNG files are rejected with clear errors (${pe}/${pngErrs.length})`, pn.join(' ; '));
  const pngMissing = runCli(['--png-info', path.join(tmp, 'no_such.png')]);
  check(pngMissing.status === 1 && /cannot read/.test(pngMissing.stderr), 'mcp-client png: missing file -> exit 1');

  // --- local stdio server: sceneforge-mcp.exe
  const cfgLocal = wfile('mc_cfg_local.json', { mcpServers: { local: { command: exeMcp, args: ['--root', root], timeout: 60 } } });
  const info = runCli(['--config', cfgLocal, '--info', 'local']);
  check(info.status === 0 && info.stdout.includes('Server: local') && info.stdout.includes('Transport: stdio') && info.stdout.includes('Protocol: 2025-03-26') && info.stdout.includes('Server info: sceneforge 1.1.0') && info.stdout.includes('Capabilities: tools, resources') && info.stdout.includes('Instructions: SceneForge'), 'mcp-client stdio: --info shows transport, protocol, serverInfo, capabilities, instructions', info.stderr.trim());
  const infoJ = runCli(['--config', cfgLocal, '--info', 'local', '--json']);
  let ij = null; try { ij = JSON.parse(infoJ.stdout); } catch {}
  check(infoJ.status === 0 && ij && ij.server === 'local' && ij.transport === 'stdio' && ij.protocolVersion === '2025-03-26' && ij.serverInfo && ij.serverInfo.name === 'sceneforge' && ij.capabilities && typeof ij.capabilities === 'object' && typeof ij.instructions === 'string', 'mcp-client stdio: --info --json returns structured server info');
  const ping = runCli(['--config', cfgLocal, '--ping', 'local']);
  const pingJ = runCli(['--config', cfgLocal, '--ping', 'local', '--json']);
  check(ping.status === 0 && ping.stdout.trim() === 'pong' && pingJ.status === 0 && pingJ.stdout.trim() === '{"ok":true}', 'mcp-client stdio: --ping -> pong / {"ok":true}');
  const toolsTxt = runCli(['--config', cfgLocal, '--tools', 'local']);
  const toolLines = toolsTxt.stdout.replace(/\r/g, '').split('\n').filter(Boolean);
  check(toolsTxt.status === 0 && toolLines.length === 13 && toolLines[0].startsWith('sceneforge_validate \u2014 ') && toolLines.some(l => l.startsWith('sceneforge_render \u2014 ')) && toolLines.some(l => l.startsWith('sceneforge_save_work \u2014 ')), 'mcp-client stdio: --tools prints one line per tool', toolsTxt.stderr.trim());
  const toolsJ = runCli(['--config', cfgLocal, '--tools', 'local', '--json']);
  let tj = null; try { tj = JSON.parse(toolsJ.stdout); } catch {}
  check(toolsJ.status === 0 && tj && tj.server === 'local' && Array.isArray(tj.tools) && tj.tools.length === 13 && tj.tools.every(t => typeof t.name === 'string' && t.inputSchema), 'mcp-client stdio: --tools --json returns 13 tools with inputSchema');
  const val = runCli(['--config', cfgLocal, '--call', 'local', 'sceneforge_validate', '--args', JSON.stringify({ scene: sceneSmall })]);
  check(val.status === 0 && /^OK: valid scene 'untitled' — 1 node\(s\)/m.test(val.stdout), 'mcp-client stdio: --call sceneforge_validate -> OK text', val.stderr.trim());
  const cyr = runCli(['--config', cfgLocal, '--call', 'local', 'sceneforge_validate', '--args', JSON.stringify({ scene: { version: 1, name: 'Сцена «Кириллица»', nodes: [{ id: 'c', mesh: 'box' }] } })]);
  check(cyr.status === 0 && cyr.stdout.includes('Кириллица') && cyr.stdout.includes('OK:'), 'mcp-client stdio: UTF-8 Cyrillic round-trips through stdio JSON-RPC');
  const badVal = runCli(['--config', cfgLocal, '--call', 'local', 'sceneforge_validate', '--args', JSON.stringify({ scene: { version: 1, nodes: [{ id: 'x', mesh: 'nope' }] } })]);
  check(badVal.status === 1 && badVal.stdout.includes('ERROR') && /isError=true/.test(badVal.stderr), 'mcp-client stdio: tool error result (isError=true) -> exit 1, text still printed');
  const raw = runCli(['--config', cfgLocal, '--call', 'local', 'sceneforge_validate', '--args', JSON.stringify({ scene: sceneSmall }), '--json']);
  let rj = null; try { rj = JSON.parse(raw.stdout); } catch {}
  check(raw.status === 0 && rj && Array.isArray(rj.content) && rj.content[0].type === 'text' && /^OK:/.test(rj.content[0].text), 'mcp-client stdio: --json prints the raw tools/call result');
  const docsJ = runCli(['--config', cfgLocal, '--call', 'local', 'sceneforge_docs', '--json']);
  let dj = null; try { dj = JSON.parse(docsJ.stdout); } catch {}
  check(docsJ.status === 0 && dj && dj.content && dj.content[0].text.includes('sceneforge-connect.exe'), 'mcp-client stdio: sceneforge_docs via --call --json');
  const argsFile = wfile('mc_args_render.json', { scene: sceneColor });
  const outLocal = path.join(tmp, 'mc_out_local');
  const ren = runCli(['--config', cfgLocal, '--call', 'local', 'sceneforge_render', '--args-file', argsFile, '--out', outLocal]);
  const renPng = path.join(outLocal, 'image_1.png');
  const renInfo = pngInfo(fs.existsSync(renPng) ? fs.readFileSync(renPng) : Buffer.alloc(0));
  check(ren.status === 0 && ren.stdout.includes("Rendered 'untitled'") && ren.stdout.includes('160x120') && ren.stdout.includes(`[saved: ${renPng}]`) && renInfo && renInfo.width === 160 && renInfo.height === 120, 'mcp-client stdio: sceneforge_render -> text + image saved to --out (image_1.png 160x120)', ren.stderr.trim() + ' ' + ren.stdout.slice(0, 150));
  check(!ren.stdout.includes('iVBORw0KGgo'), 'mcp-client stdio: text mode never dumps base64 image payloads');
  const renDec = decodePng(renPng);
  check(!!renDec && countPx(renDec, (r, g, b) => r > 170 && g > 70 && g < 210 && b < 140) > 200 && countPx(renDec, (r, g, b) => b > r + 25) > 1000, 'mcp-client stdio: saved render PNG contains the orange cube and blue background');
  const outFrames = path.join(tmp, 'mc_out_frames');
  const frArgs = wfile('mc_args_frames.json', { scene: { version: 1, render: { width: 64, height: 64, ssaa: 1 }, nodes: [{ id: 'b', mesh: { type: 'box' } }] }, times: [0, 0.5], width: 64, height: 64, ssaa: 1 });
  const frames = runCli(['--config', cfgLocal, '--call', 'local', 'sceneforge_render_frames', '--args-file', frArgs, '--out', outFrames]);
  const f1 = pngInfo(fs.existsSync(path.join(outFrames, 'image_1.png')) ? fs.readFileSync(path.join(outFrames, 'image_1.png')) : Buffer.alloc(0));
  const f2 = pngInfo(fs.existsSync(path.join(outFrames, 'image_2.png')) ? fs.readFileSync(path.join(outFrames, 'image_2.png')) : Buffer.alloc(0));
  check(frames.status === 0 && f1 && f2 && f1.width === 64 && f2.width === 64 && frames.stdout.includes('[saved: ' + path.join(outFrames, 'image_1.png') + ']') && frames.stdout.includes('image_2.png'), 'mcp-client stdio: multiple images from render_frames are saved as image_1.png, image_2.png', frames.stderr.trim() + ' ' + frames.stdout.slice(0, 200));
  const outJson = path.join(tmp, 'mc_out_json');
  const rjOut = runCli(['--config', cfgLocal, '--call', 'local', 'sceneforge_render', '--args-file', wfile('mc_args_small.json', { scene: sceneSmall }), '--json', '--out', outJson]);
  let rjo = null; try { rjo = JSON.parse(rjOut.stdout); } catch {}
  const rjoPng = pngInfo(fs.existsSync(path.join(outJson, 'image_1.png')) ? fs.readFileSync(path.join(outJson, 'image_1.png')) : Buffer.alloc(0));
  check(rjOut.status === 0 && rjo && rjo.content.some(c => c.type === 'image' && c.mimeType === 'image/png' && c.data.length > 100) && rjoPng && rjoPng.width === 64 && rjoPng.height === 48 && /\[saved: .*image_1\.png\]/.test(rjOut.stderr), 'mcp-client stdio: --json --out returns raw base64 JSON and still saves the PNG');
  const res = runCli(['--config', cfgLocal, '--resources', 'local']);
  const resJ = runCli(['--config', cfgLocal, '--resources', 'local', '--json']);
  let resJJ = null; try { resJJ = JSON.parse(resJ.stdout); } catch {}
  const resTxt = res.stdout.replace(/\r/g, '');
  check(res.status === 0 && /^sceneforge:\/\/guide\s+SceneForge format guide\s+text\/markdown$/m.test(resTxt) && /^sceneforge:\/\/schema\s+/m.test(resTxt) && resJJ && Array.isArray(resJJ.resources) && resJJ.resources.length === 2, 'mcp-client stdio: --resources lists sceneforge://guide and sceneforge://schema');
  const guide = runCli(['--config', cfgLocal, '--read', 'local', 'sceneforge://guide']);
  check(guide.status === 0 && guide.stdout.includes('# SceneForge') && guide.stdout.length > 5000, 'mcp-client stdio: --read sceneforge://guide prints the markdown guide');
  const schema = runCli(['--config', cfgLocal, '--read', 'local', 'sceneforge://schema']);
  let sj = null; try { sj = JSON.parse(schema.stdout); } catch {}
  check(schema.status === 0 && sj && sj.$schema && sj.title, 'mcp-client stdio: --read sceneforge://schema prints valid JSON Schema');
  const badRes = runCli(['--config', cfgLocal, '--read', 'local', 'sceneforge://nope']);
  check(badRes.status === 1 && /unknown resource uri/.test(badRes.stderr), 'mcp-client stdio: unknown resource -> exit 1 with server message');
  const prompts = runCli(['--config', cfgLocal, '--prompts', 'local', '--json']);
  let pj2 = null; try { pj2 = JSON.parse(prompts.stdout); } catch {}
  check(prompts.status === 0 && pj2 && Array.isArray(pj2.prompts) && pj2.prompts.length === 0, 'mcp-client stdio: --prompts --json works when the server has no prompts');
  const badTool = runCli(['--config', cfgLocal, '--call', 'local', 'no_such_tool', '--args', '{}']);
  check(badTool.status === 1 && /unknown tool 'no_such_tool' \(code -32602\)/.test(badTool.stderr), 'mcp-client stdio: unknown tool -> exit 1 with JSON-RPC error message');
  const badArgs1 = runCli(['--config', cfgLocal, '--call', 'local', 'sceneforge_validate', '--args', '{bad']);
  const badArgs2 = runCli(['--config', cfgLocal, '--call', 'local', 'sceneforge_validate', '--args', '[]']);
  const badArgs3 = runCli(['--config', cfgLocal, '--call', 'local', 'sceneforge_validate', '--args-file', path.join(tmp, 'no_args.json')]);
  check(badArgs1.status === 1 && /invalid arguments JSON at line 1, col 2/.test(badArgs1.stderr) && badArgs2.status === 1 && /must be a JSON object/.test(badArgs2.stderr) && badArgs3.status === 1 && /cannot read --args-file/.test(badArgs3.stderr), 'mcp-client: invalid --args / --args-file are rejected before connecting');

  // --- stdio failure modes
  const cfgHang = wfile('mc_cfg_hang.json', { mcpServers: { hang: { command: process.execPath, args: ['-e', 'setTimeout(function(){}, 60000)'], timeout: 1 } } });
  const tHang = Date.now();
  const hang = runCli(['--config', cfgHang, '--info', 'hang']);
  const hangMs = Date.now() - tHang;
  check(hang.status === 1 && /initialize failed: timeout after 1s waiting for server response/.test(hang.stderr) && hangMs < 15000, 'mcp-client stdio: server timeout -> exit 1 after the configured timeout', `${hangMs}ms ${hang.stderr.trim()}`);
  const cfgExit = wfile('mc_cfg_exit.json', { mcpServers: { ex: { command: process.execPath, args: ['-e', 'process.exit(3)'], timeout: 5 } } });
  const exited = runCli(['--config', cfgExit, '--info', 'ex']);
  check(exited.status === 1 && /exited with code 3|exit code 3/.test(exited.stderr), 'mcp-client stdio: server exiting before initialize is reported with its exit code', exited.stderr.trim());
  const cfgNoCmd = wfile('mc_cfg_nocmd.json', { mcpServers: { nc: { command: 'D:\\AI\\temp\\no-such-mcp-server.exe', args: [], timeout: 5 } } });
  const noCmd = runCli(['--config', cfgNoCmd, '--info', 'nc']);
  check(noCmd.status === 1 && /transport start failed: cannot start/.test(noCmd.stderr), 'mcp-client stdio: missing command -> exit 1 with "cannot start"', noCmd.stderr.trim());
  const cfgStderr = wfile('mc_cfg_stderr.json', { mcpServers: { se: { command: process.execPath, args: ['-e', 'console.error("boom-stderr"); setTimeout(function(){}, 60000)'], timeout: 1 } } });
  const seR = runCli(['--config', cfgStderr, '--info', 'se']);
  check(seR.status === 1 && /timeout after 1s/.test(seR.stderr) && seR.stderr.includes('stderr: boom-stderr'), 'mcp-client stdio: child stderr is drained and shown in timeout errors', seR.stderr.trim());
  const cfgNoise = wfile('mc_cfg_noise.json', { mcpServers: { nz: { command: process.execPath, args: ['-e', 'console.log("noise line"); setTimeout(function(){}, 60000)'], timeout: 1 } } });
  const nzR = runCli(['--config', cfgNoise, '--info', 'nz']);
  check(nzR.status === 1 && /timeout after 1s/.test(nzR.stderr), 'mcp-client stdio: non-JSON stdout lines from a child are skipped without crashing', nzR.stderr.trim());

  // --- fake stdio MCP server: pagination, server-initiated traffic, images, resources, prompts
  const fakeScript = path.join(tmp, 'fake_mcp.mjs');
  fs.writeFileSync(fakeScript, `import fs from 'node:fs';
const pngB64 = process.argv[2];
const logPath = process.argv[3];
const NL = String.fromCharCode(10);
const send = (o) => process.stdout.write(JSON.stringify(o) + NL);
console.log('this line is not json');
console.log('[fake] booting');
console.error('fake server stderr message');
let buf = '';
process.stdin.setEncoding('utf8');
process.stdin.on('data', (d) => {
  buf += d;
  for (;;) {
    const i = buf.indexOf(NL);
    if (i < 0) break;
    const line = buf.slice(0, i).trim();
    buf = buf.slice(i + 1);
    if (!line) continue;
    let m;
    try { m = JSON.parse(line); } catch (e) { console.error('bad line'); continue; }
    if (m.method === undefined) { fs.appendFileSync(logPath, JSON.stringify(m) + NL); continue; }
    if (m.id === undefined) { console.error('notification ' + m.method); continue; }
    const id = m.id;
    const p = m.params || {};
    const ok = (result) => send({ jsonrpc: '2.0', id: id, result: result });
    const fail = (code, message) => send({ jsonrpc: '2.0', id: id, error: { code: code, message: message } });
    if (m.method === 'initialize') {
      ok({ protocolVersion: p.protocolVersion || '2025-03-26', capabilities: { tools: { listChanged: false }, resources: {}, prompts: {} }, serverInfo: { name: 'fake', version: '0.1' }, instructions: 'Fake MCP server for tests' });
    } else if (m.method === 'ping') {
      ok({});
    } else if (m.method === 'tools/list') {
      if (!p.cursor) {
        send({ jsonrpc: '2.0', method: 'notifications/message', params: { level: 'info', data: 'listing tools' } });
        send({ jsonrpc: '2.0', id: 'srv-1', method: 'roots/list', params: {} });
        ok({ tools: [ { name: 'a', description: 'Tool A', inputSchema: { type: 'object', properties: {} } }, { name: 'b', description: 'Tool B', inputSchema: { type: 'object', properties: {} } } ], nextCursor: 'page2' });
      } else if (p.cursor === 'page2') {
        ok({ tools: [ { name: 'c', description: 'Tool C', inputSchema: { type: 'object', properties: {} } } ] });
      } else {
        fail(-32602, 'bad cursor');
      }
    } else if (m.method === 'tools/call') {
      const a = p.arguments || {};
      if (p.name === 'echo') {
        ok({ content: [ { type: 'text', text: JSON.stringify(a) }, { type: 'image', data: pngB64, mimeType: 'image/png' } ] });
      } else if (p.name === 'res') {
        ok({ content: [ { type: 'resource', resource: { uri: 'fake://pic.png', mimeType: 'image/png', blob: pngB64 } } ] });
      } else if (p.name === 'link') {
        ok({ content: [ { type: 'resource_link', uri: 'fake://doc', name: 'Doc', mimeType: 'text/plain' }, { type: 'audio', data: pngB64, mimeType: 'audio/wav' } ] });
      } else if (p.name === 'err') {
        ok({ content: [ { type: 'text', text: 'boom from tool' } ], isError: true });
      } else {
        fail(-32602, "unknown tool '" + p.name + "'");
      }
    } else if (m.method === 'resources/list') {
      if (!p.cursor) ok({ resources: [ { uri: 'fake://one', name: 'One', mimeType: 'text/plain' } ], nextCursor: 'r2' });
      else if (p.cursor === 'r2') ok({ resources: [ { uri: 'fake://two', name: 'Two', mimeType: 'image/png' } ] });
      else fail(-32602, 'bad cursor');
    } else if (m.method === 'resources/read') {
      if (p.uri === 'fake://one') ok({ contents: [ { uri: 'fake://one', mimeType: 'text/plain', text: 'first resource' } ] });
      else if (p.uri === 'fake://two') ok({ contents: [ { uri: 'fake://two', mimeType: 'image/png', blob: pngB64 } ] });
      else fail(-32002, "unknown resource uri '" + p.uri + "'");
    } else if (m.method === 'prompts/list') {
      ok({ prompts: [ { name: 'greet', description: 'Greets a person', arguments: [ { name: 'name', required: true, description: 'Who to greet' } ] } ] });
    } else if (m.method === 'prompts/get') {
      const a = p.arguments || {};
      if (p.name === 'greet') ok({ description: 'Greet', messages: [ { role: 'user', content: { type: 'text', text: 'Привет, ' + (a.name || 'мир') + '!' } } ] });
      else fail(-32602, "unknown prompt '" + p.name + "'");
    } else {
      fail(-32601, 'Method not found: ' + m.method);
    }
  }
});
`);
  {
    const fakePng = makePng({ width: 2, height: 2, colorType: 2, raw: filterRows([Buffer.from([255, 128, 0, 0, 128, 255]), Buffer.from([16, 32, 48, 200, 100, 50])], 3, 0) });
    const fakePngB64 = fakePng.toString('base64');
    const fakeLog = path.join(tmp, 'fake_mcp_log.jsonl');
    const cfgFake = wfile('mc_cfg_fake.json', { mcpServers: { fake: { command: process.execPath, args: [fakeScript, fakePngB64, fakeLog], timeout: 20 } } });
    const fi = runCli(['--config', cfgFake, '--info', 'fake']);
    check(fi.status === 0 && fi.stdout.includes('Server: fake') && fi.stdout.includes('Transport: stdio') && fi.stdout.includes('Server info: fake 0.1') && fi.stdout.includes('Capabilities: tools, resources, prompts') && fi.stdout.includes('Instructions: Fake MCP server for tests') && fi.stderr === '', 'mcp-client fake: --info skips stdout noise, ignores notifications, answers a server request and reads serverInfo/capabilities/instructions', fi.stderr.trim() + ' ' + fi.stdout.slice(0, 200));
    const ftj = runCli(['--config', cfgFake, '--tools', 'fake', '--json']);
    let ftjj = null; try { ftjj = JSON.parse(ftj.stdout); } catch {}
    check(ftj.status === 0 && ftjj && Array.isArray(ftjj.tools) && ftjj.tools.map(t => t.name).join(',') === 'a,b,c' && ftj.stderr === '', 'mcp-client fake: tools/list follows nextCursor pagination (a, b -> page2 -> c)', ftj.stderr.trim() + ' ' + ftj.stdout.slice(0, 150));
    const ftxt = runCli(['--config', cfgFake, '--tools', 'fake']);
    const ftxtLines = ftxt.stdout.replace(/\r/g, '').split('\n').filter(Boolean);
    check(ftxt.status === 0 && ftxtLines.join('|') === 'a — Tool A|b — Tool B|c — Tool C', 'mcp-client fake: --tools prints a, b, c in server order', JSON.stringify(ftxtLines));
    const feOut = path.join(tmp, 'mc_out_fake_echo');
    const fe = runCli(['--config', cfgFake, '--call', 'fake', 'echo', '--args', '{"text":"hi","n":2}', '--out', feOut]);
    const fePng = path.join(feOut, 'image_1.png');
    const feDec = decodePng(fePng);
    check(fe.status === 0 && fe.stdout.includes('{"text":"hi","n":2}') && fe.stdout.includes('[image: image/png, ' + fakePng.length + ' bytes]') && fe.stdout.includes('[saved: ' + fePng + ']') && !!feDec && feDec.width === 2 && feDec.data[0] === 255 && feDec.data[1] === 128 && feDec.data[2] === 0 && feDec.data[3] === 0 && feDec.data[4] === 128 && feDec.data[5] === 255, 'mcp-client fake: tools/call echo prints text + [image: ...] and saves the decoded PNG with exact pixels', fe.stderr.trim() + ' ' + fe.stdout.slice(0, 200));
    const fej = runCli(['--config', cfgFake, '--call', 'fake', 'echo', '--args', '{"x":1}', '--json']);
    let fejj = null; try { fejj = JSON.parse(fej.stdout); } catch {}
    check(fej.status === 0 && fejj && fejj.content.length === 2 && fejj.content[0].type === 'text' && fejj.content[0].text === '{"x":1}' && fejj.content[1].type === 'image' && fejj.content[1].mimeType === 'image/png' && fejj.content[1].data === fakePngB64, 'mcp-client fake: --json returns both content items (text + base64 image)');
    const fresOut = path.join(tmp, 'mc_out_fake_res');
    const fres = runCli(['--config', cfgFake, '--call', 'fake', 'res', '--out', fresOut]);
    const fresPng = path.join(fresOut, 'image_1.png');
    check(fres.status === 0 && fres.stdout.includes('[image: image/png, ' + fakePng.length + ' bytes]') && fs.existsSync(fresPng) && fs.readFileSync(fresPng).equals(fakePng), 'mcp-client fake: image inside a resource content item is extracted and saved');
    const flink = runCli(['--config', cfgFake, '--call', 'fake', 'link']);
    check(flink.status === 0 && flink.stdout.includes('[resource: fake://doc (text/plain)]') && flink.stdout.includes('[audio: audio/wav, ' + fakePng.length + ' bytes]'), 'mcp-client fake: resource_link and audio content items are summarized', flink.stderr.trim() + ' ' + flink.stdout.trim());
    const ferr = runCli(['--config', cfgFake, '--call', 'fake', 'err']);
    check(ferr.status === 1 && ferr.stdout.includes('boom from tool') && /tool 'err' returned isError=true/.test(ferr.stderr), 'mcp-client fake: isError tool -> exit 1');
    const fnope = runCli(['--config', cfgFake, '--call', 'fake', 'nope']);
    check(fnope.status === 1 && /unknown tool 'nope' \(code -32602\)/.test(fnope.stderr), 'mcp-client fake: JSON-RPC error on unknown tool -> exit 1');
    const fresl = runCli(['--config', cfgFake, '--resources', 'fake']);
    const freslLines = fresl.stdout.replace(/\r/g, '').split('\n').filter(Boolean);
    const fresj = runCli(['--config', cfgFake, '--resources', 'fake', '--json']);
    let fresjj = null; try { fresjj = JSON.parse(fresj.stdout); } catch {}
    check(fresl.status === 0 && freslLines.length === 2 && freslLines[0] === 'fake://one  One  text/plain' && freslLines[1] === 'fake://two  Two  image/png' && fresjj && fresjj.resources.length === 2, 'mcp-client fake: resources/list follows nextCursor pagination', JSON.stringify(freslLines));
    const fr1 = runCli(['--config', cfgFake, '--read', 'fake', 'fake://one']);
    const fr2Out = path.join(tmp, 'mc_out_fake_two');
    const fr2 = runCli(['--config', cfgFake, '--read', 'fake', 'fake://two', '--out', fr2Out]);
    check(fr1.status === 0 && fr1.stdout.trim() === 'first resource' && fr2.status === 0 && fr2.stdout.includes('[image: image/png, ' + fakePng.length + ' bytes]') && fs.existsSync(path.join(fr2Out, 'image_1.png')), 'mcp-client fake: resources/read returns text or an image blob', fr2.stderr.trim());
    const fr3 = runCli(['--config', cfgFake, '--read', 'fake', 'fake://zzz']);
    check(fr3.status === 1 && /unknown resource uri 'fake:\/\/zzz' \(code -32002\)/.test(fr3.stderr), 'mcp-client fake: resources/read error -> exit 1');
    const fpl = runCli(['--config', cfgFake, '--prompts', 'fake']);
    const fpj = runCli(['--config', cfgFake, '--prompts', 'fake', '--json']);
    let fpjj = null; try { fpjj = JSON.parse(fpj.stdout); } catch {}
    check(fpl.status === 0 && fpl.stdout.includes('greet — Greets a person') && fpjj && fpjj.prompts.length === 1 && fpjj.prompts[0].name === 'greet', 'mcp-client fake: prompts/list');
    const fpg = runCli(['--config', cfgFake, '--prompt', 'fake', 'greet', '--args', '{"name":"Ира"}']);
    check(fpg.status === 0 && fpg.stdout.trim() === '[user] Привет, Ира!', 'mcp-client fake: prompts/get formats [role] message', fpg.stderr.trim() + ' ' + fpg.stdout.trim());
    const fpgn = runCli(['--config', cfgFake, '--prompt', 'fake', 'nope']);
    check(fpgn.status === 1 && /unknown prompt 'nope' \(code -32602\)/.test(fpgn.stderr), 'mcp-client fake: unknown prompt -> exit 1');
    const fping = runCli(['--config', cfgFake, '--ping', 'fake']);
    check(fping.status === 0 && fping.stdout.trim() === 'pong', 'mcp-client fake: --ping');
    const flog = fs.existsSync(fakeLog) ? fs.readFileSync(fakeLog, 'utf8') : '';
    const flogLines = flog.split(/\r?\n/).filter(Boolean).map(l => { try { return JSON.parse(l); } catch { return null; } });
    const srvReply = flogLines.find(m => m && m.id === 'srv-1');
    check(!!srvReply && srvReply.jsonrpc === '2.0' && srvReply.error && srvReply.error.code === -32601, 'mcp-client fake: server-to-client request (roots/list) is answered with JSON-RPC -32601', flog.slice(0, 200));
  }

  // --- local HTTP server (sceneforge-connect.exe --no-tunnel)
  const startConnectProc = (args, timeoutMs = 90000) => new Promise((resolve, reject) => {
    const p = spawn(exeConnect, ['--console', ...args], { cwd: root, stdio: ['pipe', 'pipe', 'pipe'] });
    let out = '', err = '', settled = false;
    const timer = setTimeout(() => { if (!settled) { settled = true; try { p.kill(); } catch {} reject(new Error('connect: timeout waiting READY')); } }, timeoutMs);
    p.stdout.on('data', (d) => {
      out += d.toString('utf8');
      if (!settled && /^READY$/m.test(out)) {
        settled = true; clearTimeout(timer);
        const kv = {};
        for (const line of out.split(/\r?\n/)) { const m = line.match(/^([A-Z_]+)=(.*)$/); if (m) kv[m[1]] = m[2]; }
        resolve({ p, kv });
      }
    });
    p.stderr.on('data', (d) => { err += d.toString('utf8'); });
    p.on('exit', (code) => { if (!settled) { settled = true; clearTimeout(timer); reject(new Error('connect exited ' + code + ' before READY: ' + err)); } });
  });
  const stopConnectProc = (s) => new Promise((resolve) => {
    let done = false;
    const finish = (code) => { if (!done) { done = true; resolve(code); } };
    s.p.on('exit', finish);
    try { s.p.stdin.end(); } catch {}
    setTimeout(() => { if (!done) { try { s.p.kill(); } catch {} finish(-999); } }, 10000);
  });
  let hs = null;
  try {
    hs = await startConnectProc(['--no-tunnel', '--port', '0']);
    const hurl = hs.kv.MCP_URL;
    const htok = hurl.split('/')[3];
    const cfgHttp = wfile('mc_cfg_http.json', { mcpServers: { sceneforge: { url: hurl, timeout: 30 } } });
    check(/^http:\/\/127\.0\.0\.1:\d+\/[0-9a-f]{32}\/mcp$/.test(hurl), 'mcp-client http: local connect server is up', hurl);
    const hl = runCli(['--config', cfgHttp, '--list', '--json']);
    let hlj = null; try { hlj = JSON.parse(hl.stdout); } catch {}
    check(hl.status === 0 && hlj && hlj.length === 1 && hlj[0].name === 'sceneforge' && hlj[0].transport === 'http' && hlj[0].url === hurl && hlj[0].timeout === 30, 'mcp-client http: --list --json shows transport http and the URL');
    const hi = runCli(['--config', cfgHttp, '--info', 'sceneforge']);
    check(hi.status === 0 && hi.stdout.includes('Transport: http') && hi.stdout.includes('Target: ' + hurl) && hi.stdout.includes('Protocol: 2025-03-26') && hi.stdout.includes('Server info: sceneforge 1.1.0'), 'mcp-client http: --info connects to the local Streamable HTTP endpoint and reads serverInfo', hi.stderr.trim() + ' ' + hi.stdout.slice(0, 200));
    const hp = runCli(['--config', cfgHttp, '--ping', 'sceneforge']);
    check(hp.status === 0 && hp.stdout.trim() === 'pong', 'mcp-client http: --ping', hp.stderr.trim());
    const ht = runCli(['--config', cfgHttp, '--tools', 'sceneforge', '--json']);
    let htj = null; try { htj = JSON.parse(ht.stdout); } catch {}
    check(ht.status === 0 && htj && htj.server === 'sceneforge' && Array.isArray(htj.tools) && htj.tools.length === 13, 'mcp-client http: --tools --json returns 13 tools', ht.stderr.trim());
    const hv = runCli(['--config', cfgHttp, '--call', 'sceneforge', 'sceneforge_validate', '--args', JSON.stringify({ scene: sceneSmall })]);
    check(hv.status === 0 && /^OK: valid scene 'untitled' — 1 node\(s\)/m.test(hv.stdout), 'mcp-client http: --call sceneforge_validate', hv.stderr.trim());
    const hd = runCli(['--config', cfgHttp, '--call', 'sceneforge', 'sceneforge_describe', '--args', JSON.stringify({ scene: sceneSmall })]);
    check(hd.status === 0 && hd.stdout.includes('Scene: untitled') && hd.stdout.includes('Nodes (1):'), 'mcp-client http: --call sceneforge_describe', hd.stderr.trim());
    const hout = path.join(tmp, 'mc_out_http');
    const hr = runCli(['--config', cfgHttp, '--call', 'sceneforge', 'sceneforge_render', '--args-file', argsFile, '--out', hout]);
    const hrPng = path.join(hout, 'image_1.png');
    const hrInfo = pngInfo(fs.existsSync(hrPng) ? fs.readFileSync(hrPng) : Buffer.alloc(0));
    const hrDec = decodePng(hrPng);
    check(hr.status === 0 && hr.stdout.includes("Rendered 'untitled'") && hrInfo && hrInfo.width === 160 && hrInfo.height === 120 && hr.stdout.includes('[saved: ' + hrPng + ']'), 'mcp-client http: sceneforge_render saves image_1.png (160x120)', hr.stderr.trim() + ' ' + hr.stdout.slice(0, 150));
    check(countPx(hrDec, (r, g, b) => r > 170 && g > 70 && g < 210 && b < 140) > 200 && countPx(hrDec, (r, g, b) => b > r + 25) > 1000, 'mcp-client http: rendered PNG contains the orange cube and blue background');
    const hrj = runCli(['--config', cfgHttp, '--call', 'sceneforge', 'sceneforge_render', '--args-file', argsFile, '--json']);
    let hrjj = null; try { hrjj = JSON.parse(hrj.stdout); } catch {}
    const himg = hrjj && Array.isArray(hrjj.content) ? hrjj.content.find(c => c.type === 'image') : null;
    let hsig = false;
    if (himg && typeof himg.data === 'string') { const b = Buffer.from(himg.data, 'base64'); const bi = pngInfo(b); hsig = b.length > 100 && !!bi && bi.width === 160 && bi.height === 120; }
    check(hrj.status === 0 && hrjj && hrjj.content[0].type === 'text' && himg && himg.mimeType === 'image/png' && hsig, 'mcp-client http: --json returns content[0] text and content[1] base64 PNG image', hrj.stderr.trim());
    const hfrDir = path.join(tmp, 'mc_out_http_frames');
    const hfr = runCli(['--config', cfgHttp, '--call', 'sceneforge', 'sceneforge_render_frames', '--args-file', frArgs, '--out', hfrDir]);
    const hf1 = readPng(path.join(hfrDir, 'image_1.png'));
    const hf2 = readPng(path.join(hfrDir, 'image_2.png'));
    check(hfr.status === 0 && hf1 && hf2 && hf1.width === 64 && hf2.width === 64, 'mcp-client http: render_frames saves image_1.png and image_2.png', hfr.stderr.trim() + ' ' + hfr.stdout.slice(0, 200));
    const hres = runCli(['--config', cfgHttp, '--resources', 'sceneforge', '--json']);
    let hresj = null; try { hresj = JSON.parse(hres.stdout); } catch {}
    check(hres.status === 0 && hresj && Array.isArray(hresj.resources) && hresj.resources.length === 2, 'mcp-client http: --resources --json lists 2 resources', hres.stderr.trim());
    const hg = runCli(['--config', cfgHttp, '--read', 'sceneforge', 'sceneforge://guide']);
    check(hg.status === 0 && hg.stdout.includes('# SceneForge'), 'mcp-client http: --read sceneforge://guide', hg.stderr.trim());
    const hpr = runCli(['--config', cfgHttp, '--prompts', 'sceneforge', '--json']);
    let hprj = null; try { hprj = JSON.parse(hpr.stdout); } catch {}
    check(hpr.status === 0 && hprj && Array.isArray(hprj.prompts) && hprj.prompts.length === 0, 'mcp-client http: --prompts --json works for a server without prompts', hpr.stderr.trim());
    const cfgHttpBad = wfile('mc_cfg_http_bad.json', { mcpServers: { sceneforge: { url: hurl.replace('/' + htok + '/', '/' + '0'.repeat(32) + '/'), timeout: 15 } } });
    const hbad = runCli(['--config', cfgHttpBad, '--info', 'sceneforge']);
    check(hbad.status === 1 && /initialize failed: HTTP 404/.test(hbad.stderr), 'mcp-client http: wrong token -> exit 1, HTTP 404', hbad.stderr.trim());
    const ghttpPng = path.join(tmp, 'mc_gui_http.png');
    const ghttp = runCli(['--config', cfgHttp, '--connect', '*', '--run', 'sceneforge_render', '--args-file', argsFile, '--shot', ghttpPng, '--width', '1180', '--height', '760'], { timeout: 90000 });
    const ghttpDec = decodePng(ghttpPng);
    check(ghttp.status === 0 && !!ghttpDec && countPx(ghttpDec, (r, g, b) => r > 170 && g > 70 && g < 210 && b < 140) > 10000 && countPx(ghttpDec, (r, g, b) => b > r + 25) > 80000, 'mcp-client gui over http: --connect * --run sceneforge_render shows the rendered PNG preview in the screenshot', ghttp.stderr.trim());
    const hcode = await stopConnectProc(hs);
    hs = null;
    check(hcode === 0, 'mcp-client http: connect --console exits 0 on stdin EOF after serving mcp-client', String(hcode));
    const hclosed = runCli(['--config', cfgHttp, '--info', 'sceneforge']);
    check(hclosed.status === 1 && /initialize failed: WinHttp(SendRequest|ReceiveResponse|QueryDataAvailable) failed: .*\(\d+\)/.test(hclosed.stderr), 'mcp-client http: closed port -> exit 1 with a WinHTTP error', hclosed.stderr.trim());
  } finally {
    if (hs) await stopConnectProc(hs);
  }

  // --- GUI (Win32): --shot automation against the local stdio server
  {
    const shotEmpty = path.join(tmp, 'mc_gui_empty.png');
    const g1 = runCli(['--config', path.join(tmp, 'mc_gui_missing.json'), '--shot', shotEmpty, '--shot-delay', '150'], { timeout: 60000 });
    const g1d = decodePng(shotEmpty);
    const g1i = fs.existsSync(shotEmpty) ? pngInfo(fs.readFileSync(shotEmpty)) : null;
    check(g1.status === 0 && !!g1d && !!g1i && g1i.width >= 600 && g1i.height >= 420, 'mcp-client gui: --shot saves a decodable client-area PNG (>= 600x420) even with a missing config', `${g1.status} ${g1.stderr.trim()} ${JSON.stringify(g1i)}`);
    check(!!g1d && countPx(g1d, (r, g, b) => r > 235 && g > 235 && b > 235) > 10000 && countPx(g1d, (r, g, b) => r < 40 && g < 40 && b < 50) > 1000, 'mcp-client gui: empty window shows light UI chrome and a dark preview area');

    const shotRun = path.join(tmp, 'mc_gui_run.png');
    const g2 = runCli(['--config', cfgLocal, '--connect', '*', '--run', 'sceneforge_render', '--args-file', argsFile, '--shot', shotRun, '--width', '1180', '--height', '760'], { timeout: 90000 });
    const g2d = decodePng(shotRun);
    const o1 = countPx(g1d, (r, g, b) => r > 170 && g > 70 && g < 210 && b < 140);
    const o2 = countPx(g2d, (r, g, b) => r > 170 && g > 70 && g < 210 && b < 140);
    const b1 = countPx(g1d, (r, g, b) => b > r + 25);
    const b2 = countPx(g2d, (r, g, b) => b > r + 25);
    check(g2.status === 0 && !!g2d && o2 > o1 + 5000 && b2 > b1 + 40000, 'mcp-client gui: --connect * --run sceneforge_render renders the PNG preview (orange cube + blue background appear in the screenshot)', `status=${g2.status} orange ${o1}->${o2} blue ${b1}->${b2} ${g2.stderr.trim()}`);

    const shotBad = path.join(tmp, 'mc_gui_badcfg.png');
    const g3 = runCli(['--config', wfile('mc_gui_bad.json', '{"mcpServers": {"x": '), '--shot', shotBad], { timeout: 60000 });
    check(g3.status === 0 && !!readPng(shotBad), 'mcp-client gui: broken config JSON still opens the window and takes --shot', g3.stderr.trim());

    const shotNope = path.join(tmp, 'mc_gui_nope.png');
    const g4 = runCli(['--config', cfgLocal, '--connect', 'nope', '--shot', shotNope], { timeout: 60000 });
    check(g4.status === 0 && !!readPng(shotNope) && g4.stderr === '', 'mcp-client gui: --connect with an unknown server name exits cleanly after --shot', g4.stderr.trim());
  }

  // --- Node mock: Streamable HTTP semantics (SSE, session id, headers, JSON-RPC errors)
  {
    const mockPng = makePng({ width: 2, height: 2, colorType: 2, raw: filterRows([Buffer.from([255, 128, 0, 0, 128, 255]), Buffer.from([16, 32, 48, 200, 100, 50])], 3, 0) });
    const mockB64 = mockPng.toString('base64');
    const mockReqs = [];
    const mockSrv = http.createServer((req, res) => {
      const chunks = [];
      req.on('data', (d) => chunks.push(d));
      req.on('end', () => {
        const raw = Buffer.concat(chunks).toString('utf8');
        const h = req.headers;
        const pathName = req.url || '';
        if (pathName === '/fail') { res.writeHead(500, { 'content-type': 'text/plain' }); res.end('server exploded'); return; }
        if (pathName === '/strict' && h['x-test'] !== 'secret') { res.writeHead(403, { 'content-type': 'text/plain' }); res.end('missing X-Test header'); return; }
        if (pathName !== '/mcp' && pathName !== '/strict' && pathName !== '/nomethods') { res.writeHead(404, { 'content-type': 'text/plain' }); res.end('no route'); return; }
        let msg = null;
        try { msg = JSON.parse(raw); } catch {}
        if (!msg) { res.writeHead(400, { 'content-type': 'text/plain' }); res.end('bad json'); return; }
        mockReqs.push({ path: pathName, method: msg.method, id: msg.id, headers: h, params: msg.params || {} });
        if (msg.id === undefined) { res.writeHead(202); res.end(); return; }
        const reply = (result, extraHeaders) => { res.writeHead(200, { 'content-type': 'application/json', ...(extraHeaders || {}) }); res.end(JSON.stringify({ jsonrpc: '2.0', id: msg.id, result })); };
        const rpcErr = (code, message) => { res.writeHead(200, { 'content-type': 'application/json' }); res.end(JSON.stringify({ jsonrpc: '2.0', id: msg.id, error: { code, message } })); };
        const sse = (events) => {
          res.writeHead(200, { 'content-type': 'text/event-stream', 'cache-control': 'no-cache' });
          res.write(': keep-alive comment\n\n');
          for (const ev of events) res.write('event: message\nid: ' + (ev.id || 'ev') + '\n' + (ev.lines || []).map(l => 'data: ' + l + '\n').join('') + '\n');
          res.end();
        };
        if (msg.method === 'initialize') {
          reply({ protocolVersion: '2025-06-18', capabilities: { tools: { listChanged: true }, resources: {}, prompts: {} }, serverInfo: { name: 'node-mock', version: '2.0' }, instructions: 'Node mock MCP server' }, { 'mcp-session-id': 'sess-abc' });
          return;
        }
        if (pathName === '/nomethods') { rpcErr(-32601, 'Method not found: ' + msg.method); return; }
        const p = msg.params || {};
        if (msg.method === 'ping') { reply({}); return; }
        if (msg.method === 'tools/list') {
          const tools = [
            { name: 'echo', description: 'Echo arguments as JSON', inputSchema: { type: 'object', properties: { text: { type: 'string' } } } },
            { name: 'sse-image', description: 'Returns text and an image over SSE', inputSchema: { type: 'object', properties: {} } },
            { name: 'toolerr', description: 'Always fails', inputSchema: { type: 'object', properties: {} } },
          ];
          sse([
            { lines: [JSON.stringify({ jsonrpc: '2.0', method: 'notifications/message', params: { level: 'info', data: 'tools/list' } })] },
            { lines: [JSON.stringify({ jsonrpc: '2.0', method: 'notifications/progress', params: { progress: 50 } })] },
            { lines: [JSON.stringify({ jsonrpc: '2.0', id: msg.id, result: { tools } })] },
          ]);
          return;
        }
        if (msg.method === 'tools/call') {
          if (p.name === 'echo') { reply({ content: [{ type: 'text', text: JSON.stringify(p.arguments || {}) }] }); return; }
          if (p.name === 'sse-image') {
            const payload = JSON.stringify({ jsonrpc: '2.0', id: msg.id, result: { content: [{ type: 'text', text: 'картинка ниже' }, { type: 'image', data: mockB64, mimeType: 'image/png' }] } });
            const cut = payload.indexOf('"result"');
            sse([
              { lines: [JSON.stringify({ jsonrpc: '2.0', method: 'notifications/message', params: { level: 'info', data: 'rendering' } })] },
              { lines: [payload.slice(0, cut), payload.slice(cut)] },
            ]);
            return;
          }
          if (p.name === 'toolerr') { reply({ content: [{ type: 'text', text: 'mock tool failed' }], isError: true }); return; }
          rpcErr(-32602, "unknown tool '" + p.name + "'");
          return;
        }
        if (msg.method === 'resources/list') { reply({ resources: [{ uri: 'mock://doc', name: 'Mock doc', description: 'A mock document', mimeType: 'text/plain' }] }); return; }
        if (msg.method === 'resources/read') {
          if (p.uri === 'mock://doc') { reply({ contents: [{ uri: 'mock://doc', mimeType: 'text/plain', text: 'hello from mock resource' }] }); return; }
          rpcErr(-32002, "unknown resource uri '" + p.uri + "'");
          return;
        }
        if (msg.method === 'prompts/list') { reply({ prompts: [{ name: 'ask', description: 'Ask something', arguments: [{ name: 'q', required: true }] }] }); return; }
        if (msg.method === 'prompts/get') {
          if (p.name === 'ask') { reply({ description: 'Ask', messages: [{ role: 'user', content: { type: 'text', text: 'Q: ' + ((p.arguments || {}).q || '') } }] }); return; }
          rpcErr(-32602, "unknown prompt '" + p.name + "'");
          return;
        }
        rpcErr(-32601, 'Method not found: ' + msg.method);
      });
    });
    await new Promise((resolve) => mockSrv.listen(0, '127.0.0.1', resolve));
    const mockBase = 'http://127.0.0.1:' + mockSrv.address().port;
    try {
      const cfgMock = wfile('mc_cfg_mock.json', { mcpServers: { mock: { url: mockBase + '/mcp', token: 'tok-123', headers: { 'X-Test': 'yes', 'X-Custom': 'hello' }, timeout: 20 } } });
      const mi = await runExeAsync(cli, ['--config', cfgMock, '--info', 'mock']);
      check(mi.status === 0 && mi.stdout.includes('Transport: http') && mi.stdout.includes('Target: ' + mockBase + '/mcp') && mi.stdout.includes('Protocol: 2025-06-18') && mi.stdout.includes('Server info: node-mock 2.0') && mi.stdout.includes('Capabilities: tools, resources, prompts') && mi.stdout.includes('Instructions: Node mock MCP server'), 'mcp-client http mock: --info negotiates the protocol version returned by the server (2025-06-18) and reads serverInfo/capabilities/instructions', mi.stderr.trim() + ' ' + mi.stdout.slice(0, 300));
      const seq = mockReqs.slice();
      const seqNames = seq.map(r => r.method);
      check(JSON.stringify(seqNames) === JSON.stringify(['initialize', 'notifications/initialized']), 'mcp-client http mock: connect sends initialize then notifications/initialized', JSON.stringify(seqNames));
      const init = seq[0] || { headers: {}, params: {} };
      const hdr = init.headers || {};
      check((hdr.accept || '').includes('application/json') && (hdr.accept || '').includes('text/event-stream') && (hdr['content-type'] || '').includes('application/json') && hdr.authorization === 'Bearer tok-123' && hdr['x-test'] === 'yes' && hdr['x-custom'] === 'hello', 'mcp-client http mock: Accept (both types), Content-Type, Authorization Bearer (token) and custom headers are sent', JSON.stringify({ a: hdr.accept, auth: hdr.authorization, t: hdr['x-test'], c: hdr['x-custom'] }));
      check(hdr['mcp-session-id'] === undefined && hdr['mcp-protocol-version'] === undefined && init.params.protocolVersion === '2025-03-26' && init.params.clientInfo && init.params.clientInfo.name === 'mcp-client' && init.params.clientInfo.version === '1.1.0', 'mcp-client http mock: initialize has no session/protocol headers and announces 2025-03-26 + clientInfo');
      const note = seq[1] || { headers: {} };
      check(note.headers['mcp-session-id'] === 'sess-abc' && note.headers['mcp-protocol-version'] === '2025-06-18', 'mcp-client http mock: following requests carry Mcp-Session-Id and MCP-Protocol-Version', JSON.stringify({ s: note.headers['mcp-session-id'], v: note.headers['mcp-protocol-version'] }));

      const pb = mockReqs.length;
      const mp = await runExeAsync(cli, ['--config', cfgMock, '--ping', 'mock']);
      const pseq = mockReqs.slice(pb);
      check(mp.status === 0 && mp.stdout.trim() === 'pong' && pseq.length === 3 && pseq[0].method === 'initialize' && pseq[2].method === 'ping' && pseq[2].headers['mcp-session-id'] === 'sess-abc' && pseq[2].headers['mcp-protocol-version'] === '2025-06-18', 'mcp-client http mock: --ping -> pong with session id and negotiated protocol version on the wire', mp.stderr.trim() + ' ' + JSON.stringify(pseq.map(r => r.method)));

      const mt = await runExeAsync(cli, ['--config', cfgMock, '--tools', 'mock']);
      const mtLines = mt.stdout.replace(/\r/g, '').split('\n').filter(Boolean);
      check(mt.status === 0 && mtLines.length === 3 && mtLines[0] === 'echo — Echo arguments as JSON' && mtLines[1] === 'sse-image — Returns text and an image over SSE' && mtLines[2] === 'toolerr — Always fails' && mt.stderr === '', 'mcp-client http mock: tools/list over SSE skips notifications and returns 3 tools', mt.stderr.trim() + ' ' + JSON.stringify(mtLines));

      const me = await runExeAsync(cli, ['--config', cfgMock, '--call', 'mock', 'echo', '--args', '{"text":"привет","n":2}']);
      check(me.status === 0 && me.stdout.includes('{"text":"привет","n":2}'), 'mcp-client http mock: tools/call echo returns the server text', me.stderr.trim() + ' ' + me.stdout.trim());

      const mout = path.join(tmp, 'mc_out_mock');
      const ms = await runExeAsync(cli, ['--config', cfgMock, '--call', 'mock', 'sse-image', '--out', mout]);
      const msPng = path.join(mout, 'image_1.png');
      const msInfo = pngInfo(fs.existsSync(msPng) ? fs.readFileSync(msPng) : Buffer.alloc(0));
      const msDec = decodePng(msPng);
      check(ms.status === 0 && ms.stdout.includes('картинка ниже') && ms.stdout.includes('[image: image/png, ' + mockPng.length + ' bytes]') && ms.stdout.includes('[saved: ' + msPng + ']') && !!msInfo && msInfo.width === 2 && msInfo.height === 2 && !!msDec && msDec.data[0] === 255 && msDec.data[1] === 128 && msDec.data[2] === 0 && msDec.data[3] === 0 && msDec.data[4] === 128 && msDec.data[5] === 255, 'mcp-client http mock: SSE result split over two data: lines yields text + saved PNG with exact pixels', ms.stderr.trim() + ' ' + ms.stdout.slice(0, 200));

      const msj = await runExeAsync(cli, ['--config', cfgMock, '--call', 'mock', 'sse-image', '--json']);
      let msjj = null; try { msjj = JSON.parse(msj.stdout); } catch {}
      check(msj.status === 0 && msjj && Array.isArray(msjj.content) && msjj.content.length === 2 && msjj.content[1].type === 'image' && msjj.content[1].mimeType === 'image/png' && msjj.content[1].data === mockB64, 'mcp-client http mock: --json returns the raw result with the base64 image intact');

      const merr = await runExeAsync(cli, ['--config', cfgMock, '--call', 'mock', 'toolerr']);
      check(merr.status === 1 && merr.stdout.includes('mock tool failed') && /tool 'toolerr' returned isError=true/.test(merr.stderr), 'mcp-client http mock: isError tool result -> exit 1 + message on stderr');
      const mnope = await runExeAsync(cli, ['--config', cfgMock, '--call', 'mock', 'nope']);
      check(mnope.status === 1 && /unknown tool 'nope' \(code -32602\)/.test(mnope.stderr), 'mcp-client http mock: unknown tool -> JSON-RPC -32602 error', mnope.stderr.trim());

      const mr = await runExeAsync(cli, ['--config', cfgMock, '--resources', 'mock']);
      const mrr = await runExeAsync(cli, ['--config', cfgMock, '--read', 'mock', 'mock://doc']);
      const mpr = await runExeAsync(cli, ['--config', cfgMock, '--prompts', 'mock']);
      const mpg = await runExeAsync(cli, ['--config', cfgMock, '--prompt', 'mock', 'ask', '--args', '{"q":"что?"}']);
      check(mr.status === 0 && /^mock:\/\/doc\s+Mock doc\s+text\/plain$/m.test(mr.stdout.replace(/\r/g, '')), 'mcp-client http mock: --resources lists mock://doc', mr.stderr.trim());
      check(mrr.status === 0 && mrr.stdout.trim() === 'hello from mock resource', 'mcp-client http mock: --read returns the resource text', mrr.stderr.trim());
      check(mpr.status === 0 && mpr.stdout.replace(/\r/g, '').includes('ask — Ask something'), 'mcp-client http mock: --prompts lists ask', mpr.stderr.trim());
      check(mpg.status === 0 && mpg.stdout.trim() === '[user] Q: что?', 'mcp-client http mock: --prompt returns the [user] message', mpg.stderr.trim() + ' ' + mpg.stdout.trim());

      const cfgNoM = wfile('mc_cfg_nomethods.json', { mcpServers: { nom: { url: mockBase + '/nomethods', timeout: 20 } } });
      const mnm = await runExeAsync(cli, ['--config', cfgNoM, '--tools', 'nom']);
      check(mnm.status === 1 && /nom: Method not found: tools\/list \(code -32601\)/.test(mnm.stderr), 'mcp-client http mock: JSON-RPC -32601 surfaces as "Method not found ... (code -32601)"', mnm.stderr.trim());

      const cfgFail = wfile('mc_cfg_fail.json', { mcpServers: { fail: { url: mockBase + '/fail', timeout: 20 } } });
      const mf = await runExeAsync(cli, ['--config', cfgFail, '--info', 'fail']);
      check(mf.status === 1 && /initialize failed: HTTP 500: server exploded/.test(mf.stderr), 'mcp-client http mock: HTTP 500 includes the status code and response body', mf.stderr.trim());

      const cfgStrict = wfile('mc_cfg_strict.json', { mcpServers: { strict: { url: mockBase + '/strict', timeout: 20 } } });
      const mst = await runExeAsync(cli, ['--config', cfgStrict, '--info', 'strict']);
      check(mst.status === 1 && /initialize failed: HTTP 403: missing X-Test header/.test(mst.stderr), 'mcp-client http mock: missing required header -> HTTP 403', mst.stderr.trim());
      const cfgStrictOk = wfile('mc_cfg_strict_ok.json', { mcpServers: { strict: { url: mockBase + '/strict', headers: { 'X-Test': 'secret' }, timeout: 20 } } });
      const mst2 = await runExeAsync(cli, ['--config', cfgStrictOk, '--ping', 'strict']);
      check(mst2.status === 0 && mst2.stdout.trim() === 'pong', 'mcp-client http mock: custom header unlocks the strict endpoint', mst2.stderr.trim());

      const beforeBad = mockReqs.length;
      const mbad = await runExeAsync(cli, ['--config', cfgMock, '--call', 'mock', 'echo', '--args', '{bad']);
      check(mbad.status === 1 && mbad.stderr.includes('invalid arguments JSON') && mockReqs.length === beforeBad, 'mcp-client http mock: invalid --args fails before any request is sent', mbad.stderr.trim());
    } finally {
      try { if (mockSrv.closeAllConnections) mockSrv.closeAllConnections(); } catch {}
      await new Promise((resolve) => mockSrv.close(() => resolve()));
    }
  }
}

// ---------------------------------------------------------------
console.log(`\n================ RESULT: ${passed} passed, ${failed} failed ================`);
if (failures.length) { console.log('Failures:'); for (const f of failures) console.log('  - ' + f); }
process.exit(failed ? 1 : 0);
