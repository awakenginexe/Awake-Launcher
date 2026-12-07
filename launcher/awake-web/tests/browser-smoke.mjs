import { createServer } from 'node:http';
import { readFile, mkdir } from 'node:fs/promises';
import { resolve, extname } from 'node:path';
import { createRequire } from 'node:module';
import assert from 'node:assert/strict';

const require = createRequire(import.meta.url);
const { chromium } = require(process.env.AWAKE_TEST_PLAYWRIGHT || 'playwright');
// Only this test server supplies a fixture transport. Production uses Qt and live provider APIs.
const fixture = `(() => {
  const options = new URLSearchParams(location.search);
  if (options.has('disconnected')) return;
  const signal = () => ({ listeners: [], connect(fn) { this.listeners.push(fn); }, disconnect(fn) { this.listeners = this.listeners.filter(item => item !== fn); }, emit(...args) { this.listeners.forEach(fn => fn(...args)); } });
  const count = Number(options.get('count') ?? 50);
  const state = { instances: Array.from({length: count}, (_, i) => ({id: 'fixture-' + i, name: 'Test fixture ' + String(i).padStart(2, '0'), group: i % 2 ? 'Test group' : '', minecraftVersion: '1.21.1', loader: '', loaderVersion: '', iconUrl: '', pinned: false, canLaunch: true, running: false, broken: false, lastLaunch: 0, totalTimePlayed: 0})), selectedId: count ? 'fixture-0' : '', locale: options.get('locale') || 'en_US', reducedMotion: false, compact: false, sortMode: 'Name', accountName: '' };
  state.totalMemoryMb = Number(options.get('ram') || 32768);
  state.deletion = {active:options.has('deleting'),id:'fixture-0',name:'Deleting fixture instance'};
  state.launcherSettings = {maxMem:8192,minMem:512,jvmPreset:'balanced',jvmArgs:'',version:'0.5.0'};
  state.updates = {status: options.get('updateStatus') || 'idle', currentVersion:'0.3.0', latestVersion:'0.5.0', notes:'Browser test fixture: improved launcher updates. <script>window.__unsafeNotes = true</script>', error:'Network error fixture', automatic:true, canInstall:!options.has('portable'), progress:43, portable:options.has('portable'), presentation:options.has('updates') ? 1 : 0, setupUrl:'https://github.com/awakenginexe/Awake-Launcher/releases/download/v0.5.0/Awake-Launcher-v0.5.0-Windows-x64-Setup.exe', portableUrl:'https://github.com/awakenginexe/Awake-Launcher/releases/download/v0.5.0/Awake-Launcher-v0.5.0-Windows-x64.zip', releaseUrl:'https://github.com/awakenginexe/Awake-Launcher/releases/tag/v0.5.0'};
  const host = {
    openUpdateDownload(kind, cb) { window.__nativeTest.calls.push(['openUpdateDownload',kind]); cb({ok:true}); },
    setAutomaticUpdates(enabled, cb) { state.updates.automatic = enabled; this.stateChanged.emit(structuredClone(state)); cb({ok:true}); },
    acknowledgeUpdateNotification(cb) { window.__nativeTest.calls.push(['acknowledgeUpdateNotification']); cb({ok:true}); },
    gpuSettings(request, cb) {
      const result = {ok:true,supported:true,mode:state.gpuMode || 'automatic',devices:[{name:'NVIDIA GeForce RTX 3070 Ti'},{name:'Intel UHD Graphics 770'}].slice(0,Number(options.get('gpuCount') || 2)),powerSavingName:'Intel UHD Graphics 770',highPerformanceName:'NVIDIA GeForce RTX 3070 Ti'};
      if (typeof request === 'function') request(result);
      else { window.__nativeTest.calls.push(['gpuSettings',request]); cb({ok:true}); queueMicrotask(() => { state.gpuReady=true; this.catalogFinished.emit(request,result); }); }
    },
    setGpuPreference(mode, cb) { if (state.failGpuSave) { cb({ok:false,error:'GPU save failure fixture'}); return; } state.gpuMode = mode; state.gpuSeen = true; window.__nativeTest.calls.push(['setGpuPreference',mode]); this.gpuSettings(cb); },
    openGpuSettings(cb) { window.__nativeTest.calls.push(['openGpuSettings']); cb({ok:true}); },
    javaSettings(id, cb) { window.__nativeTest.calls.push(['javaSettings',id]); cb(structuredClone(id ? window.__nativeTest.instanceJava : window.__nativeTest.globalJava)); },
    setJavaProfile(id, profile, cb) {
      window.__nativeTest.calls.push(['setJavaProfile', id, profile]);
      const data = id ? window.__nativeTest.instanceJava : window.__nativeTest.globalJava;
      data.profile = profile === 'inherit' ? window.__nativeTest.globalJava.profile : profile; data.inherited = profile === 'inherit';
      cb(structuredClone(data));
    },
    browseJava(request, id, cb) {
      window.__nativeTest.calls.push(['browseJava', id]); cb({ok:true});
      const data = id ? window.__nativeTest.instanceJava : window.__nativeTest.globalJava;
      data.profile = 'custom'; data.inherited = false; data.path = 'C:/fixture-java/bin/javaw.exe'; data.version = '21';
      this.catalogFinished.emit(request, structuredClone(data));
    },
    stateChanged: signal(), artworkChanged: signal(), operationFailed: signal(), catalogFinished: signal(), editorChanged: signal(), editorRequested: signal(), accountsRequested: signal(),
    instanceDetails(id, section, cb) {
      window.__nativeTest.calls.push(['instanceDetails', id, section]);
      const editor = window.__nativeTest.editor;
      if (editor.failSection === section) { cb({ok:false,error:'Fixture editor read failed'}); return; }
      const deliver = () => cb({ok:true, name:'Test fixture', section, pack:section === 'versions' ? editor.pack : undefined, running:Boolean(editor.running) || section === 'log', rows:section === 'mods' ? editor.mods : section === 'versions' ? [{id:'minecraft',name:'Minecraft',detail:'1.21.1'}] : [], text:section === 'notes' ? editor.notes : section === 'log' ? editor.log : '', settings:section === 'settings' ? editor.settings : undefined,jvmConfig:{local:editor.localJvm || {jvmPreset:'custom',jvmArgs:''},global:{jvmPreset:state.launcherSettings.jvmPreset,jvmArgs:state.launcherSettings.jvmArgs}}});
      if (editor.holdSection === section) (editor.pending ??= []).push(deliver);
      else deliver();
    },
    instanceCommand(id, command, payload, cb) {
      window.__nativeTest.calls.push(['instanceCommand', id, command, payload]);
      const editor = window.__nativeTest.editor;
      if (command === 'saveSettings' && editor.saveFailure) { cb(editor.saveFailure); return; }
      if (command === 'saveNotes') editor.notes = payload;
      if (command === 'saveSettings') {
        if (!payload.useGlobalJvmArgs) editor.localJvm = {jvmPreset:payload.jvmPreset,jvmArgs:payload.jvmArgs};
        editor.settings = payload.useGlobalJvmArgs ? {...payload,jvmPreset:state.launcherSettings.jvmPreset,jvmArgs:state.launcherSettings.jvmArgs} : payload;
      }
      if (command === 'toggleMod') editor.mods.find(row => row.id === payload.id).enabled = payload.enabled;
      if (command === 'removeFile') editor.mods = editor.mods.filter(row => row.id !== payload.id);
      if (command === 'clearLog') editor.log = '';
      cb({ok:true});
    },
    snapshot(cb) { cb(structuredClone(state)); },
    frontendReady(cb) { this.artworkChanged.emit(state.selectedId, '', ''); cb(); },
    selectInstance(id, cb) { state.selectedId = id; this.stateChanged.emit(structuredClone(state)); this.artworkChanged.emit(id, '', ''); cb({ok:true}); },
    launchInstance(id, cb) { if (options.has('gpuDiscovery') && !state.gpuReady && !state.gpuSeen) { cb({ok:true,gpuDiscoveryRequired:true}); return; } if (options.has('gpuPrompt') && !state.gpuSeen && Number(options.get('gpuCount') || 2) > 1) { this.gpuSettings(gpuSettings => cb({ok:true,gpuChoiceRequired:true,gpuSettings})); return; } window.__nativeTest.calls.push(['launch', id]); cb({ok:true}); },
    invokeAction(action, id, cb) { window.__nativeTest.calls.push([action, id]); if (action === 'checkForUpdates') { state.updates.presentation++; state.updates.status = 'checking'; this.stateChanged.emit(structuredClone(state)); setTimeout(() => {state.updates.status = 'upToDate'; this.stateChanged.emit(structuredClone(state));}, 200); } cb({ok:true}); },
    setPreference(key, value, cb) {
      window.__nativeTest.calls.push(['preference', key, value]);
      if (key === 'pin') state.instances.find(i => i.id === value.id).pinned = value.pinned;
      else if (key === 'language') state.locale = value;
      else if (key === 'maxMem' || key === 'minMem' || key === 'jvmArgs' || key === 'jvmPreset') state.launcherSettings[key] = value;
      else state[key] = value;
      this.stateChanged.emit(structuredClone(state)); cb({ok:true});
    },
    minecraftVersions(id, cb) { cb({ok:true}); this.catalogFinished.emit(id, {ok:true, minecraftVersions:[{version:'1.21.1',released:'2024-08-08',type:'release',recommended:true}]}); },
    searchPacks(id, provider, query, offset, cb) {
      window.__nativeTest.calls.push(['searchPacks', provider, query, offset]); cb({ok:true});
      setTimeout(() => this.catalogFinished.emit(id, query === 'fail' ? {ok:false,error:'Test provider unavailable'} : {ok:true,hasMore:offset === 0,packs:query === 'empty' ? [] : [{id:provider + '-' + offset,name:provider + ' API fixture ' + offset,author:'Test API',description:'Fixture for real bridge wiring',downloads:'42',icon:'',minecraft:'1.21.1',loader:'Fabric'}]}), query === 'slow' ? 1000 : 20);
    },
    packVersions(id, provider, packId, cb) { cb({ok:true}); this.catalogFinished.emit(id, {ok:true,versions:[{id:'release-123',name:'Actual API release',minecraft:'1.21.1',loader:'Fabric'}]}); },
    instancePackVersions(request, id, cb) { cb({ok:true}); this.catalogFinished.emit(request, {ok:true,versions:[{id:'release-456',name:'New pack release',minecraft:'1.21.1',loader:'Fabric'},{id:'release-123',name:'Actual API release',minecraft:'1.21.1',loader:'Fabric'}]}); },
    updateInstancePack(id, versionId, cb) {
      window.__nativeTest.calls.push(['updateInstancePack', id, versionId]);
      window.__nativeTest.pendingPackUpdate = {id, versionId};
      cb({ok:true,confirmation:{instanceName:'Test fixture 00',versionName:'New pack release',warning:'Changing pack versions can replace pack files and may make worlds incompatible. Create a backup of this instance first.'}});
    },
    confirmInstancePackUpdate(confirmed, cb) {
      window.__nativeTest.calls.push(['confirmInstancePackUpdate', confirmed]);
      const pending = window.__nativeTest.pendingPackUpdate;
      window.__nativeTest.pendingPackUpdate = null;
      if (confirmed) {
        window.__nativeTest.editor.pack.versionId = pending.versionId;
        this.editorChanged.emit(pending.id, 'versions');
      }
      cb({ok:true});
    },
    linkInstancePack(request, id, provider, packId, versionId, cb) {
      window.__nativeTest.calls.push(['linkInstancePack', id, provider, packId, versionId]); cb({ok:true});
      if (window.__nativeTest.failPackLink) { this.catalogFinished.emit(request, {ok:false,error:'Wrong installed release fixture'}); return; }
      window.__nativeTest.editor.pack = {provider,name:'Linked pack fixture',versionId,versionName:'Actual API release',reminders:true,skippedVersion:'',requiresLink:false};
      this.catalogFinished.emit(request, {ok:true});
    },
    modSearch(id, instance, provider, query, sort, offset, cb) {
      window.__nativeTest.calls.push(['modSearch', id, instance, provider, query, sort, offset]); cb({ok:true});
      setTimeout(() => this.catalogFinished.emit(id, {ok:true,mods:[{id:provider + '-project',provider,name:provider + ' fixture mod',author:'Test author',description:'Provider result fixture',icon:'',website:'https://modrinth.com/mod/fixture'}],hasMore:false,minecraft:'1.21.1',loader:'fabric',sorts:[{id:'downloads',name:'Downloads'}]}), 10);
    },
    modVersions(id, instance, provider, project, cb) {
      window.__nativeTest.calls.push(['modVersions', id, instance, provider, project]); cb({ok:true});
      this.catalogFinished.emit(id, {ok:true,project:{id:project,provider,name:provider + ' fixture mod',author:'Test author',description:'Provider result fixture',icon:'',website:''},versions:[{id:provider + '-version',name:'1.0 ' + provider,minecraft:'1.21.1',loader:'fabric',type:'release',date:'2026-10-01',filename:provider + '-fixture.jar'}],minecraft:'1.21.1',loader:'fabric'});
    },
    modPrepare(id, instance, selections, cb) {
      const review = 'review-' + (window.__nativeTest.modReviews.length + 1);
      window.__nativeTest.calls.push(['modPrepare', id, instance, structuredClone(selections), review]); cb({ok:true});
      window.__nativeTest.modReviews.push({id:review,selections:structuredClone(selections)});
      const items = selections.map((item, index) => ({...item,name:item.provider + ' fixture mod',filename:item.provider + '-fixture.jar',version:'1.0 ' + item.provider,type:'release',requiredBy:[],dependency:false,maybeInstalled:false}));
      if (selections.some(item => item.provider === 'modrinth')) items.push({provider:'modrinth',projectId:'required-library',versionId:'dependency-version',name:'Required library',filename:'required-library.jar',version:'2.0',type:'release',requiredBy:['modrinth fixture mod'],dependency:true,maybeInstalled:false});
      this.catalogFinished.emit(id, {ok:true,reviewId:review,items,warnings:[]});
    },
    modInstall(id, instance, reviewId, cb) {
      window.__nativeTest.calls.push(['modInstall', id, instance, reviewId]); cb({ok:true});
      if (window.__nativeTest.earlyInstallFailure) {
        window.__nativeTest.earlyInstallFailure = false;
        setTimeout(() => this.catalogFinished.emit(id, {ok:false,error:'Review again'}), 10);
        return;
      }
      window.__nativeTest.modActive = {id,reviewId,selections:window.__nativeTest.modReviews.find(review => review.id === reviewId)?.selections || []};
      this.modProgress.emit(id, {current:1,total:3,status:'Downloading fixture mod'});
    },
    modCancel(id, cb) {
      window.__nativeTest.calls.push(['modCancel', id]); cb({ok:true});
      const active = window.__nativeTest.modActive;
      if (active?.id !== id) return;
      const [completed, ...remaining] = active.selections;
      setTimeout(() => {
        this.catalogFinished.emit(id, {ok:false,canceled:true,installed:completed ? [{...completed,name:completed.provider + ' fixture mod'}] : [],failed:remaining.map(item => ({...item,name:item.provider + ' fixture mod',error:'Canceled before download completed'})),warnings:[],error:'Canceled by user'});
        window.__nativeTest.modActive = null;
      }, 10);
    },
    localInstances(id, source, browse, cb) {
      window.__nativeTest.calls.push(['localInstances', source, browse]); cb({ok:true});
      if (window.__nativeTest.failLocalScan) { this.catalogFinished.emit(id, {ok:false,error:'Local scan failure fixture'}); return; }
      const names = {curseforge:'CurseForge',atlauncher:'ATLauncher',prism:'Prism / MultiMC',multimc:'Prism / MultiMC',ftb:'FTB App',custom:'ATLauncher',auto:'ATLauncher'};
      this.catalogFinished.emit(id, window.__nativeTest.cancelLocalBrowse ? {ok:true,canceled:true} : {ok:true,localInstances:[
        {id:'local-fixture',name:'Local pack fixture',path:'C:/portable/Instances/MyPack',source:names[source],minecraft:'1.21.1',loader:'net.neoforged',loaderVersion:'21.1.248',error:''},
        {id:'invalid-local',name:'Broken metadata fixture',path:'C:/portable/Instances/Broken',source:names[source],minecraft:'',loader:'',loaderVersion:'',error:'Missing Minecraft version fixture'}]});
    },
    browseArchive(id, cb) { cb({ok:true}); this.catalogFinished.emit(id, {ok:true,archiveUrl:'file:///C:/test/fixture.mrpack',fileName:'fixture.mrpack'}); }
  };
  host.modProgress = signal();
  window.__nativeTest = {calls: [], modReviews:[], modActive:null, earlyInstallFailure:false, state, host, globalJava:{ok:true,profile:'awake',globalProfile:'awake',inherited:false,path:'',version:'',vendor:'',majors:[],running:false},instanceJava:{ok:true,profile:'awake',globalProfile:'awake',inherited:true,path:'',version:'',vendor:'',majors:[21],running:false},editor:{mods:[{id:'test.jar',name:'Test mod',detail:'test.jar',enabled:true,status:'Enabled'}],notes:'Existing notes',log:'[12:00:00] Minecraft test console',settings:{minMemory:512,maxMemory:4096,width:854,height:480,fullscreen:false,overrideMemory:true,overrideWindow:true,jvmArgs:'',jvmPreset:'balanced',useGlobalJvmArgs:true}}}; window.qt = {webChannelTransport: {}};
  window.QWebChannel = class { constructor(transport, callback) { callback({objects:{awake:host}}); } };
})();`;
const dist = resolve('dist');
const server = createServer(async (request, response) => {
  const url = new URL(request.url, 'http://127.0.0.1');
  if (url.pathname === '/favicon.ico') { response.writeHead(204).end(); return; }
  if (url.pathname === '/qwebchannel.js') { response.setHeader('Content-Type', 'application/javascript'); response.end(fixture); return; }
  const path = resolve(dist, '.' + (url.pathname === '/' ? '/index.html' : url.pathname));
  if (!path.startsWith(dist + '/') && !path.startsWith(dist + '\\')) { response.writeHead(403).end(); return; }
  try { response.setHeader('Content-Type', ({ '.html': 'text/html', '.js': 'application/javascript', '.css': 'text/css', '.svg': 'image/svg+xml' })[extname(path)] || 'application/octet-stream'); response.end(await readFile(path)); }
  catch { response.writeHead(404).end(); }
});
await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
const origin = `http://127.0.0.1:${server.address().port}`;
const browser = await chromium.launch({ headless: true, channel: process.env.AWAKE_TEST_BROWSER || 'chrome' });
const output = resolve(process.env.AWAKE_TEST_OUTPUT || '.test-output');
await mkdir(output, { recursive: true });
const errors = [];
const requests = [];
async function chooseDropdown(page, id, value) {
  await page.locator(`#${id}`).click();
  assert.equal(await page.locator(`#${id}-listbox`).evaluate(el => getComputedStyle(el).backdropFilter), 'none');
  await page.locator(`#${id}-listbox [data-value="${value}"]`).click();
}
async function assertStableModalFrost(page) {
  assert.equal(await page.locator('.stage').evaluate(el => getComputedStyle(el).filter.includes('blur(')), true);
  assert.deepEqual(await page.locator('.modal-overlay, .modal-overlay *').evaluateAll(elements =>
    elements.filter(el => getComputedStyle(el).backdropFilter !== 'none').map(el => el.className)), []);
}
try {
  {
    const page = await browser.newPage({viewport:{width:1320,height:780}});
    await page.goto(`${origin}/?count=2`);
    await page.locator('.instance-row').first().click({button:'right'});
    await page.locator('.instance-context-menu button').nth(1).click();
    await page.locator('.editor-sidebar').waitFor();
    await page.evaluate(() => { window.__nativeTest.editor.holdSection = 'log'; });
    await page.locator('[data-section=log]').click();
    await page.locator('.editor-content > .loading-skeleton').waitFor();
    await page.screenshot({path:resolve(output, 'editor-loading-skeleton.png')});
    assert.equal(await page.locator('.editor-content .editor-message').count(), 0);
    await page.evaluate(() => {
      document.hasFocus = () => false; window.dispatchEvent(new Event('blur'));
      document.hasFocus = () => true; window.dispatchEvent(new Event('focus'));
    });
    assert.equal(await page.locator('.instance-editor-window').isVisible(), true);
    await page.evaluate(() => {
      const editor = window.__nativeTest.editor; editor.holdSection = '';
      editor.pending.splice(0).forEach(deliver => deliver());
    });
    await page.locator('.editor-console').waitFor();
    const reads = await page.evaluate(() => {
      window.__consoleElement = document.querySelector('.editor-console');
      return window.__nativeTest.calls.filter(call => call[0] === 'instanceDetails').length;
    });
    await page.evaluate(() => window.__nativeTest.host.editorChanged.emit('other-instance', 'log'));
    await page.evaluate(() => new Promise(requestAnimationFrame));
    assert.equal(await page.evaluate(() => window.__nativeTest.calls.filter(call => call[0] === 'instanceDetails').length), reads);
    await page.evaluate(() => {
      window.__nativeTest.editor.holdSection = 'log';
      window.__nativeTest.host.editorChanged.emit('fixture-0', 'log');
    });
    await page.evaluate(() => new Promise(requestAnimationFrame));
    assert.equal(await page.evaluate(() => document.querySelector('.editor-console') === window.__consoleElement), true);
    assert.equal(await page.locator('.editor-content > .loading-skeleton').count(), 0);
    await page.locator('[data-section=notes]').click();
    await page.locator('#editor-notes').waitFor();
    await page.evaluate(() => {
      const editor = window.__nativeTest.editor; editor.holdSection = ''; editor.log = 'Late console refresh';
      editor.pending.splice(0).forEach(deliver => deliver());
    });
    assert.equal(await page.locator('#editor-notes').inputValue(), 'Existing notes');
    assert.equal(await page.locator('.instance-editor-window').isVisible(), true);
    await page.close();
  }
  for (const locale of ['en_US', 'th', 'zh_CN', 'zh_TW']) {
    const page = await browser.newPage({viewport:{width:1100,height:750}});
    await page.goto(`${origin}/?locale=${locale}`);
    await page.locator('.account-actions .settings-button').click();
    assert.equal(await page.locator('.settings-tab-btn').count(), 5);
    await assertStableModalFrost(page);
    await page.locator('.settings-tab-btn').first().hover();
    await assertStableModalFrost(page);
    if (locale !== 'en_US') {
      for (const english of ['App display language', 'Free up system resources when playing', 'Show condensed instance items in library', 'Disable blur animations and transitions']) {
        assert.equal((await page.locator('.settings-dialog').innerText()).includes(english), false);
      }
    }
    await page.locator('.settings-tab-btn[data-tab=memory]').click();
    assert.equal(await page.locator('.settings-group:visible .java-picker').count(), 0);
    assert.equal(await page.locator('.settings-group:visible #global-jvm-args').count(), 0);
    assert.equal(await page.locator('.ram-preset').count(), 16);
    for (const gb of [10,14,18,22,26,28,30]) {
      await page.locator('.ram-preset').getByText(`${gb} GB`, {exact:true}).click();
      await page.waitForFunction(mb => window.__nativeTest.state.launcherSettings.maxMem === mb, gb * 1024);
    }
    await page.locator('.settings-tab-btn[data-tab=java]').click();
    await page.locator('#global-jvm-args').waitFor();
    assert.equal(await page.locator('.settings-group:visible .ram-preset').count(), 0);
    await page.keyboard.press('Escape');
    await page.locator('.instance-row').first().click({button:'right'});
    await page.locator('.instance-context-menu button').nth(1).click();
    await page.locator('[data-section=memory]').click();
    assert.equal(await page.locator('.editor-content [data-setting=width]').count(), 0);
    assert.equal(await page.locator('.editor-content #instance-jvm-args').count(), 0);
    assert.equal(await page.locator('.ram-preset').count(), 16);
    for (const gb of [10,14,18,22,26,28,30]) {
      await page.getByRole('button', {name:`${gb} GB`,exact:true}).click();
      assert.equal(await page.locator('[data-setting=maxMemory] input').inputValue(), String(gb * 1024));
    }
    await page.locator('[data-section=java]').click();
    await page.locator('.editor-discard-confirm').waitFor();
    await page.locator('.editor-discard-confirm .btn-primary').click();
    await page.locator('#instance-jvm-args').waitFor();
    assert.equal(await page.evaluate(() => window.__nativeTest.editor.settings.maxMemory), 30720);
    assert.equal(await page.locator('[data-setting=maxMemory]').count(), 0);
    await page.locator('[data-section=settings]').click();
    assert.equal(await page.locator('[data-setting=width]').count(), 1);
    assert.equal(await page.locator('[data-setting=maxMemory], #instance-jvm-args, .java-picker').count(), 0);
    await page.locator('[data-section=memory]').click();
    await page.locator('[data-setting=overrideMemory] input').uncheck();
    assert.equal(await page.locator('.ram-preset:disabled').count(), 16);
    await page.locator('[data-setting=overrideMemory] input').check();
    await page.evaluate(() => {const {state,host}=window.__nativeTest; state.totalMemoryMb=16384; host.stateChanged.emit(structuredClone(state));});
    assert.equal(await page.getByRole('button',{name:'18 GB',exact:true}).isDisabled(), true);
    assert.equal(await page.getByRole('button',{name:'14 GB',exact:true}).isEnabled(), true);
    await page.setViewportSize({width:640,height:750});
    await page.screenshot({path:resolve(output, `memory-instance-${locale}.png`)});
    const content = page.locator('.editor-content');
    assert.ok(await content.evaluate(el => el.clientHeight) > 200, 'The sidebar must leave room for memory controls in a narrow window');
    assert.equal(await content.evaluate(el => el.scrollWidth <= el.clientWidth + 1), true);
    await page.locator('[data-section=mods]').click();
    const status = await page.locator('.editor-file-status').textContent();
    if (locale === 'en_US') assert.equal(status, 'Enabled');
    else assert.match(status, /[\u0E00-\u0E7F\u3400-\u9FFF]/, 'Mod status must follow the selected language');
    await page.close();
  }
  {
    const page = await browser.newPage({viewport:{width:1320,height:780}});
    page.on('pageerror', error => errors.push(error.message));
    await page.goto(`${origin}/?count=1`);
    await page.locator('.instance-select').click({button:'right'});
    await page.locator('.instance-context-menu button').nth(1).click();
    await page.locator('.editor-sidebar button[data-section="versions"]').click();
    await page.locator('.pack-link-section').waitFor({timeout:3000});
    await page.locator('#pack-link-query').focus();
    await page.keyboard.press('Tab');
    assert.equal(await page.locator('.pack-link-search').evaluate(el => el === document.activeElement), true);
    assert.equal(await page.locator('.pack-link-search').evaluate(el => getComputedStyle(el).outlineStyle), 'solid');
    await page.locator('#pack-link-query').fill('Imported pack');
    await page.locator('.pack-link-search').click();
    await page.locator('.pack-link-results button').first().click();
    assert.equal(await page.locator('.pack-link-confirm').isDisabled(), true);
    await page.locator('#pack-link-release').selectOption('release-123');
    await page.evaluate(() => { window.__nativeTest.failPackLink = true; });
    await page.locator('.pack-link-confirm').click();
    await page.getByText('Wrong installed release fixture', {exact:true}).waitFor();
    assert.equal(await page.locator('.pack-link-confirm').isEnabled(), true);
    await page.evaluate(() => { window.__nativeTest.failPackLink = false; });
    await page.screenshot({path:resolve(output, 'pack-link.png')});
    await page.locator('.pack-link-confirm').click();
    await page.getByText('Linked pack fixture', {exact:true}).waitFor();
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.find(call => call[0] === 'linkInstancePack')), ['linkInstancePack', 'fixture-0', 'curseforge', 'curseforge-0', 'release-123']);
    assert.equal(await page.locator('.pack-link-section').count(), 0);
    await page.locator('.pack-version-section .btn-primary').click();
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.find(call => call[0] === 'updateInstancePack')), ['updateInstancePack', 'fixture-0', 'release-456']);
    const confirmation = page.locator('.pack-version-confirmation');
    await confirmation.waitFor();
    assert.match(await confirmation.textContent(), /Create a backup/);
    assert.equal(await confirmation.locator('.btn-secondary').evaluate(el => el === document.activeElement), true);
    assert.equal(await page.locator('.instance-editor-window').evaluate(el => el.closest('.modal-overlay').inert), true);
    assert.equal(await page.evaluate(() => window.__nativeTest.editor.pack.versionId), 'release-123');
    await page.keyboard.press('Shift+Tab');
    await page.keyboard.press('Shift+Tab');
    assert.equal(await confirmation.locator('.btn-primary').evaluate(el => el === document.activeElement), true);
    await page.keyboard.press('Escape');
    await confirmation.waitFor({state:'detached'});
    assert.equal(await page.evaluate(() => window.__nativeTest.editor.pack.versionId), 'release-123');
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.filter(call => call[0] === 'confirmInstancePackUpdate')), [['confirmInstancePackUpdate', false]]);
    await page.locator('.pack-version-section .btn-primary').click();
    await confirmation.waitFor();
    await confirmation.evaluate(async el => { await Promise.all(el.closest('.modal-overlay').getAnimations({subtree:true}).map(animation => animation.finished)); });
    await page.screenshot({path:resolve(output, 'pack-version-confirmation.png')});
    await confirmation.locator('.btn-primary').click();
    await confirmation.waitFor({state:'detached'});
    assert.equal(await page.evaluate(() => window.__nativeTest.editor.pack.versionId), 'release-456');
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.filter(call => call[0] === 'confirmInstancePackUpdate')), [['confirmInstancePackUpdate', false], ['confirmInstancePackUpdate', true]]);
    await page.locator('.instance-editor-window .modal-close-btn').click();
    await page.locator('.instance-editor-window').waitFor({state:'detached'});
    await page.evaluate(() => { window.__nativeTest.editor.pack.versionId = 'release-123'; });
    await page.locator('#play').click();
    await page.locator('.pack-update-dialog .btn-primary').click();
    await confirmation.waitFor();
    await page.locator('.pack-update-dialog').waitFor({state:'detached'});
    assert.equal(await page.locator('.navigation').evaluate(el => el.inert), true);
    assert.equal(await confirmation.locator('.btn-secondary').evaluate(el => el === document.activeElement), true);
    await confirmation.locator('.modal-close-btn').click();
    await confirmation.waitFor({state:'detached'});
    assert.equal(await page.locator('.navigation').evaluate(el => el.inert), false);
    assert.equal(await page.locator('#play').evaluate(el => el === document.activeElement), true);
    assert.equal(await page.evaluate(() => window.__nativeTest.calls.filter(call => call[0] === 'launch').length), 0);
    await page.close();
  }
  for (const [locale, provider] of [['th','modrinth'], ['zh_CN','atlauncher'], ['zh_TW','curseforge']]) {
    const page = await browser.newPage({viewport:{width:1024,height:640}});
    page.on('pageerror', error => errors.push(error.message));
    await page.goto(`${origin}/?count=1&locale=${locale}`);
    await page.locator('.instance-select').click({button:'right'});
    await page.locator('.instance-context-menu button').nth(1).click();
    await page.locator('.editor-sidebar button[data-section="versions"]').click();
    await page.locator('#pack-link-provider').selectOption(provider);
    assert.notEqual(await page.locator('.pack-link-section h3').textContent(), 'Link installed modpack');
    await page.locator('.pack-link-search').click();
    await page.locator('.pack-link-more').click();
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.filter(call => call[0] === 'searchPacks').at(-1)), ['searchPacks', provider, '', 25]);
    await page.locator('#pack-link-query').fill('Exact imported pack');
    assert.equal(await page.locator('.pack-link-results').count(), 0);
    await page.locator('#pack-link-query').press('Enter');
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.filter(call => call[0] === 'searchPacks').at(-1)), ['searchPacks', provider, 'Exact imported pack', 0]);
    await page.locator('.pack-link-results button').first().click();
    assert.equal(await page.locator('#pack-link-release').inputValue(), '');
    await page.locator('#pack-link-release').selectOption('release-123');
    assert.equal(await page.locator('.pack-link-confirm').isEnabled(), true);
    await page.locator('.pack-link-confirm').scrollIntoViewIfNeeded();
    const bounds = await page.locator('.pack-link-confirm').boundingBox();
    assert.ok(bounds && bounds.x >= 0 && bounds.x + bounds.width <= 1024 && bounds.y + bounds.height <= 640);
    await page.screenshot({path:resolve(output, `pack-link-${locale}.png`)});
    await page.locator('.pack-link-confirm').click();
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.find(call => call[0] === 'linkInstancePack')), ['linkInstancePack', 'fixture-0', provider, provider + '-0', 'release-123']);
    await page.close();
  }
  {
    const page = await browser.newPage({viewport:{width:1320,height:780}});
    page.on('pageerror', error => errors.push(error.message));
    await page.goto(origin);
    await page.locator('.creation-actions button').first().click();
    await page.locator('.platform-tab[data-source="local"]').click({timeout:3000});
    await assertStableModalFrost(page);
    await page.locator('.platform-tab[data-source="local"]').hover();
    await assertStableModalFrost(page);
    await page.locator('.local-source-controls button').nth(1).click();
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.at(-1)), ['localInstances', 'auto', false]);
    await page.locator('#local-source').focus();
    await page.keyboard.press('Tab');
    assert.equal(await page.locator('#browse-local-folder').evaluate(el => el === document.activeElement), true);
    assert.equal(await page.locator('#browse-local-folder').evaluate(el => getComputedStyle(el).outlineStyle), 'solid');
    await page.keyboard.press('Enter');
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.at(-1)), ['localInstances', 'auto', true]);
    await page.evaluate(() => { window.__nativeTest.failLocalScan = true; });
    await page.locator('.local-source-controls button').nth(1).click();
    await page.getByText('Local scan failure fixture', {exact:true}).waitFor();
    await page.evaluate(() => { window.__nativeTest.failLocalScan = false; });
    await page.locator('.catalog-status button').click();
    await page.getByText('Local pack fixture', {exact:true}).waitFor();
    assert.equal(await page.locator('.catalog-status[role=alert]').count(), 0);
    for (const source of ['curseforge','atlauncher','prism','multimc','ftb','custom']) {
      await page.locator('#local-source').selectOption(source);
      await page.locator('#browse-local-folder').click();
      await page.getByText('Local pack fixture', {exact:true}).waitFor();
      assert.equal(await page.locator('.local-instance-row').count(), 2);
      assert.equal(await page.locator('.local-instance-row').nth(1).locator('button').isDisabled(), true);
      assert.match(await page.locator('#local-folder-help').innerText(), /instance|Instances|folder/i);
      await page.locator('.local-instance-row').first().locator('button').click();
      await page.evaluate(() => { window.__nativeTest.cancelLocalBrowse = true; });
      await page.locator('#browse-local-folder').click();
      assert.equal(await page.locator('.create-modal-footer button[type=submit]').isEnabled(), true);
      await page.evaluate(() => { window.__nativeTest.cancelLocalBrowse = false; });
    }
    for (const [width,height] of [[640,480],[1320,780]]) {
      await page.setViewportSize({width,height});
      const button = await page.locator('.create-modal-footer button[type=submit]').boundingBox();
      assert.ok(button && button.x + button.width <= width && button.y + button.height <= height);
      assert.equal(await page.locator('.create-instance-window').evaluate(el => el.scrollWidth > el.clientWidth), false);
    }
    await page.screenshot({path:resolve(output, 'local-import.png')});
    await page.locator('#new-inst-name').fill('Migrated fixture');
    await page.locator('#new-inst-group').fill('Imported');
    await page.locator('.create-modal-footer button[type=submit]').click();
    const call = await page.evaluate(() => window.__nativeTest.calls.at(-1));
    assert.equal(call[0], 'importLocal');
    assert.deepEqual(JSON.parse(call[1]), {id:'local-fixture',name:'Migrated fixture',group:'Imported'});
    await page.locator('.creation-actions button').first().click();
    await page.keyboard.press('Escape');
    await page.locator('.create-instance-window').waitFor({state:'hidden'});
    assert.equal(await page.locator('.create-instance-window').count(), 0);
    await page.close();
  }
  {
    const page = await browser.newPage({viewport:{width:1100,height:750}});
    page.on('pageerror', error => errors.push(error.message));
    await page.goto(`${origin}/?count=2&locale=en_US`);
    await page.locator('#play:not(:disabled)').waitFor();
    const expectedDate = await page.evaluate(() => {
      const { state, host } = window.__nativeTest;
      Object.assign(state.instances[0], {lastLaunch: Date.UTC(2026, 9, 9, 12, 30), lastTimePlayed: 61, totalTimePlayed: 1800});
      Object.assign(state.instances[1], {lastLaunch: Date.UTC(2026, 9, 8, 8), lastTimePlayed: 120, totalTimePlayed: 3600});
      host.stateChanged.emit(structuredClone(state));
      return new Intl.DateTimeFormat('en', {dateStyle:'medium',timeStyle:'short'}).format(state.instances[0].lastLaunch);
    });
    await page.waitForFunction(() => document.querySelector('.library-playtime strong')?.textContent === '1h 30m');
    assert.deepEqual(await page.locator('.instance-playtime dd').allTextContents(), [expectedDate, '1m 1s', '30m']);
    await page.locator('#instance-search').fill('Fixture 00');
    assert.equal(await page.locator('.instance-row').count(), 1);
    assert.equal(await page.locator('.library-playtime strong').textContent(), '1h 30m');
    await page.locator('#instance-search').fill('');
    await page.locator('.instance-select').nth(1).click();
    await page.waitForFunction(() => document.querySelectorAll('.instance-playtime dd')[1]?.textContent === '2m');
    assert.equal(await page.locator('.instance-playtime dd').nth(2).textContent(), '1h');
    assert.equal(await page.locator('.library-playtime strong').textContent(), '1h 30m');
    await page.locator('.more-actions summary').click();
    assert.equal(await page.locator('.more-actions .action-menu button').count(), 3);
    assert.equal(await page.locator('.more-actions').getByText('Open classic interface').count(), 0);
    await page.close();
  }
  for (const locale of ['en_US', 'th', 'zh_CN', 'zh_TW']) {
    const page = await browser.newPage({viewport:{width:1100,height:750}});
    page.on('pageerror', error => errors.push(error.message));
    await page.goto(`${origin}/?gpuPrompt=1&gpuDiscovery=1&locale=${locale}`);
    await page.locator('#play:not(:disabled)').waitFor();
    await page.locator('#play').click();
    await page.locator('.gpu-launch-dialog').waitFor();
    assert.equal(await page.locator('.gpu-devices li').first().textContent(), 'NVIDIA GeForce -----');
    assert.equal(await page.locator('#gpu-preference').textContent().then(text => text.includes('3070')), false);
    assert.equal(await page.evaluate(() => document.activeElement.matches('.gpu-launch-dialog .modal-close-btn')), true);
    await page.keyboard.press('Shift+Tab');
    assert.equal(await page.evaluate(() => document.activeElement.matches('.gpu-launch-dialog .btn-primary')), true);
    await chooseDropdown(page, 'gpu-preference', 'highPerformance');
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.filter(call => ['launch','setGpuPreference'].includes(call[0]))), []);
    await page.keyboard.press('Escape');
    await page.locator('.gpu-launch-dialog').waitFor({state:'detached'});
    assert.equal(await page.locator('#play').evaluate(el => el === document.activeElement), true);
    await page.locator('#play').click();
    await page.locator('.gpu-launch-dialog').waitFor();
    assert.equal(await page.locator('#gpu-preference').getAttribute('value'), 'automatic');
    await page.locator('.gpu-launch-dialog .hardware-visibility').click();
    assert.equal(await page.locator('.gpu-devices li').first().textContent(), 'NVIDIA GeForce RTX 3070 Ti');
    await page.locator('#gpu-preference').click();
    assert.equal(await page.locator('#gpu-preference-listbox').textContent().then(text => text.includes('3070')), true);
    await page.keyboard.press('Escape');
    await page.locator('.hardware-visibility').click();
    await page.screenshot({path:resolve(output, `gpu-launch-private-${locale}.png`)});
    await chooseDropdown(page, 'gpu-preference', 'highPerformance');
    await page.evaluate(() => { window.__nativeTest.state.failGpuSave = true; });
    await page.locator('.gpu-launch-dialog .btn-primary').click();
    await page.locator('.gpu-launch-dialog [role=alert]').waitFor();
    assert.equal(await page.evaluate(() => window.__nativeTest.calls.some(call => call[0] === 'launch')), false);
    await page.evaluate(() => { window.__nativeTest.state.failGpuSave = false; });
    await page.locator('.gpu-launch-dialog .btn-primary').click();
    await page.locator('.gpu-launch-dialog').waitFor({state:'detached'});
    await page.waitForFunction(() => window.__nativeTest.calls.some(call => call[0] === 'launch'));
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.filter(call => ['setGpuPreference','launch'].includes(call[0]))), [['setGpuPreference','highPerformance'],['launch','fixture-0']]);
    await page.locator('#play').click();
    assert.equal(await page.locator('.gpu-launch-dialog').count(), 0);
    await page.locator('.account-actions .settings-button').click();
    await page.locator('.settings-tab-btn').nth(1).click();
    assert.equal(await page.locator('#global-jvm-preset').getAttribute('value'), 'balanced');
    await page.locator('#global-jvm-preset').click();
    const menu = page.locator('#global-jvm-preset-listbox');
    await menu.waitFor();
    assert.equal(await menu.locator('[role=option]').count(), 4);
    assert.equal(await menu.locator('[aria-selected=true]').getAttribute('data-value'), 'balanced');
    const box = await menu.boundingBox();
    assert.ok(box.y >= 0 && box.y + box.height <= 750, 'Dropdown fits the window');
    assert.equal(await menu.evaluate(el => getComputedStyle(el).position), 'fixed');
    await page.screenshot({path:resolve(output, `jvm-dropdown-${locale}.png`),animations:'disabled'});
    await page.keyboard.press('ArrowDown');
    await page.keyboard.press('Enter');
    await page.waitForFunction(() => window.__nativeTest.state.launcherSettings.jvmPreset === 'performance');
    assert.equal(await page.locator('#global-jvm-preset').getAttribute('aria-expanded'), 'false');
    await page.locator('#global-jvm-preset').click();
    await page.keyboard.press('Escape');
    assert.equal(await page.locator('.settings-dialog').count(), 1);
    assert.equal(await page.locator('#global-jvm-preset').evaluate(el => el === document.activeElement), true);
    await page.locator('#global-jvm-preset').click();
    await page.locator('.settings-dialog .modal-header h2').click();
    assert.equal(await page.locator('#global-jvm-preset').getAttribute('aria-expanded'), 'false');
    assert.equal(await page.locator('#global-jvm-args').isDisabled(), true);
    for (const preset of ['compatible','performance','custom']) {
      await chooseDropdown(page, 'global-jvm-preset', preset);
      await page.waitForFunction(p => window.__nativeTest.state.launcherSettings.jvmPreset === p, preset);
    }
    await page.locator('#global-jvm-args').fill('-Dawake.global=true', {timeout:1000});
    await page.locator('#global-jvm-args').press('Tab');
    await page.waitForFunction(() => window.__nativeTest.state.launcherSettings.jvmArgs === '-Dawake.global=true');
    await chooseDropdown(page, 'global-jvm-preset', 'balanced');
    assert.equal(await page.locator('#global-jvm-args').isDisabled(), true);
    assert.equal(await page.locator('#global-jvm-args').inputValue(), '-Dawake.global=true');
    await chooseDropdown(page, 'global-jvm-preset', 'custom');
    await page.waitForFunction(() => window.__nativeTest.state.launcherSettings.jvmPreset === 'custom');
    await page.locator('.settings-tab-btn[data-tab=memory]').click();
    assert.equal(await page.locator('.installed-ram').textContent().then(text => text.includes('----- GB')), true);
    await page.locator('.ram-hint .hardware-visibility').click();
    assert.equal(await page.locator('.installed-ram').textContent().then(text => text.includes('32 GB')), true);
    await page.locator('.ram-hint .hardware-visibility').click();
    await page.screenshot({path:resolve(output, `ram-private-${locale}.png`)});
    await page.locator('.settings-tab-btn').nth(3).click();
    assert.equal(await page.locator('.gpu-devices li').first().textContent(), 'NVIDIA GeForce -----');
    await page.locator('.gpu-picker .hardware-visibility').click();
    assert.equal(await page.locator('.gpu-devices li').first().textContent(), 'NVIDIA GeForce RTX 3070 Ti');
    await page.locator('.gpu-picker .hardware-visibility').click();
    await page.screenshot({path:resolve(output, `gpu-settings-private-${locale}.png`)});
    const settingsCalls = await page.evaluate(() => window.__nativeTest.calls.filter(call => ['gpuSettings','javaSettings'].includes(call[0])).length);
    for (let repeat = 0; repeat < 4; repeat++) {
      for (const index of [0,1,2,3,4]) await page.locator('.settings-tab-btn').nth(index).click();
    }
    assert.equal(await page.evaluate(() => window.__nativeTest.calls.filter(call => ['gpuSettings','javaSettings'].includes(call[0])).length), settingsCalls, 'Tab switching reuses Java and GPU settings');
    await page.keyboard.press('Escape');
    await page.locator('.instance-row').first().click({button:'right'});
    await page.locator('.instance-context-menu button').nth(1).click();
    await page.locator('[data-section=java]').click();
    await page.locator('#instance-jvm-args').waitFor();
    assert.equal(await page.locator('#instance-jvm-args').isDisabled(), true);
    assert.equal(await page.locator('#instance-jvm-preset').isDisabled(), true);
    await page.locator('.editor-settings fieldset').last().locator('input[type=checkbox]').uncheck();
    await chooseDropdown(page, 'instance-jvm-preset', 'custom');
    await page.locator('#instance-jvm-args').fill('-Dawake.instance=true');
    await page.locator('.editor-footer .editor-save').click();
    await page.waitForFunction(() => window.__nativeTest.editor.settings.jvmArgs === '-Dawake.instance=true');
    assert.equal(await page.evaluate(() => window.__nativeTest.editor.settings.useGlobalJvmArgs), false);
    assert.equal(await page.evaluate(() => window.__nativeTest.state.launcherSettings.jvmArgs), '-Dawake.global=true');
    for (const preset of ['compatible','balanced','performance']) {
      await chooseDropdown(page, 'instance-jvm-preset', preset);
      await page.locator('.editor-footer .editor-save').click();
      await page.waitForFunction(p => window.__nativeTest.editor.settings.jvmPreset === p, preset);
      assert.equal(await page.locator('#instance-jvm-args').isDisabled(), true);
      assert.equal(await page.locator('#instance-jvm-args').inputValue(), '-Dawake.instance=true');
    }
    await chooseDropdown(page, 'instance-jvm-preset', 'custom');
    await page.locator('.editor-footer .editor-save').click();
    await page.waitForFunction(() => window.__nativeTest.editor.settings.jvmPreset === 'custom');
    assert.equal(await page.locator('#instance-jvm-args').isEnabled(), true);
    await page.locator('.editor-settings fieldset').last().locator('input[type=checkbox]').check();
    await page.locator('.editor-footer .editor-save').click();
    await page.waitForFunction(() => window.__nativeTest.editor.settings.useGlobalJvmArgs);
    assert.equal(await page.locator('#instance-jvm-args').inputValue(), '-Dawake.global=true');
    await page.locator('.editor-settings fieldset').last().locator('input[type=checkbox]').uncheck();
    assert.equal(await page.locator('#instance-jvm-preset').getAttribute('value'), 'custom');
    assert.equal(await page.locator('#instance-jvm-args').inputValue(), '-Dawake.instance=true');
    await page.locator('.editor-footer .editor-save').click();
    await page.waitForFunction(() => !window.__nativeTest.editor.settings.useGlobalJvmArgs);
    assert.equal(await page.evaluate(() => window.__nativeTest.editor.settings.jvmArgs), '-Dawake.instance=true');
    await page.screenshot({path:resolve(output, `jvm-instance-${locale}.png`)});
    await page.close();
  }
  {
    const page = await browser.newPage({viewport:{width:1100,height:750}});
    await page.goto(`${origin}/?deleting`);
    await page.locator('.deletion-status[role=status]').waitFor();
    assert.equal(await page.locator('.deletion-status p').textContent(), 'Deleting fixture instance');
    assert.equal(await page.locator('.deletion-status progress').getAttribute('value'), null);
    assert.equal(await page.locator('#play').isDisabled(), true);
    await page.screenshot({path:resolve(output, 'deleting-instance.png')});
    await page.evaluate(() => { window.__nativeTest.state.deletion.active=false; window.__nativeTest.host.stateChanged.emit(structuredClone(window.__nativeTest.state)); });
    await page.locator('.deletion-status').waitFor({state:'detached'});
    assert.equal(await page.locator('#play').isEnabled(), true);
    await page.close();
  }
  for (const locale of ['en_US', 'th', 'zh_CN', 'zh_TW']) {
    const page = await browser.newPage({ viewport: {width:1100,height:750} });
    page.on('pageerror', error => errors.push(error.message));
    await page.goto(`${origin}/?locale=${locale}&updates&updateStatus=available`);
    await page.locator('.update-dialog').waitFor();
    assert.equal(await page.locator('.instance-select').first().evaluate(el => Boolean(el.closest('[inert]'))), true);
    assert.equal(await page.locator('.update-dialog').evaluate(el => getComputedStyle(el).fontFamily.includes('K2D')), true);
    assert.equal(await page.evaluate(() => window.__unsafeNotes), undefined);
    assert.ok((await page.locator('.update-notes p').textContent()).includes('<script>'));
    await page.locator('.update-automatic input').uncheck();
    assert.equal(await page.locator('.update-automatic input').isChecked(), false);
    await page.locator('.update-footer .btn-primary').click();
    assert.equal(await page.evaluate(() => window.__nativeTest.calls.some(call => call[0] === 'openUpdateDownload' && call[1] === 'setup')), true);
    await page.locator('.modal-close-btn').focus();
    await page.keyboard.press('Shift+Tab');
    assert.equal(await page.locator('.update-footer .btn-primary').evaluate(el => el === document.activeElement), true);
    await page.keyboard.press('Tab');
    assert.equal(await page.locator('.modal-close-btn').evaluate(el => el === document.activeElement), true);
    await page.screenshot({path:resolve(output, `updates-${locale}.png`)});
    await page.setViewportSize({width:640,height:480});
    const bounds = await page.locator('.update-dialog').boundingBox();
    assert.ok(bounds && bounds.x >= 0 && bounds.y >= 0 && bounds.x + bounds.width <= 640 && bounds.y + bounds.height <= 480);
    await page.keyboard.press('Escape');
    await page.locator('.update-dialog').waitFor({state:'detached'});
    assert.equal(await page.locator('.update-dialog').count(), 0);
    await page.locator('.update-shortcut').click();
    await page.locator('.update-dialog').waitFor();
    await page.close();
  }
  for (const status of ['checking','upToDate','error','downloading','installing']) {
    const page = await browser.newPage({viewport:{width:800,height:600}, reducedMotion:'reduce'});
    await page.goto(`${origin}/?updates&updateStatus=${status}`);
    await page.locator('.update-dialog').waitFor();
    assert.equal(await page.locator('.update-icon').evaluate(el => getComputedStyle(el).animationName), 'none');
    if (['checking','downloading','installing'].includes(status)) assert.equal(await page.locator('.update-footer .btn-primary').isDisabled(), true);
    if (status === 'downloading') assert.equal(await page.locator('.update-progress progress').getAttribute('value'), '43');
    if (status === 'error') {
      await page.locator('.update-footer .btn-primary').click();
      await page.waitForFunction(() => document.activeElement?.classList.contains('modal-close-btn'));
      await page.keyboard.press('Shift+Tab');
      assert.equal(await page.locator('.update-automatic input').evaluate(el => el === document.activeElement), true);
    }
    await page.screenshot({path:resolve(output, `updates-${status}.png`)});
    await page.close();
  }
  {
    const page = await browser.newPage();
    await page.goto(`${origin}/?updates&updateStatus=available&portable`);
    await page.locator('.update-footer .btn-primary').click();
    assert.equal(await page.evaluate(() => window.__nativeTest.calls.some(call => call[0] === 'openUpdateDownload' && call[1] === 'portable')), true);
    await page.close();
  }
  for (const locale of ['en_US', 'th', 'zh_CN', 'zh_TW']) {
    const page = await browser.newPage({ viewport: { width: 1100, height: 750 } });
    page.on('pageerror', error => errors.push(error.message));
    page.on('console', message => { if (message.type() === 'error') errors.push(message.text()); });
    page.on('request', request => { if (!request.url().startsWith(origin)) requests.push(request.url()); });
    await page.goto(`${origin}/?locale=${locale}`);
    await page.waitForSelector('.instance-select');
    assert.equal(await page.locator('.instance-select').count(), 50);
    assert.equal(await page.locator('.launcher').evaluate(el => el.classList.contains('compact')), false);
    await page.keyboard.press('Control+f');
    await page.locator('#instance-search').fill('fixture 49');
    assert.equal(await page.locator('.instance-select').count(), 1);
    await page.keyboard.press('Enter'); await page.locator('#play').click();
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.at(-1)), ['launch', 'fixture-49']);
    await page.locator('#instance-search').fill('');
    await page.locator('.instance-select').nth(1).click({button:'right'});
    await page.locator('.instance-context-menu').waitFor();
    await page.screenshot({path:resolve(output, `context-${locale}.png`)});
    await page.locator('.instance-context-menu button').nth(1).click();
    await page.locator('.instance-editor-window').waitFor();
    await page.waitForFunction(() => window.__nativeTest.calls.at(-1)?.[0] === 'instanceDetails');
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.at(-1)), ['instanceDetails', 'fixture-1', 'overview']);
    await page.locator('.editor-sidebar button[data-section="java"]').click();
    await page.locator('.java-options').waitFor();
    assert.equal(await page.locator('.java-option').count(), 8);
    assert.equal(await page.locator('.java-option:disabled').count(), 8);
    await page.locator('.java-inherit input').uncheck();
    await page.locator('[data-java-profile="microsoft"]').click();
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.at(-1)), ['setJavaProfile', 'fixture-1', 'microsoft']);
    await page.locator('[data-java-profile="custom"]').click();
    await page.locator('.java-custom-path output').filter({hasText:'C:/fixture-java/bin/javaw.exe'}).waitFor();
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.at(-1)), ['browseJava', 'fixture-1']);
    await page.screenshot({path:resolve(output, `java-instance-${locale}.png`)});
    await page.locator('.java-inherit input').check();
    await page.locator('.editor-sidebar button[data-section="mods"]').click();
    await page.locator('.editor-mod-toggle input').waitFor();
    await page.locator('.editor-mod-toggle input').uncheck();
    await page.waitForFunction(() => !window.__nativeTest.editor.mods[0].enabled);
    await page.locator('.editor-file-row button').click();
    assert.equal(await page.evaluate(() => window.__nativeTest.editor.mods.length), 1);
    await page.locator('.editor-remove-confirm button').first().click();
    assert.equal(await page.evaluate(() => window.__nativeTest.editor.mods.length), 1);
    await page.locator('.editor-file-row button').click();
    await page.locator('.editor-remove-confirm button').last().click();
    await page.waitForFunction(() => window.__nativeTest.editor.mods.length === 0);
    await page.locator('.editor-toolbar button').first().click();
    await page.waitForFunction(() => window.__nativeTest.calls.some(call => call[0] === 'instanceCommand' && call[2] === 'addFiles'));
    await page.locator('.editor-download-mods').click();
    const modDialog = page.locator('.mod-browser[role="dialog"]');
    await modDialog.waitFor();
    assert.equal(await page.locator('#mod-browser-search').evaluate(el => el === document.activeElement), true);
    assert.equal(await page.locator('.instance-editor-window').evaluate(el => el.inert), true);
    for (const provider of ['modrinth', 'curseforge']) {
      await page.locator(`[data-mod-provider="${provider}"]`).click();
      await page.waitForFunction(provider => !document.querySelector('.mod-search-results')?.getAttribute('aria-busy')?.includes('true') && document.querySelector('.mod-result-list button')?.textContent.includes(`${provider} fixture mod`), provider);
      assert.equal(await page.locator('.mod-result-list button').first().textContent().then(text => text.includes(`${provider} fixture mod`)), true);
      assert.equal(await page.evaluate(provider => window.__nativeTest.calls.some(call => call[0] === 'modSearch' && call[3] === provider), provider), true);
      await page.locator('.mod-result-list button').first().click();
      await page.waitForFunction(provider => window.__nativeTest.calls.some(call => call[0] === 'modVersions' && call[3] === provider), provider, {timeout:5000});
      await page.locator('#mod-browser-version option').first().waitFor({state:'attached'});
      assert.equal(await page.locator('#mod-browser-version option').first().textContent(), `1.0 ${provider}`);
      await page.locator('.mod-add-button').click();
    }
    assert.equal(await page.locator('.mod-queue li').count(), 2);
    if (locale === 'en_US') {
      await page.setViewportSize({width:1440,height:900});
      const addButton = await page.locator('.mod-add-button').boundingBox();
      const queueHeading = await page.locator('.mod-queue h3').boundingBox();
      assert.ok(addButton && queueHeading && addButton.y + addButton.height <= queueHeading.y, 'Wide layout overlaps the queue heading');
      await page.screenshot({path:resolve(output, 'mods-wide.png')});
      assert.equal(await modDialog.evaluate(el => el.scrollWidth > el.clientWidth), false);
      await page.setViewportSize({width:420,height:840});
      const narrowAddButton = await page.locator('.mod-add-button').boundingBox();
      const narrowQueueHeading = await page.locator('.mod-queue h3').boundingBox();
      assert.ok(narrowAddButton && narrowQueueHeading && narrowAddButton.y + narrowAddButton.height <= narrowQueueHeading.y, 'Narrow layout overlaps the queue heading');
      assert.equal(await modDialog.evaluate(el => el.scrollWidth > el.clientWidth), false);
      await page.screenshot({path:resolve(output, 'mods-narrow.png')});
      await page.locator('.mod-browser .modal-close-btn').focus();
      await page.keyboard.press('Shift+Tab');
      assert.equal(await page.locator('.mod-browser-footer .btn-primary').evaluate(el => el === document.activeElement), true);
      await page.keyboard.press('Tab');
      assert.equal(await page.locator('.mod-browser .modal-close-btn').evaluate(el => el === document.activeElement), true);
    }
    await page.locator('.mod-browser-footer .btn-primary').click();
    await page.locator('.mod-review-body').waitFor();
    assert.equal(await page.locator('.mod-review-list li').count(), 3);
    assert.equal(await page.locator('.mod-dependency-reason').count(), 1);
    assert.equal(await page.evaluate(() => window.__nativeTest.calls.some(call => call[0] === 'modPrepare' && call[3].length === 2)), true);
    if (locale === 'en_US') {
      await page.evaluate(() => window.__nativeTest.earlyInstallFailure = true);
      await page.locator('.mod-browser-footer .btn-primary').click();
      await page.locator('.mod-review-body .mod-notice').filter({hasText:'Review again'}).waitFor();
      assert.equal(await page.locator('.mod-failed-list li').count(), 0);
      await page.locator('.mod-browser-footer .btn-primary').click();
      await page.locator('.mod-review-body').waitFor();
      assert.equal(await page.evaluate(() => window.__nativeTest.modReviews.length), 2);
      assert.equal(await page.evaluate(() => window.__nativeTest.calls.filter(call => call[0] === 'modPrepare').at(-1)[3].length), 2);
      assert.equal(await page.locator('.mod-review-list li').count(), 3);
      await page.locator('.mod-browser-footer .btn-primary').click();
      await page.waitForFunction(() => document.querySelector('.mod-progress-status')?.textContent === 'Downloading fixture mod');
      assert.equal(await page.locator('progress').evaluate(el => Math.round(el.value)), 33);
      await page.locator('.mod-browser-footer .btn-subtle').click();
      await page.locator('.mod-failed-list li').waitFor();
      assert.equal(await page.locator('.mod-failed-list li').count(), 1);
      assert.equal(await page.locator('.mod-success').textContent(), 'Installed 1 files. They are ready in this instance’s Mods list.');
      assert.equal(await page.evaluate(() => window.__nativeTest.calls.some(call => call[0] === 'modCancel')), true);
      await page.locator('.mod-browser-footer .btn-primary').click();
      await page.locator('.mod-review-body').waitFor();
      assert.equal(await page.evaluate(() => window.__nativeTest.modReviews.length), 3);
      assert.equal(await page.evaluate(() => window.__nativeTest.calls.filter(call => call[0] === 'modPrepare').at(-1)[3].length), 1);
      assert.equal(await page.locator('.mod-review-list li').count(), 1);
    }
    await page.keyboard.press('Escape');
    await modDialog.waitFor({state:'detached'});
    assert.equal(await page.locator('.instance-editor-window').evaluate(el => el.inert), false);
    await page.waitForFunction(() => document.activeElement.matches('.editor-download-mods'));
    await page.locator('.editor-sidebar button[data-section="notes"]').click();
    await page.locator('#editor-notes').fill('Saved notes from the editor');
    await page.locator('.editor-save').click();
    await page.waitForFunction(() => window.__nativeTest.editor.notes === 'Saved notes from the editor');
    await page.locator('#editor-notes').fill('Unwanted unsaved notes');
    await page.keyboard.press('Escape');
    await page.locator('.editor-discard-confirm').waitFor();
    assert.equal(await page.locator('.editor-discard-confirm').getAttribute('role'), 'alertdialog');
    assert.equal(await page.locator('.editor-workspace').evaluate(el => el.inert), true);
    await page.keyboard.press('Shift+Tab');
    assert.equal(await page.locator('.editor-discard-confirm button').last().evaluate(el => el === document.activeElement), true);
    await page.keyboard.press('Tab');
    assert.equal(await page.locator('.editor-discard-confirm button').first().evaluate(el => el === document.activeElement), true);
    await page.screenshot({path:resolve(output, `discard-${locale}.png`)});
    await page.locator('.editor-discard-confirm button').first().click();
    assert.equal(await page.locator('#editor-notes').inputValue(), 'Unwanted unsaved notes');
    await page.locator('.editor-sidebar button[data-section="memory"]').click();
    await page.locator('.editor-discard-confirm button').last().click();
    if (locale === 'en_US') {
      const maximum = page.locator('.editor-fields input').nth(1);
      await maximum.fill('12000');
      assert.equal(await page.locator('.editor-footer button').last().textContent(), 'Save & Close');
      assert.equal(await page.locator('.editor-footer .editor-save').count(), 1);
      const saveButton = await page.locator('.editor-footer .editor-save').boundingBox();
      const closeButton = await page.locator('.editor-footer button').last().boundingBox();
      assert.ok(saveButton.x + saveButton.width <= closeButton.x);
      await maximum.fill('127');
      await page.locator('.editor-footer .editor-save').click();
      assert.equal(await maximum.getAttribute('aria-invalid'), 'true');
      assert.equal(await maximum.evaluate(el => el === document.activeElement), true);
      assert.equal(await page.evaluate(() => window.__nativeTest.editor.settings.maxMemory), 4096);
      await maximum.fill('12000');
      await page.evaluate(() => { window.__nativeTest.editor.saveFailure = {ok:false,error:'Fixture JVM argument rejected',field:'jvmArgs'}; });
      await page.locator('.editor-footer button').last().click();
      assert.equal(await page.locator('.instance-editor-window').count(), 1);
      await page.locator('[data-setting="jvmArgs"] .editor-field-error').waitFor();
      await page.waitForFunction(() => { const el=document.querySelector('[data-setting="jvmArgs"]'); const a=el.getBoundingClientRect(); const b=el.closest('.editor-content').getBoundingClientRect(); return a.top >= b.top && a.top < b.bottom; });
      await page.evaluate(() => { delete window.__nativeTest.editor.saveFailure; });
      await page.locator('.editor-footer .editor-save').click();
      await page.waitForFunction(() => window.__nativeTest.editor.settings.maxMemory === 12000);
      await page.locator('[data-section=memory]').click();
      await maximum.fill('12500');
      await page.evaluate(() => { const {state,host}=window.__nativeTest; state.instances.find(item => item.id === 'fixture-1').running=true; host.stateChanged.emit(structuredClone(state)); });
      await page.waitForFunction(() => document.querySelector('[data-setting="maxMemory"] input').disabled);
      assert.equal(await page.locator('[data-setting="overrideMemory"] input').isDisabled(), true);
      assert.equal(await maximum.inputValue(), '12500');
      await page.evaluate(() => { const {state,host}=window.__nativeTest; state.instances.find(item => item.id === 'fixture-1').running=false; host.stateChanged.emit(structuredClone(state)); });
      await page.waitForFunction(() => !document.querySelector('[data-setting="maxMemory"] input').disabled);
      assert.equal(await maximum.inputValue(), '12500');
    }
    await page.locator('.editor-fields input').first().fill('1024');
    await page.locator('.editor-save').click();
    await page.waitForFunction(() => window.__nativeTest.editor.settings.minMemory === 1024);
    await page.locator('.editor-sidebar button[data-section="log"]').click();
    await page.locator('.editor-console').waitFor();
    if (locale === 'en_US') {
      const reads = await page.evaluate(() => window.__nativeTest.calls.filter(call => call[0] === 'instanceDetails' && call[2] === 'log').length);
      await page.waitForTimeout(2800);
      assert.ok(await page.evaluate(() => window.__nativeTest.calls.filter(call => call[0] === 'instanceDetails' && call[2] === 'log').length) > reads, 'Active console did not refresh');
      await page.evaluate(() => { window.__originalHasFocus = document.hasFocus; document.hasFocus = () => false; window.dispatchEvent(new Event('blur')); });
      const pausedReads = await page.evaluate(() => window.__nativeTest.calls.filter(call => call[0] === 'instanceDetails').length);
      assert.equal(await page.locator('.launcher').evaluate(el => el.classList.contains('is-unfocused')), true);
      assert.equal(await page.locator('.navigation.glass').evaluate(el => getComputedStyle(el).transitionDuration), '0s');
      assert.equal(await page.locator('.navigation.glass').evaluate(el => getComputedStyle(el).backdropFilter), 'none');
      await page.waitForTimeout(2800);
      assert.equal(await page.evaluate(() => window.__nativeTest.calls.filter(call => call[0] === 'instanceDetails').length), pausedReads, 'Unfocused console still refreshed');
      await page.evaluate(() => { document.hasFocus = window.__originalHasFocus; window.dispatchEvent(new Event('focus')); });
      assert.equal(await page.locator('.launcher').evaluate(el => el.classList.contains('is-unfocused')), false);
      assert.equal(await page.locator('.navigation.glass').evaluate(el => getComputedStyle(el).backdropFilter), 'none');
    }
    await page.locator('.editor-toolbar input[type=checkbox]').uncheck();
    assert.equal(await page.locator('.editor-console').evaluate(el => el.classList.contains('wrap-lines')), false);
    await page.locator('.editor-toolbar button').first().click();
    await page.waitForFunction(() => window.__nativeTest.calls.some(call => call[0] === 'instanceCommand' && call[2] === 'copyLog'));
    const consoleHeading = await page.locator('.editor-section-header h3').textContent();
    if (locale !== 'en_US') assert.notEqual(consoleHeading.trim(), 'Console');
    await page.evaluate(() => document.fonts.ready);
    const fontStyle = await page.locator('.editor-section-header h3').evaluate(el => ({family:getComputedStyle(el).fontFamily,weight:getComputedStyle(el).fontWeight}));
    if (['en_US','th'].includes(locale)) { assert.ok(fontStyle.family.includes('K2D')); assert.equal(fontStyle.weight, '600'); }
    const session = await page.context().newCDPSession(page);
    await session.send('DOM.enable'); await session.send('CSS.enable');
    const {root} = await session.send('DOM.getDocument');
    const {nodeId} = await session.send('DOM.querySelector', {nodeId:root.nodeId,selector:'.editor-section-header h3'});
    const {fonts} = await session.send('CSS.getPlatformFontsForNode', {nodeId});
    if (['en_US','th'].includes(locale)) assert.ok(fonts.some(font => font.isCustomFont && font.familyName === 'K2D' && font.postScriptName === 'K2D-SemiBold'), JSON.stringify(fonts));
    await session.detach();
    await page.screenshot({path:resolve(output, `editor-${locale}.png`)});
    await page.locator('.editor-toolbar button').nth(1).click();
    await page.waitForFunction(() => window.__nativeTest.editor.log === '');
    await page.evaluate(() => { window.__nativeTest.editor.failSection = 'worlds'; });
    await page.locator('.editor-sidebar button[data-section="worlds"]').click();
    await page.locator('.editor-error').filter({hasText:'Fixture editor read failed'}).waitFor();
    await page.evaluate(() => { window.__nativeTest.editor.failSection = ''; });
    await page.locator('.editor-error button').click();
    await page.locator('.editor-error').waitFor({state:'detached'});
    for (const section of ['versions','resourcepacks','shaderpacks','worlds','screenshots','otherlogs']) {
      const tab = page.locator('.editor-sidebar button[data-section="' + section + '"]');
      await tab.click();
      const label = await tab.textContent();
      await page.locator('.editor-section-header h3').filter({hasText:label}).waitFor();
      if (locale !== 'en_US') assert.ok(!['Versions','Resource packs','Shader packs','Worlds','Screenshots','Other logs'].includes(label.trim()), 'Untranslated editor tab');
    }
    for (const [width,height] of [[640,480],[1920,1080]]) {
      await page.setViewportSize({width,height});
      const footer = await page.locator('.editor-footer button').last().boundingBox();
      assert.ok(footer && footer.x + footer.width <= width && footer.y + footer.height <= height, `Editor footer clipped at ${width}x${height}`);
      assert.equal(await page.locator('.instance-editor-window').evaluate(el => el.scrollWidth > el.clientWidth), false);
    }
    await page.setViewportSize({width:1100,height:750});
    await page.locator('.editor-sidebar button[data-section="log"]').click();
    await page.locator('.editor-section-header h3').filter({hasText:await page.locator('.editor-sidebar button[data-section="log"]').textContent()}).waitFor();
    await page.waitForFunction(() => document.querySelector('.editor-content').getAttribute('aria-busy') === 'false');
    await page.locator('.editor-footer button').first().focus();
    await page.keyboard.press('Tab'); await page.keyboard.press('Tab');
    assert.equal(await page.locator('.instance-editor-window button').first().evaluate(el => el === document.activeElement), true);
    await page.keyboard.press('Escape');
    await page.locator('.instance-editor-window').waitFor({state:'detached'});
    await page.waitForFunction(() => document.querySelectorAll('.instance-select')[1] === document.activeElement);
    if (locale === 'en_US') {
      await page.locator('.instance-select').nth(1).click({button:'right'});
      await page.locator('.instance-context-menu button').nth(1).click();
      await page.locator('.editor-sidebar button[data-section="notes"]').click();
      await page.locator('#editor-notes').fill('Saved and closed');
      await page.locator('.editor-footer button').last().click();
      await page.locator('.instance-editor-window').waitFor({state:'detached'});
      assert.equal(await page.evaluate(() => window.__nativeTest.editor.notes), 'Saved and closed');
    }
    const readsBeforeClose = await page.evaluate(() => window.__nativeTest.calls.filter(call => call[0] === 'instanceDetails').length);
    await page.waitForTimeout(2700);
    assert.equal(await page.evaluate(() => window.__nativeTest.calls.filter(call => call[0] === 'instanceDetails').length), readsBeforeClose);
    await page.locator('.instance-row').first().hover();
    await page.waitForTimeout(300);
    const hoverBounds = await page.locator('.instance-row').first().evaluate(row => { const bounds = row.getBoundingClientRect(); const list = row.closest('.instance-list').getBoundingClientRect(); return {right:bounds.right,left:bounds.left,listRight:list.right,listLeft:list.left}; });
    assert.ok(hoverBounds.right <= hoverBounds.listRight + 1 && hoverBounds.left >= hoverBounds.listLeft - 1, 'Hovered instance row is clipped');
    for (const [index, command] of [[0,'launch'], [2,'folder'], [4,'rename'], [5,'changeGroup'], [6,'copy'], [7,'export'], [8,'delete']]) {
      await page.locator('.instance-select').filter({hasText:'Test fixture 01'}).click({button:'right'});
      await page.locator('.instance-context-menu button').nth(index).click();
      await page.waitForFunction(command => window.__nativeTest.calls.at(-1)?.[0] === command, command);
      assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.at(-1)), [command, 'fixture-1']);
    }
    await page.locator('.instance-select').filter({hasText:'Test fixture 01'}).click({button:'right'});
    await page.locator('.instance-context-menu button').nth(3).click();
    await page.waitForFunction(() => window.__nativeTest.state.instances.find(i => i.id === 'fixture-1').pinned);
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.at(-1)), ['preference', 'pin', {id:'fixture-1', pinned:true}]);
    await page.evaluate(() => { window.__nativeTest.state.instances.find(i => i.id === 'fixture-1').running = true; window.__nativeTest.host.stateChanged.emit(structuredClone(window.__nativeTest.state)); });
    await page.locator('.instance-select').filter({hasText:'Test fixture 01'}).click({button:'right'});
    await page.locator('.instance-context-menu button').nth(9).click();
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.at(-1)), ['kill', 'fixture-1']);
    await page.evaluate(() => { window.__nativeTest.state.instances.find(i => i.id === 'fixture-1').running = false; window.__nativeTest.host.stateChanged.emit(structuredClone(window.__nativeTest.state)); });
    await page.locator('.instance-select').nth(2).focus(); await page.keyboard.press('Shift+F10');
    await page.locator('.instance-context-menu').waitFor(); await page.keyboard.press('Escape');
    await page.waitForFunction(() => document.querySelectorAll('.instance-select')[2] === document.activeElement);
    assert.equal(await page.locator('.instance-select').nth(2).evaluate(el => el === document.activeElement), true);
    await page.evaluate(() => window.__nativeTest.host.accountsRequested.emit());
    await page.locator('.empty-accounts').waitFor();
    assert.equal(await page.locator('.modal-footer .btn-primary').evaluate(el => el === document.activeElement), true);
    if (['en_US','th'].includes(locale)) {
      const body = await page.locator('.empty-accounts p').evaluate(el => ({family:getComputedStyle(el).fontFamily,weight:getComputedStyle(el).fontWeight}));
      assert.ok(body.family.includes('K2D')); assert.equal(body.weight, '400');
      const regularSession = await page.context().newCDPSession(page);
      await regularSession.send('DOM.enable'); await regularSession.send('CSS.enable');
      const {root} = await regularSession.send('DOM.getDocument');
      const {nodeId} = await regularSession.send('DOM.querySelector', {nodeId:root.nodeId,selector:'.empty-accounts p'});
      const {fonts} = await regularSession.send('CSS.getPlatformFontsForNode', {nodeId});
      assert.ok(fonts.some(font => font.isCustomFont && font.postScriptName === 'K2D-Regular'), JSON.stringify(fonts));
      await regularSession.detach();
    }
    await page.waitForTimeout(300);
    await page.screenshot({path:resolve(output, `accounts-${locale}.png`)});
    await page.locator('.modal-footer .btn-primary').click();
    assert.equal(await page.evaluate(() => window.__nativeTest.calls.at(-1)[0]), 'addMicrosoft');
    await page.keyboard.press('Tab'); await page.keyboard.press('Tab');
    assert.equal(await page.locator('.modal-close-btn').evaluate(el => el === document.activeElement), true);
    await page.keyboard.press('Escape');
    await page.locator('.empty-accounts').waitFor({state:'detached'});
    await page.locator('.account-actions .settings-button').click();
    await page.locator('.settings-tab-btn').nth(1).click();
    await page.locator('.java-options').waitFor();
    assert.equal(await page.locator('.wordmark').textContent(), ({en_US:'Welcome!',th:'ยินดีต้อนรับ!','zh_CN':'欢迎！','zh_TW':'歡迎！'})[locale]);
    await page.locator('.settings-tab-btn[data-tab=memory]').click();
    assert.equal(await page.locator('.ram-preset').count(), 16);
    assert.equal(await page.locator('.ram-preset.safe').count(), 8);
    assert.equal(await page.locator('.ram-preset.caution').count(), 6);
    assert.equal(await page.locator('.ram-preset.danger').count(), 2);
    await page.locator('.ram-preset').last().scrollIntoViewIfNeeded();
    await page.screenshot({path:resolve(output, `memory-32gb-${locale}.png`)});
    await page.locator('.ram-preset').last().click();
    assert.equal(await page.evaluate(() => window.__nativeTest.state.launcherSettings.maxMem), 32768);
    await page.evaluate(() => { window.__nativeTest.state.totalMemoryMb = 16384; window.__nativeTest.host.stateChanged.emit(structuredClone(window.__nativeTest.state)); });
    await page.waitForFunction(() => document.querySelectorAll('.ram-preset:disabled').length === 8);
    const maxMemory = page.locator('.settings-dialog input[type="number"]').first();
    await maxMemory.fill('32768'); await maxMemory.press('Tab');
    assert.equal(await page.evaluate(() => window.__nativeTest.calls.at(-1)[2]), 32768);
    await page.evaluate(() => { window.__nativeTest.state.totalMemoryMb = 32768; window.__nativeTest.state.accountName = 'AwakePlayer'; window.__nativeTest.host.stateChanged.emit(structuredClone(window.__nativeTest.state)); });
    await page.waitForFunction(() => document.querySelector('.wordmark').textContent.includes('AwakePlayer'));
    await page.locator('.settings-tab-btn[data-tab=java]').click();
    assert.equal(await page.locator('.java-option').count(), 8);
    await page.locator('.modal-overlay').evaluate(async el => {
      await document.fonts.ready;
      await Promise.all(el.getAnimations({subtree: true}).map(animation => animation.finished));
    });
    await page.evaluate(() => {
      const host = window.__nativeTest.host;
      const select = host.setJavaProfile.bind(host);
      window.__nativeTest.selectJavaImmediately = select;
      host.setJavaProfile = (id, profile, cb) => select(id, profile, result => setTimeout(() => cb(result), 180));
    });
    for (const profile of ['minecraft', 'awake', 'graalvm', 'zulu']) {
      const frames = await page.evaluate(profile => new Promise(resolve => {
        const pane = document.querySelector('.settings-content-pane');
        const grid = document.querySelector('.java-options');
        const description = document.querySelector('.java-picker-description');
        const memory = document.querySelector('.setting-block');
        const samples = [];
        const start = performance.now();
        const sample = () => {
          samples.push([grid.getBoundingClientRect().y, description.getBoundingClientRect().height,
            memory.getBoundingClientRect().y, pane.scrollTop, Number(getComputedStyle(grid.firstElementChild).opacity)]);
          if (performance.now() - start < 400) requestAnimationFrame(sample);
          else resolve(samples);
        };
        sample();
        document.querySelector(`[data-java-profile="${profile}"]`).click();
      }), profile);
      for (const [column, label] of ['choices position', 'description height', 'arguments position', 'scroll position', 'choice opacity'].entries()) {
        const values = frames.map(frame => frame[column]);
        assert.ok(Math.max(...values) - Math.min(...values) < .1, `${locale}/${profile}: Java ${label} flickers (${Math.min(...values)} to ${Math.max(...values)})`);
      }
    }
    await page.evaluate(() => { window.__nativeTest.host.setJavaProfile = window.__nativeTest.selectJavaImmediately; });
    await page.locator('[data-java-profile="zulu"]').click();
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.at(-1)), ['setJavaProfile', '', 'zulu']);
    await page.screenshot({path:resolve(output, `java-global-${locale}.png`)});
    if (locale !== 'en_US') assert.notEqual((await page.locator('.java-picker-heading h3').textContent()).trim(), 'Java runtime');
    await page.locator('[data-java-profile="awake"]').focus(); await page.keyboard.press('Enter');
    await page.waitForFunction(() => window.__nativeTest.globalJava.profile === 'awake');
    await page.locator('.settings-tab-btn').first().click();
    await page.locator('.settings-tab-btn').nth(3).click();
    await page.locator('#gpu-preference').waitFor();
    assert.equal(await page.locator('.gpu-devices li').count(), 2);
    await chooseDropdown(page, 'gpu-preference', 'highPerformance');
    await page.waitForFunction(() => window.__nativeTest.state.gpuMode === 'highPerformance');
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.calls.at(-1)), ['setGpuPreference','highPerformance']);
    await page.screenshot({path:resolve(output, `gpu-global-${locale}.png`)});
    await page.locator('.settings-tab-btn').first().click();
    for (const code of ['zh-CN','zh-TW','th','en']) {
      await page.locator('#settings-lang').click();
      await page.locator('#settings-language-' + code).click();
      await page.waitForFunction(code => document.documentElement.lang === code, code);
      assert.equal(await page.locator('#settings-lang').getAttribute('aria-expanded'), 'false');
    }
    await page.locator('#settings-lang').focus(); await page.keyboard.press('ArrowDown'); await page.keyboard.press('End'); await page.keyboard.press('Enter');
    await page.waitForFunction(() => document.documentElement.lang === 'zh-TW');
    await page.locator('#settings-lang').click(); await page.screenshot({path:resolve(output, `language-${locale}.png`)});
    await page.keyboard.press('Escape'); assert.equal(await page.locator('.settings-dialog').isVisible(), true);
    await page.keyboard.press('Escape');
    await page.locator('.creation-actions button').first().click();
    await page.locator('.version-choice').first().waitFor();
    await page.locator('.create-modal-footer button[type=submit]').click();
    const custom = await page.evaluate(() => window.__nativeTest.calls.at(-1));
    assert.equal(custom[0], 'createQuick'); assert.equal(JSON.parse(custom[1]).version, '1.21.1');
    await page.locator('.creation-actions button').first().click();
    for (const provider of ['curseforge','modrinth','atlauncher','ftb','ftb-legacy','ftb-app','technic']) {
      await page.locator('.platform-tab[data-source="' + provider + '"]').click();
      await page.waitForFunction(provider => document.querySelector('.modpack-info h4')?.textContent === provider + ' API fixture 0', provider);
      assert.equal(await page.locator('.create-modal-footer button[type=submit]').isDisabled(), true);
      await page.locator('.modpack-card button').first().click();
      await page.locator('#pack-version option').waitFor({state:'attached'});
      assert.equal(await page.locator('#pack-version').inputValue(), 'release-123');
      assert.equal(await page.locator('.create-modal-footer button[type=submit]').isEnabled(), true);
      if (provider === 'curseforge') {
        await page.locator('.catalog-more').click();
        await page.waitForFunction(() => document.querySelectorAll('.modpack-card').length === 2);
        await page.screenshot({path:resolve(output, `provider-${locale}.png`)});
      }
    }
    await page.locator('.create-modal-footer button[type=submit]').click();
    const install = await page.evaluate(() => window.__nativeTest.calls.at(-1));
    assert.equal(install[0], 'installPack'); assert.equal(JSON.parse(install[1]).provider, 'technic'); assert.equal(JSON.parse(install[1]).versionId, 'release-123');
    await page.locator('.creation-actions button').first().click();
    await page.locator('.platform-tab[data-source="modrinth"]').click();
    await page.locator('.platform-content input[type=search]').fill('fail');
    await page.getByText('Test provider unavailable').waitFor();
    assert.equal(await page.locator('.modpack-card').count(), 0);
    await page.locator('.platform-content input[type=search]').fill('empty');
    await page.waitForFunction(() => !document.querySelector('.modpack-list-container').getAttribute('aria-busy') || document.querySelector('.modpack-list-container').getAttribute('aria-busy') === 'false');
    assert.equal(await page.locator('.modpack-card').count(), 0);
    await page.locator('.platform-content input[type=search]').fill('slow');
    await page.waitForFunction(() => window.__nativeTest.calls.some(call => call[0] === 'searchPacks' && call[2] === 'slow'));
    await page.locator('.platform-tab[data-source="curseforge"]').click();
    await page.waitForFunction(() => document.querySelector('.modpack-info h4')?.textContent?.startsWith('curseforge'));
    await page.waitForTimeout(1100);
    assert.equal(await page.locator('.modpack-info h4').first().textContent(), 'curseforge API fixture 0');
    for (const [width,height] of [[640,480],[1920,1080]]) {
      await page.setViewportSize({width,height});
      const footer = await page.locator('.create-modal-footer button[type=submit]').boundingBox();
      assert.ok(footer && footer.x + footer.width <= width && footer.y + footer.height <= height, `Create footer clipped at ${width}x${height}`);
      assert.equal(await page.locator('.create-instance-window').evaluate(el => el.scrollWidth > el.clientWidth), false);
    }
    await page.keyboard.press('Escape');
    await page.locator('.creation-actions button').nth(1).click();
    await page.locator('.import-drop-zone').click();
    await page.locator('#import-url').waitFor();
    await page.waitForFunction(() => document.querySelector('#import-url').value.startsWith('file:'));
    await page.locator('.create-modal-footer button[type=submit]').click();
    const imported = await page.evaluate(() => window.__nativeTest.calls.at(-1));
    assert.equal(imported[0],'importArchive'); assert.equal(JSON.parse(imported[1]).url,'file:///C:/test/fixture.mrpack');
    await page.close();
  }
  const page = await browser.newPage();
  await page.goto(`${origin}/?count=0`); await page.locator('.empty-state').waitFor();
  await page.setViewportSize({width:1320,height:780});
  await page.locator('.account-actions .settings-button').click();
  await page.locator('.settings-tab-btn').nth(4).click();
  assert.equal(await page.locator('.settings-dialog .update-versions dd').first().textContent(), '0.3.0');
  assert.equal(await page.locator('.settings-dialog .update-versions dd').nth(1).textContent(), '0.5.0');
  assert.ok((await page.locator('.settings-dialog .update-notes p').textContent()).includes('<script>'));
  await page.locator('.settings-dialog .update-footer .btn-primary').click();
  assert.equal(await page.evaluate(() => window.__nativeTest.calls.some(call => call[0] === 'checkForUpdates')), true);
  await page.screenshot({path:resolve(output, 'settings-updates.png')});
  await page.locator('.settings-dialog > .modal-header .modal-close-btn').click();
  await page.evaluate(() => {
    const {host,state} = window.__nativeTest;
    const entry = {id:'current/skin-fixture',name:'Saved skin',variant:'SLIM',textureHash:'a'.repeat(64),textureUrl:'awake://ui/images/0123456789abcdef.png',previewUrl:''};
    const minecraftDefault = {...entry,id:'default/steve/CLASSIC',name:'Steve',variant:'CLASSIC',textureHash:'b'.repeat(64)};
    const skin = {ok:true,accountId:'skin-fixture',editable:true,current:entry,minecraftDefault,defaults:[minecraftDefault],saved:[],capes:[{id:'pan',name:'Pan',textureUrl:entry.textureUrl}],capeId:'pan'};
    window.__nativeTest.skinCalls = [];
    host.skinState = (id,cb) => cb(structuredClone(skin));
    host.skinCommand = (request,id,command,payload,cb) => {
      window.__nativeTest.skinCalls.push([command,payload]);
      if (command === 'saveLocal') {
        skin.saved.push({...skin.current,id:'local/fixture',name:payload.name,variant:payload.variant});
      } else if (command === 'reset') {
        skin.current = {...minecraftDefault,id:entry.id,name:'Saved Minecraft default'};
        skin.capeId = payload.capeId;
        skin.capes[0].textureUrl = '';
      } else if (command === 'capes') skin.capes[0].textureUrl = entry.textureUrl;
      cb({ok:true}); host.catalogFinished.emit(request,structuredClone(skin));
    };
    state.accounts = [{id:'skin-fixture',name:'Fixture',active:true,valid:true,type:'microsoft'}];
    state.accountName = 'Fixture'; host.stateChanged.emit(structuredClone(state));
  });
  await page.locator('.welcome-name').click();
  await page.waitForFunction(() => document.querySelector('.skin-canvas')?.dataset.layers);
  assert.equal(await page.locator('[data-skin-part]').count(), 7);
  for (const part of ['cape', 'body-overlay', 'left-arm-overlay', 'right-arm-overlay', 'left-leg-overlay', 'right-leg-overlay', 'head-overlay']) {
    const control = page.locator(`[data-skin-part="${part}"]`);
    assert.equal(await control.getAttribute('aria-pressed'), 'true');
    await control.click();
    await page.waitForFunction(part => JSON.parse(document.querySelector('.skin-canvas').dataset.layers)[part] === false, part);
    assert.deepEqual(await page.evaluate(() => window.__nativeTest.skinCalls), []);
    assert.equal(await page.locator('.skins-dialog .btn-primary').isDisabled(), true);
    await control.click();
  }
  const stageBounds = await page.locator('.skin-stage').boundingBox(), optionsBounds = await page.locator('.skin-layer-options').boundingBox();
  assert.ok(stageBounds && optionsBounds && optionsBounds.x >= stageBounds.x + stageBounds.width);
  await page.screenshot({path:resolve(output, 'skin-parts.png')});
  await page.getByRole('button',{name:'Classic',exact:true}).click();
  await page.locator('.skin-local-save input').fill('My local skin');
  await page.getByRole('button',{name:'Save locally',exact:true}).click();
  await page.getByText('Saved to your local library.',{exact:true}).waitFor();
  assert.equal(await page.locator('.skin-library-grid .skin-thumbnail-canvas').count(), 1);
  assert.equal(await page.locator('canvas.skin-thumbnail-canvas').count(), 0);
  await page.waitForFunction(() => [...document.querySelectorAll('img.skin-thumbnail-canvas')].every(image => image.complete && image.naturalWidth > 0));
  const thumbnails = await page.locator('img.skin-thumbnail-canvas').evaluateAll(images => images.map(image => image.src));
  await page.evaluate(async () => {
    const scroller = document.querySelector('.skin-tools');
    for (let step = 0; step < 30; step++) {
      scroller.scrollTop = step % 2 ? 0 : scroller.scrollHeight;
      await new Promise(requestAnimationFrame);
    }
  });
  await page.mouse.wheel(0, 1800);
  await page.mouse.wheel(0, -1800);
  assert.equal(await page.locator('.skins-dialog').isVisible(), true);
  assert.deepEqual(await page.locator('img.skin-thumbnail-canvas').evaluateAll(images => images.map(image => image.src)), thumbnails);
  assert.equal(await page.locator('.skin-selected-name').textContent(), 'Saved skin');
  assert.equal(await page.locator('.skin-canvas').getAttribute('data-variant'), 'CLASSIC');
  assert.equal(await page.locator('.skins-dialog .btn-primary').isEnabled(), true);
  assert.deepEqual(await page.evaluate(() => window.__nativeTest.skinCalls.map(call => call[0])), ['saveLocal']);
  await page.locator('.skin-library-grid button').click();
  assert.equal(await page.locator('.skin-selected-name').textContent(), 'My local skin');
  await page.locator('.skin-reset-current').click();
  await page.evaluate(() => window.__nativeTest.skinCalls.length = 0);

  await page.locator('.skin-reset-minecraft').click();
  assert.deepEqual(await page.evaluate(() => window.__nativeTest.skinCalls), []);
  assert.equal(await page.locator('.skins-dialog .btn-primary').isEnabled(), true);
  await page.locator('.skin-reset-current').click();
  assert.equal(await page.locator('.skin-selected-name').textContent(), 'Saved skin');
  assert.equal(await page.locator('.skins-dialog .btn-primary').isDisabled(), true);
  await page.locator('.skin-reset-minecraft').click();
  await page.locator('.skins-dialog .btn-primary').click();
  await page.getByText('Your Minecraft skin has been updated.').waitFor();
  assert.deepEqual(await page.evaluate(() => window.__nativeTest.skinCalls.map(call => call[0])), ['reset','capes']);
  assert.equal(await page.locator('.skin-cape-image').evaluate(el => el.style.backgroundImage.includes('awake://ui/images/')), true);
  await page.getByRole('button',{name:'Slim',exact:true}).click();
  await page.getByRole('button',{name:'No cape',exact:true}).click();
  await page.locator('.skin-reset-current').click();
  assert.equal(await page.locator('.skin-selected-name').textContent(), 'Saved Minecraft default');
  assert.equal(await page.getByRole('button',{name:'Pan',exact:true}).getAttribute('aria-pressed'), 'true');
  assert.equal(await page.locator('.skins-dialog .btn-primary').isDisabled(), true);
  await page.keyboard.press('Escape');
  await page.goto(`${origin}/?disconnected=1`); await page.locator('.connection-error').waitFor();
  assert.equal(await page.locator('.instance-select').count(),0); await page.close();
  assert.deepEqual(errors, []); assert.deepEqual(requests, []);
  console.log('Browser checks passed: mod search, versions, cross-provider queue, dependency review, progress/cancel with retained completion and fresh retry review in four locales; wide/narrow layout and modal focus/inert; existing skin, editor, settings, context, provider, import and disconnected flows.');
} finally { await browser.close(); await new Promise(resolve => server.close(resolve)); }
