#!/usr/bin/env node
// The simulator's Workshop (KEROSENE_SIM_WORKSHOP): kerosene.gg at several moments, made with the real publish tool.
//   node tests/sim/workshop_fixture.mjs <dir>
// writes <dir>/PUBLIC_KEY and these webs (each <web>/kerosene.gg/workshop/v1/, as net.cpp's simulator reads it):
//   web1        catalog 1: the theme test.neon-nights 1.0.0 and the addon test.hello-addon 1.0.0
//   web2        catalog 2: the theme 1.1.0 (its .ini changed, a new picture) and the addon 1.1.0
//   web3        catalog 3: the addon taken off the Workshop (every version)
//   web4        catalog 4: a library and an addon that needs it (KEROSENE_ADDON_REQUIRES)
//   old         catalog 1 again, served after 2 was seen: must be refused
//   badsig      catalog 2 with one byte of index.json changed: the signature fails
//   badfile     catalog 1 with the theme's .ini changed on the server: its hash fails
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { png, dll, folder } from '../../tools/workshop/fixtures.mjs';

const dir = path.resolve(process.argv[2] || fail('usage: workshop_fixture.mjs <dir>'));
function fail(m) { console.error(m); process.exit(1); }
const KWS = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../tools/workshop/kws.mjs');
const kws = (...a) => execFileSync(process.execPath, [KWS, ...a], { encoding: 'utf8' });
const web = (n) => path.join(dir, n, 'kerosene.gg', 'workshop', 'v1');

fs.rmSync(dir, { recursive: true, force: true });
fs.mkdirSync(dir, { recursive: true });
const key = path.join(dir, 'key.pem'), store = path.join(dir, 'store'), up = path.join(dir, 'up');
const pub = /Public key: ([0-9a-f]{64})/.exec(kws('keygen', '--out', key, '--no-source'))[1];
fs.writeFileSync(path.join(dir, 'PUBLIC_KEY'), pub);
kws('init', store);

const themeMeta = { id: 'test.neon-nights', type: 'theme', name: 'Neon Nights', author: 'Tester', summary: 'Pink and blue, after dark.',
  description: 'A test theme.', tags: ['dark', 'neon'], thumbnail: 'thumb.png' };
const addonMeta = { id: 'test.hello-addon', type: 'addon', name: 'Hello Addon', author: 'Tester', summary: 'Says hello.' };
const theme = (version, ini, rgb) => folder(path.join(up, `theme-${version}`), {
  'workshop.json': JSON.stringify({ ...themeMeta, version, changelog: `Version ${version}.` }),
  'neon.ini': ini, 'img/banner.png': png(64, 16, rgb), 'thumb.png': png(160, 90, rgb),
});
const addon = (version) => folder(path.join(up, `addon-${version}`), {
  'workshop.json': JSON.stringify({ ...addonMeta, version }),
  'Hello.asi': dll({ manifest: { id: addonMeta.id, name: addonMeta.name, version, api: 3 } }),
  'Kerosene/addons/test.hello-addon/vehicles.txt': `Hello ${version}|buffalo\n`,
  'Kerosene/addons/test.hello-addon/settings.ini': `Speed=1\nVersion=${version}\n`,
  'README.md': '# Hello Addon\n',
});
const publish = (name) => { kws('publish', store, '--key', key, '--out', web(name)); };

kws('add', store, theme('1.0.0', 'name = Neon Nights\nbase = Neon Pink\nbanner_image = img/banner.png\n', [255, 62, 165]));
kws('add', store, addon('1.0.0'));
kws('review', store, addonMeta.id, '1.0.0', '--approve', '--without-scan');
kws('feature', store, themeMeta.id, 'on');
publish('web1');
fs.cpSync(path.join(dir, 'web1'), path.join(dir, 'old'), { recursive: true });
fs.cpSync(path.join(dir, 'web1'), path.join(dir, 'badfile'), { recursive: true });
{
  const cat = JSON.parse(fs.readFileSync(path.join(web('badfile'), 'index.json'), 'utf8'));
  const ini = cat.items.find((i) => i.id === themeMeta.id).files.find((f) => f.path === 'neon.ini');
  const p = path.join(web('badfile'), 'files', ini.sha256);
  fs.writeFileSync(p, fs.readFileSync(p, 'utf8').replace('Neon Pink', 'Neon Punk'));  // same size, other bytes
}
kws('add', store, theme('1.1.0', 'name = Neon Nights\nbase = Ocean Cyan\nbanner_image = img/banner.png\n', [46, 230, 255]));
kws('add', store, addon('1.1.0'));
kws('review', store, addonMeta.id, '1.1.0', '--approve', '--without-scan');
publish('web2');
fs.cpSync(path.join(dir, 'web2'), path.join(dir, 'badsig'), { recursive: true });
{
  const p = path.join(web('badsig'), 'index.json');
  fs.writeFileSync(p, fs.readFileSync(p, 'utf8').replace('Pink and blue', 'Pink and blew'));
}
kws('revoke', store, addonMeta.id, '*', '--reason', 'Testing revocation');
publish('web3');
// web4 (addon API 1.3): a library, and an addon that needs it ("test.lib-addon >= 1.0"): installing the one brings the other
const lib = folder(path.join(up, 'lib-1.0.0'), {
  'workshop.json': JSON.stringify({ id: 'test.lib-addon', type: 'addon', name: 'Lib Addon', author: 'Tester', summary: 'A library.', version: '1.0.0' }),
  'Lib.asi': dll({ manifest: { id: 'test.lib-addon', name: 'Lib Addon', version: '1.0.0', api: 3 } }),
});
const needsReq = ['kerosene >= 0.13.5', 'test.lib-addon >= 1.0', '? test.optional-thing', '! test.old-rival'];
const needs = (reqs, v) => folder(path.join(up, `needs-${v}`), {
  'workshop.json': JSON.stringify({ id: 'test.needs-lib', type: 'addon', name: 'Needs Lib', author: 'Tester', summary: 'Needs the library.', version: v }),
  'NeedsLib.asi': dll({ manifest: { id: 'test.needs-lib', name: 'Needs Lib', version: v, api: 3 }, requires: reqs }),
});
let refused = '';
try {  // kws refuses a requirement line Kerosene couldn't read (its message to stderr, kept here)
  execFileSync(process.execPath, [KWS, 'add', store, needs(['test.lib-addon >= banana'], '0.9.0')], { encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] });
} catch (e) { refused = String(e.stderr || e.message); }
if (!/KEROSENE_ADDON_REQUIRES "test.lib-addon >= banana": "banana" isn't a version/.test(refused)) fail(`kws took a requirement it can't read: ${refused}`);
kws('add', store, lib);
kws('review', store, 'test.lib-addon', '1.0.0', '--approve', '--without-scan');
kws('add', store, needs(needsReq, '1.0.0'));
kws('review', store, 'test.needs-lib', '1.0.0', '--approve', '--without-scan');
publish('web4');
{
  const cat = JSON.parse(fs.readFileSync(path.join(web('web4'), 'index.json'), 'utf8'));
  const it = cat.items.find((i) => i.id === 'test.needs-lib');
  if (JSON.stringify(it?.requires) !== JSON.stringify(needsReq)) fail(`web4's catalog doesn't carry the requirements: ${JSON.stringify(it?.requires)}`);
}
console.log(`workshop fixture in ${dir} (key ${pub.slice(0, 16)}...)`);
