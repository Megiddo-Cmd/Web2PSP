#!/usr/bin/env node
'use strict';

const fs = require('fs');
const path = require('path');

function fail(message) {
  console.error('[Web2PSP precompile] ERROR: ' + message);
  process.exit(2);
}

const project = path.resolve(process.argv[2] || '');
const output = path.resolve(process.argv[3] || '');
const includeServer = process.argv[4] === 'yes';
const toolRoot = path.resolve(process.env.WEB2PSP_PRECOMPILER_MODULES || path.join(project, 'node_modules'));
if (!process.argv[2] || !process.argv[3] || !fs.existsSync(path.join(project, 'index.html'))) {
  fail('Usage: precompile_project.js PROJECT_DIR OUTPUT_DIR [yes|no]');
}
let esbuild, babel, presetEnv;
try {
  esbuild = require(path.join(toolRoot, 'esbuild'));
  babel = require(path.join(toolRoot, '@babel', 'core'));
  presetEnv = require(path.join(toolRoot, '@babel', 'preset-env'));
} catch (error) {
  fail('Trusted build tools are unavailable. For a local build without WEB2PSP_PRECOMPILER_MODULES, install esbuild, @babel/core, and @babel/preset-env in the project root. (' + error.message + ')');
}

const excluded = new Set(['.git', 'node_modules', 'output', '.venv', 'venv', '__pycache__']);
function copyTree(source, destination, relative) {
  fs.mkdirSync(destination, { recursive: true });
  for (const entry of fs.readdirSync(source, { withFileTypes: true })) {
    const rel = path.join(relative, entry.name);
    if (excluded.has(entry.name) || (!includeServer && rel.split(path.sep)[0] === 'server')) continue;
    const from = path.join(source, entry.name);
    const to = path.join(destination, entry.name);
    if (entry.isSymbolicLink()) continue;
    if (entry.isDirectory()) copyTree(from, to, rel);
    else if (entry.isFile()) fs.copyFileSync(from, to);
  }
}

function htmlFiles(dir, relative) {
  let result = [];
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const rel = path.join(relative, entry.name);
    if (excluded.has(entry.name) || rel.split(path.sep)[0] === 'server') continue;
    const abs = path.join(dir, entry.name);
    if (entry.isDirectory()) result = result.concat(htmlFiles(abs, rel));
    else if (entry.isFile() && /\.html?$/i.test(entry.name)) result.push({ abs, rel });
  }
  return result;
}

function isWithin(parent, candidate) {
  const rel = path.relative(parent, candidate);
  return rel === '' || (!rel.startsWith('..' + path.sep) && rel !== '..' && !path.isAbsolute(rel));
}

async function main() {
  fs.rmSync(output, { recursive: true, force: true });
  copyTree(project, output, '');
  const compiled = new Map();
  let serial = 0;
  const htmls = htmlFiles(project, '');
  for (const file of htmls) {
    let html = fs.readFileSync(file.abs, 'utf8');
    const scriptRe = /<script\b([^>]*)>([\s\S]*?)<\/script\s*>/gi;
    let rewritten = '';
    let last = 0;
    let match;
    while ((match = scriptRe.exec(html))) {
      rewritten += html.slice(last, match.index);
      let attrs = match[1];
      const body = match[2];
      const srcMatch = attrs.match(/\bsrc\s*=\s*(["'])(.*?)\1/i);
      if (srcMatch) {
        const src = srcMatch[2].replace(/&amp;/g, '&');
        if (/^(?:https?:)?\/\//i.test(src) || /^(?:data|javascript):/i.test(src)) {
          fail('Remote/data script is not supported; install the dependency locally and reference a local entry: ' + src);
        }
        const cleanSrc = src.split(/[?#]/, 1)[0];
        const source = path.resolve(project, path.dirname(file.rel), cleanSrc);
        if (!isWithin(project, source) || !fs.existsSync(source) || !fs.statSync(source).isFile()) {
          fail('Local script not found or outside project root: ' + src + ' (in ' + file.rel + ')');
        }
        const sourceRel = path.relative(project, source).split(path.sep).join('/');
        if (sourceRel.startsWith('server/')) {
          fail('server/ files are packaged as inert data and cannot be executed by the PSP runtime: ' + src);
        }
        if (!/\.(?:js|mjs|cjs)$/i.test(source)) {
          fail('Only local JavaScript script entries can be precompiled: ' + src);
        }
        if (!compiled.has(source)) {
          const built = await esbuild.build({
            entryPoints: [source], bundle: true, write: false,
            format: 'iife', platform: 'browser', target: 'esnext',
            logLevel: 'silent', legalComments: 'none'
          });
          const bundled = built.outputFiles[0].text;
          const transformed = babel.transformSync(bundled, {
            filename: path.basename(source),
            babelrc: false, configFile: false,
            presets: [[presetEnv, { targets: { ie: '11' }, modules: false }]],
            sourceType: 'script', comments: true, compact: false
          });
          if (/\bregeneratorRuntime\b/.test(transformed.code)) {
            fail('Async/generator syntax needs a runtime polyfill that Web2PSP does not provide: ' + sourceRel);
          }
          const relOut = path.join('_web2psp_precompiled', String(serial++) + '-' + path.basename(source).replace(/[^A-Za-z0-9_.-]/g, '_'));
          const outFile = path.join(output, relOut);
          fs.mkdirSync(path.dirname(outFile), { recursive: true });
          fs.writeFileSync(outFile, transformed.code, 'utf8');
          compiled.set(source, relOut.split(path.sep).join('/'));
        }
        const relFromHtml = path.posix.relative(path.posix.dirname(file.rel.split(path.sep).join('/')), compiled.get(source));
        attrs = attrs.replace(srcMatch[0], 'src="' + (relFromHtml || path.posix.basename(compiled.get(source))) + '"');
        attrs = attrs.replace(/\s+type\s*=\s*(["'])module\1/i, ' type="text/javascript"');
        rewritten += '<script' + attrs + '>' + body + '</script>';
      } else {
        if (/\btype\s*=\s*(["'])module\1/i.test(attrs) && /\b(?:import|export)\b/.test(body)) {
          fail('Inline ES modules are unsupported; move the module to a local .js file with src= so dependencies can be bundled.');
        }
        const transformed = babel.transformSync(body, {
          filename: file.rel + '.inline.js',
          babelrc: false, configFile: false,
          presets: [[presetEnv, { targets: { ie: '11' }, modules: false }]],
          sourceType: 'script', comments: true, compact: false
        });
        if (/\bregeneratorRuntime\b/.test(transformed.code)) {
          fail('Async/generator syntax needs a runtime polyfill that Web2PSP does not provide: ' + file.rel);
        }
        attrs = attrs.replace(/\s+type\s*=\s*(["'])module\1/i, ' type="text/javascript"');
        rewritten += '<script' + attrs + '>' + transformed.code + '</script>';
      }
      last = scriptRe.lastIndex;
    }
    rewritten += html.slice(last);
    const staged = path.join(output, file.rel);
    fs.mkdirSync(path.dirname(staged), { recursive: true });
    fs.writeFileSync(staged, rewritten, 'utf8');
  }
  console.log('[Web2PSP precompile] Bundled and transpiled ' + compiled.size + ' external script entries; local node_modules are build-time inputs, not copied into EBOOT.');
  console.log('[Web2PSP precompile] Staged project: ' + output + (includeServer ? ' (server/ files included as inert EBOOT data)' : ' (server/ excluded)'));
}

main().catch((error) => fail(error && error.message ? error.message : String(error)));
