#!/usr/bin/env node
// SceneForge — публикация релиза на GitHub без git/gh (только встроенный fetch Node.js 18+).
//
// Что делает:
//   1. (--sync-source) загружает исходники проекта в ветку репозитория через Git Data API
//      (src/, examples/, schema/, tests/, tools/ + README.md, AGENTS.md, build.ps1, build.bat, mcp_servers.json);
//      при --create-repo создаёт публичный репозиторий, если его ещё нет;
//   2. создаёт (или обновляет) GitHub Release с тегом --tag;
//   3. загружает ассет (по умолчанию build/sceneforge-setup.exe) — его и скачивает кнопка «Обновление»
//      / --update / --check-update в sceneforge-setup.exe (SF_UPDATE_REPO из src/version.hpp).
//
// Примеры:
//   set GITHUB_TOKEN=ghp_...   (или --token-file D:\AI\temp\token.txt; токен не печатается)
//   node tools/publish-release.mjs --tag v1.2.0 --notes "Что нового: ..."
//   node tools/publish-release.mjs --tag v1.2.0 --sync-source --notes-file release-notes.md
//   node tools/publish-release.mjs --tag v1.1.0 --sync-source --create-repo --name "SceneForge 1.1.0"
//   node tools/publish-release.mjs --tag v1.3.0 --dry-run
//
// Опции:
//   --tag <vX.Y.Z>             тег релиза (обязателен; версия тега должна совпадать с SF_VERSION в src/version.hpp,
//                              иначе --allow-version-mismatch)
//   --asset <file>             файл ассета (по умолчанию build/sceneforge-setup.exe); --no-asset — без ассета
//   --asset-name <name>        имя ассета в релизе (по умолчанию sceneforge-setup.exe, если файл так называется)
//   --name <text>              заголовок релиза (по умолчанию "SceneForge <версия>")
//   --notes <text>             описание релиза (markdown); --notes-file <file> — из файла
//   --repo <owner/repo>        репозиторий (по умолчанию rpa861-ship-it/sceneforge)
//   --token <token>            GitHub PAT (лучше env GITHUB_TOKEN или --token-file)
//   --token-file <file>        файл с токеном (первая строка)
//   --sync-source              залить/обновить исходники в ветку по умолчанию до создания релиза
//   --source-dir <dir>         корень исходников для --sync-source (по умолчанию корень проекта)
//   --create-repo              создать публичный репозиторий, если его нет (для --sync-source)
//   --branch <name>            ветка для --sync-source (по умолчанию ветка репозитория или main)
//   --message <text>           сообщение коммита для --sync-source (по умолчанию "SceneForge <tag>")
//   --draft / --prerelease     пометить релиз как черновик / предрелиз
//   --dry-run                  только показать план, ничего не отправлять
//   --help, -h                 эта справка
//
// Токену нужны права repo (classic PAT) или Contents: read/write + Administration: write (если --create-repo).

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const PROJECT_ROOT = path.resolve(HERE, '..');
const API = 'https://api.github.com';
const UPLOADS = 'https://uploads.github.com';

function usage() {
  console.log(fs.readFileSync(fileURLToPath(import.meta.url), 'utf8').split('\n').filter(l => l.startsWith('//')).map(l => l.replace(/^\/\/ ?/, '')).join('\n'));
}

function parseArgs(argv) {
  const o = {
    repo: 'rpa861-ship-it/sceneforge', tag: '', asset: path.join(PROJECT_ROOT, 'build', 'sceneforge-setup.exe'),
    assetName: '', name: '', notes: '', notesFile: '', token: '', tokenFile: '', syncSource: false,
    sourceDir: PROJECT_ROOT, createRepo: false, branch: '', message: '', draft: false, prerelease: false,
    dryRun: false, noAsset: false, allowVersionMismatch: false, help: false,
  };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    const val = () => { if (i + 1 >= argv.length) { console.error(`publish-release: не указано значение для ${a}`); process.exit(2); } return argv[++i]; };
    if (a === '--help' || a === '-h') o.help = true;
    else if (a === '--tag' || a === '-t') o.tag = val();
    else if (a === '--asset' || a === '-a') o.asset = val();
    else if (a === '--no-asset') o.noAsset = true;
    else if (a === '--asset-name') o.assetName = val();
    else if (a === '--name') o.name = val();
    else if (a === '--notes' || a === '-n') o.notes = val();
    else if (a === '--notes-file') o.notesFile = val();
    else if (a === '--repo' || a === '-r') o.repo = val();
    else if (a === '--token') o.token = val();
    else if (a === '--token-file') o.tokenFile = val();
    else if (a === '--sync-source') o.syncSource = true;
    else if (a === '--source-dir') o.sourceDir = val();
    else if (a === '--create-repo') o.createRepo = true;
    else if (a === '--branch') o.branch = val();
    else if (a === '--message' || a === '-m') o.message = val();
    else if (a === '--draft') o.draft = true;
    else if (a === '--prerelease') o.prerelease = true;
    else if (a === '--dry-run') o.dryRun = true;
    else if (a === '--allow-version-mismatch') o.allowVersionMismatch = true;
    else { console.error(`publish-release: неизвестная опция '${a}' (см. --help)`); process.exit(2); }
  }
  return o;
}

function readToken(o) {
  if (o.token) return o.token.trim();
  if (o.tokenFile) return fs.readFileSync(o.tokenFile, 'utf8').replace(/^\uFEFF/, '').trim();
  return (process.env.GITHUB_TOKEN || process.env.GH_TOKEN || process.env.GITHUB_PAT || '').trim();
}

function projectVersion() {
  try {
    const h = fs.readFileSync(path.join(PROJECT_ROOT, 'src', 'version.hpp'), 'utf8');
    const m = h.match(/#define\s+SF_VERSION\s+"([^"]+)"/);
    return m ? m[1] : '';
  } catch { return ''; }
}

function versionFromTag(tag) {
  const m = String(tag).match(/(\d+(?:\.\d+)*)/);
  return m ? m[1] : '';
}

class ApiError extends Error {
  constructor(status, message, url) { super(message); this.status = status; this.url = url; }
}

async function api(token, method, url, body, headers = {}, rawBody = null) {
  const isUpload = url.startsWith(UPLOADS);
  const h = {
    'Accept': 'application/vnd.github+json',
    'X-GitHub-Api-Version': '2022-11-28',
    'User-Agent': 'SceneForge-PublishRelease',
    ...headers,
  };
  if (token) h['Authorization'] = `Bearer ${token}`;
  let payload;
  if (rawBody !== null) payload = rawBody;
  else if (body !== undefined) { payload = JSON.stringify(body); h['Content-Type'] = 'application/json'; }
  let res;
  try {
    res = await fetch(url, { method, headers: h, body: payload });
  } catch (e) {
    throw new ApiError(0, `сетевая ошибка: ${e && e.message ? e.message : e}`, url);
  }
  const text = await res.text();
  let json = null;
  try { json = text ? JSON.parse(text) : null; } catch {}
  if (!res.ok) {
    let msg = json && json.message ? json.message : (text || '').slice(0, 300);
    if (res.status === 403 && /rate limit/i.test(msg)) msg += ' (лимит запросов GitHub API; попробуйте позже или с токеном)';
    if (json && Array.isArray(json.errors) && json.errors.length) msg += ' — ' + json.errors.map(e => e.message || e.code || JSON.stringify(e)).join('; ');
    throw new ApiError(res.status, `HTTP ${res.status}: ${msg}`, url);
  }
  return { json, text, headers: res.headers, isUpload };
}

// Files that make up the repository source tree (binaries, object files and local outputs are never uploaded).
const SOURCE_DIRS = ['src', 'examples', 'schema', 'tests', 'tools'];
const SOURCE_ROOT_FILES = ['README.md', 'AGENTS.md', 'build.ps1', 'build.bat', 'mcp_servers.json', '.gitignore', 'LICENSE'];
const SOURCE_EXTRA = ['tools/publish-release.mjs'];

function collectSourceFiles(root) {
  const out = [];
  const skipNames = new Set(['.git', 'build', 'node_modules', 'dist', '__pycache__']);
  for (const f of SOURCE_ROOT_FILES) {
    const p = path.join(root, f);
    if (fs.existsSync(p) && fs.statSync(p).isFile()) out.push(f);
  }
  for (const f of SOURCE_EXTRA) if (!out.includes(f) && fs.existsSync(path.join(root, f))) out.push(f);
  const walk = (rel) => {
    const abs = path.join(root, rel);
    let entries = [];
    try { entries = fs.readdirSync(abs, { withFileTypes: true }); } catch { return; }
    entries.sort((a, b) => a.name.localeCompare(b.name));
    for (const e of entries) {
      if (skipNames.has(e.name)) continue;
      const r = rel + '/' + e.name;
      if (e.isDirectory()) { walk(r); continue; }
      if (!e.isFile()) continue;
      if (/\.(o|obj|exe|dll|pdb|lib|a|class|pyc)$/i.test(e.name)) continue;
      if (rel === '' && !SOURCE_ROOT_FILES.includes(e.name)) continue;
      out.push(r);
    }
  };
  for (const d of SOURCE_DIRS) if (fs.existsSync(path.join(root, d))) walk(d);
  return [...new Set(out)];
}

async function createRepoIfMissing(o, token) {
  try {
    const r = await api(token, 'GET', `${API}/repos/${o.repo}`);
    return { created: false, info: r.json };
  } catch (e) {
    if (!(e instanceof ApiError) || e.status !== 404) throw e;
    if (!o.createRepo) throw new ApiError(404, `репозиторий ${o.repo} не найден (добавьте --create-repo, чтобы создать публичный)`, e.url);
    const name = o.repo.split('/')[1];
    const r = await api(token, 'POST', `${API}/user/repos`, { name, description: 'SceneForge — декларативный 3D-движок для ИИ: JSON-сцена → рендер PNG → анимации → glTF/MCP (C++17, без внешних зависимостей)', homepage: '', private: false, has_issues: true, has_wiki: false, auto_init: false });
    console.log(`создан публичный репозиторий ${r.json.full_name} (${r.json.html_url})`);
    return { created: true, info: r.json };
  }
}

async function syncSource(o, token) {
  const root = path.resolve(o.sourceDir);
  const files = collectSourceFiles(root);
  if (o.dryRun) {
    console.log(`[dry-run] исходники (${files.length} файлов) → ${o.repo}${o.branch ? '@' + o.branch : ''}${o.createRepo ? ' (репозиторий будет создан, если его нет)' : ''}`);
    for (const f of files) console.log('  ' + f);
    return { branch: o.branch || 'main', commit: null, files: files.length, dryRun: true };
  }
  const { created, info } = await createRepoIfMissing(o, token);
  let branch = o.branch || (info && info.default_branch) || 'main';
  let baseCommit = null, baseTree = null;
  const loadRef = async () => {
    try {
      const ref = await api(token, 'GET', `${API}/repos/${o.repo}/git/ref/heads/${encodeURIComponent(branch)}`);
      baseCommit = ref.json.object.sha;
      const cm = await api(token, 'GET', `${API}/repos/${o.repo}/git/commits/${baseCommit}`);
      baseTree = cm.json.tree.sha;
      return true;
    } catch (e) {
      if (e instanceof ApiError && (e.status === 404 || e.status === 409)) { baseCommit = null; baseTree = null; return false; }
      throw e;
    }
  };
  let haveRef = await loadRef();
  if (!haveRef && !o.branch) {
    // пустой репозиторий: возможно, ветка ещё называется master
    branch = branch === 'main' ? 'master' : 'main';
    haveRef = await loadRef();
    if (!haveRef) branch = branch === 'master' ? 'main' : 'master';
  }
  if (!haveRef) {
    // Git Data API отказывается создавать blobs в полностью пустом репозитории (HTTP 409 «Git Repository is empty»):
    // создаём первый файл через Contents API, дальше — обычный коммит через Git Data API.
    await api(token, 'PUT', `${API}/repos/${o.repo}/contents/README.md`, { message: o.message || 'init', content: Buffer.from('# SceneForge\n').toString('base64') });
    if (!o.branch) {
      const ri = await api(token, 'GET', `${API}/repos/${o.repo}`);
      if (ri.json && ri.json.default_branch) branch = ri.json.default_branch;
    }
    haveRef = await loadRef();
    if (!haveRef) throw new ApiError(500, `не удалось найти ветку ${branch} после инициализации репозитория`, `${API}/repos/${o.repo}/git/ref/heads/${branch}`);
  }
  console.log(`исходники: ${files.length} файлов → ${o.repo}@${branch} (${baseCommit ? 'новый коммит поверх ' + baseCommit.slice(0, 10) : 'первый коммит'})`);
  const tree = [];
  const execExts = new Set(['.sh', '.mjs', '.js', '.ps1']);
  for (const f of files) {
    const abs = path.join(root, f);
    const data = fs.readFileSync(abs);
    const mode = execExts.has(path.extname(f).toLowerCase()) ? '100755' : '100644';
    const blob = await api(token, 'POST', `${API}/repos/${o.repo}/git/blobs`, { content: data.toString('base64'), encoding: 'base64' });
    tree.push({ path: f, mode, type: 'blob', sha: blob.json.sha });
  }
  const treeBody = { tree };
  if (baseTree) treeBody.base_tree = baseTree;
  const newTree = await api(token, 'POST', `${API}/repos/${o.repo}/git/trees`, treeBody);
  const message = o.message || `SceneForge ${versionFromTag(o.tag) || projectVersion() || ''}`.trim();
  const commitBody = { message, tree: newTree.json.sha, parents: baseCommit ? [baseCommit] : [] };
  const commit = await api(token, 'POST', `${API}/repos/${o.repo}/git/commits`, commitBody);
  if (baseCommit) await api(token, 'PATCH', `${API}/repos/${o.repo}/git/refs/heads/${encodeURIComponent(branch)}`, { sha: commit.json.sha, force: true });
  else await api(token, 'POST', `${API}/repos/${o.repo}/git/refs`, { ref: `refs/heads/${branch}`, sha: commit.json.sha });
  console.log(`  коммит ${commit.json.sha.slice(0, 10)}: ${message}`);
  return { branch, commit: commit.json.sha, files: files.length };
}

async function publishRelease(o, token, branch) {
  const tag = o.tag;
  const notes = o.notesFile ? fs.readFileSync(o.notesFile, 'utf8') : o.notes;
  const name = o.name || `SceneForge ${versionFromTag(tag)}`;
  let assetPath = null, assetName = '';
  if (!o.noAsset) {
    assetPath = path.resolve(o.asset);
    if (!fs.existsSync(assetPath) || !fs.statSync(assetPath).isFile()) throw new Error(`файл ассета не найден: ${assetPath} (сначала соберите build.ps1)`);
    assetName = o.assetName || path.basename(assetPath);
    if (/setup/i.test(path.basename(assetPath))) assetName = o.assetName || 'sceneforge-setup.exe';
  }
  console.log(`релиз: тег ${tag}, имя "${name}", ассет ${assetPath ? assetName + ' (' + fs.statSync(assetPath).size + ' байт)' : '(нет)'}`);
  if (o.dryRun) return { dryRun: true, tag, name, asset: assetName };
  let rel = null;
  try {
    const ex = await api(token, 'GET', `${API}/repos/${o.repo}/releases/tags/${encodeURIComponent(tag)}`);
    rel = ex.json;
    const upd = await api(token, 'PATCH', `${API}/repos/${o.repo}/releases/${rel.id}`, { name, body: notes, draft: o.draft, prerelease: o.prerelease });
    rel = upd.json;
    console.log(`  обновлён существующий релиз #${rel.id}`);
  } catch (e) {
    if (!(e instanceof ApiError) || e.status !== 404) throw e;
    const body = { tag_name: tag, name, body: notes, draft: o.draft, prerelease: o.prerelease };
    const tgt = branch || o.branch || ((await api(token, 'GET', `${API}/repos/${o.repo}`)).json.default_branch || 'main');
    body.target_commitish = tgt;
    const cr = await api(token, 'POST', `${API}/repos/${o.repo}/releases`, body);
    rel = cr.json;
    console.log(`  создан релиз #${rel.id} (тег ${tag} → ${tgt})`);
  }
  let assetJson = null;
  if (assetPath) {
    const assets = rel.assets || (await api(token, 'GET', `${API}/repos/${o.repo}/releases/${rel.id}/assets`)).json || [];
    for (const a of assets) {
      if (a.name === assetName) {
        await api(token, 'DELETE', `${API}/repos/${o.repo}/releases/assets/${a.id}`);
        console.log(`  удалён прежний ассет ${assetName} (#${a.id})`);
      }
    }
    const data = fs.readFileSync(assetPath);
    const up = await api(token, 'POST', `${UPLOADS}/repos/${o.repo}/releases/${rel.id}/assets?name=${encodeURIComponent(assetName)}`, undefined,
      { 'Content-Type': 'application/octet-stream', 'Content-Length': String(data.length) }, data);
    assetJson = up.json;
    console.log(`  загружен ассет ${assetJson.name}: ${assetJson.size} байт, digest=${assetJson.digest || '(нет)'}`);
    console.log(`  ссылка: ${assetJson.browser_download_url}`);
  }
  return {
    releaseId: rel.id, htmlUrl: rel.html_url, tag, name, draft: !!rel.draft, prerelease: !!rel.prerelease,
    asset: assetJson ? { id: assetJson.id, name: assetJson.name, size: assetJson.size, digest: assetJson.digest || null, url: assetJson.browser_download_url } : null,
  };
}

async function main() {
  const o = parseArgs(process.argv.slice(2));
  if (o.help) { usage(); return 0; }
  if (!o.tag) { console.error('publish-release: нужен --tag vX.Y.Z (см. --help)'); return 2; }
  if (!/^[A-Za-z0-9._-]+$/.test(o.tag)) { console.error(`publish-release: недопустимый тег '${o.tag}'`); return 2; }
  if (!/^[A-Za-z0-9_.-]+\/[A-Za-z0-9_.-]+$/.test(o.repo)) { console.error(`publish-release: --repo должен быть вида owner/repo`); return 2; }
  const tagVer = versionFromTag(o.tag), curVer = projectVersion();
  if (curVer && tagVer !== curVer && !o.allowVersionMismatch) {
    console.error(`publish-release: версия тега (${tagVer || '?'}) не совпадает с SF_VERSION в src/version.hpp (${curVer}).`);
    console.error(`  Обновите версию в src/version.hpp и пересоберите сетап, либо добавьте --allow-version-mismatch.`);
    return 1;
  }
  const token = readToken(o);
  if (!token && !o.dryRun) {
    console.error('publish-release: нужен токен GitHub: env GITHUB_TOKEN, или --token-file <file>, или --token <token>.');
    console.error('  Токену нужны права repo (classic PAT; для --create-repo — ещё и создание репозиториев).');
    return 1;
  }
  if (o.dryRun) {
    console.log(`[dry-run] репозиторий ${o.repo}, тег ${o.tag}, версия проекта ${curVer}`);
    if (o.syncSource) await syncSource(o, '');
    const plan = await publishRelease(o, '', o.branch);
    console.log('[dry-run] ' + JSON.stringify(plan));
    return 0;
  }
  let branch = o.branch;
  if (o.syncSource) {
    const s = await syncSource(o, token);
    branch = s.branch;
  }
  const result = await publishRelease(o, token, branch);
  console.log('Готово: ' + result.htmlUrl);
  console.log(JSON.stringify(result, null, 2));
  return 0;
}

main().then((code) => { process.exitCode = code; }).catch((e) => {
  if (e instanceof ApiError) {
    console.error(`publish-release: ошибка ${e.url || ''}`.trim());
    console.error('  ' + e.message);
    if (e.status === 401) console.error('  Токен недействителен или истёк.');
    if (e.status === 403) console.error('  Проверьте права токена (repo; для --create-repo — создание репозиториев) или лимит GitHub API.');
    if (e.status === 404) console.error('  Проверьте --repo owner/repo и права токена (для приватного репозитория нужен доступ).');
  } else {
    console.error('publish-release: ' + (e && e.message ? e.message : e));
  }
  process.exitCode = 1;
});
