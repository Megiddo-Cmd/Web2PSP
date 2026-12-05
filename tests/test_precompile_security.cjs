'use strict';

const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { spawnSync } = require('node:child_process');

const root = path.resolve(__dirname, '..');
const toolRoot = process.env.WEB2PSP_PRECOMPILER_MODULES || path.join(root, 'worker', 'node_modules');
if (!fs.existsSync(path.join(toolRoot, 'esbuild'))) {
  console.log('Precompiler security tests skipped: worker tool dependencies are not installed.');
  process.exit(0);
}

const temp = fs.mkdtempSync(path.join(os.tmpdir(), 'web2psp-precompile-test-'));
function makeProject(name, html, mainSource) {
  const project = path.join(temp, name);
  fs.mkdirSync(path.join(project, 'node_modules', 'local-only-package'), { recursive: true });
  fs.mkdirSync(path.join(project, 'server'), { recursive: true });
  fs.writeFileSync(path.join(project, 'index.html'), html);
  fs.writeFileSync(path.join(project, 'main.js'), mainSource || "import { value } from 'local-only-package'; window.__BUNDLED_VALUE__ = value;\n");
  fs.writeFileSync(path.join(project, 'node_modules', 'local-only-package', 'index.js'), "export const value = 'BUNDLED_NOT_EXECUTED'; window.__UNTRUSTED_TOP_LEVEL__ = true;\n");
  fs.writeFileSync(path.join(project, 'server', 'main.js'), 'window.__SERVER_CODE__ = true;\n');
  fs.writeFileSync(path.join(project, 'package.json'), JSON.stringify({ scripts: { preinstall: `node -e \"require('fs').writeFileSync(${JSON.stringify(path.join(temp, 'npm-script-ran'))}, 'bad')\"` } }));
  fs.writeFileSync(path.join(project, '.babelrc.js'), `require('fs').writeFileSync(${JSON.stringify(path.join(temp, 'babel-config-ran'))}, 'bad'); module.exports = {};\n`);
  return project;
}

function run(project, output) {
  return spawnSync(process.execPath, [path.join(root, 'scripts', 'precompile_project.js'), project, output, 'no'], {
    encoding: 'utf8',
    env: { ...process.env, WEB2PSP_PRECOMPILER_MODULES: toolRoot },
  });
}

try {
  const project = makeProject('ok', '<!doctype html><script src="main.js"></script>', undefined);
  const output = path.join(temp, 'out');
  const result = run(project, output);
  assert.equal(result.status, 0, result.stderr);
  assert.ok(fs.existsSync(path.join(output, 'index.html')));
  assert.ok(!fs.existsSync(path.join(output, 'node_modules')));
  assert.ok(!fs.existsSync(path.join(output, 'server')));
  const compiledDir = path.join(output, '_web2psp_precompiled');
  const compiledFiles = fs.readdirSync(compiledDir);
  assert.equal(compiledFiles.length, 1);
  const compiled = fs.readFileSync(path.join(compiledDir, compiledFiles[0]), 'utf8');
  assert.match(compiled, /BUNDLED_NOT_EXECUTED/);
  assert.ok(!fs.existsSync(path.join(temp, 'npm-script-ran')));
  assert.ok(!fs.existsSync(path.join(temp, 'babel-config-ran')));

  const remote = makeProject('remote', '<script src="https://cdn.example.invalid/lib.js"></script>', 'window.ok = true;');
  const remoteResult = run(remote, path.join(temp, 'remote-out'));
  assert.equal(remoteResult.status, 2);
  assert.match(remoteResult.stderr, /Remote\/data script is not supported/);

  const server = makeProject('server-entry', '<script src="server/main.js"></script>', 'window.ok = true;');
  const serverResult = run(server, path.join(temp, 'server-out'));
  assert.equal(serverResult.status, 2);
  assert.match(serverResult.stderr, /server\/ files are packaged as inert data/);
  console.log('Precompiler security regression tests passed.');
} finally {
  fs.rmSync(temp, { recursive: true, force: true });
}
