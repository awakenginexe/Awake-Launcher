import { createServer } from 'node:http';
import { readFile } from 'node:fs/promises';
import { extname, resolve } from 'node:path';
import { createRequire } from 'node:module';
import { cover, icon, skin } from './covers.mjs';

const { chromium } = createRequire(import.meta.url)(process.env.AWAKE_TEST_PLAYWRIGHT || 'playwright');

/** Runs in the page before the application and stands in for the native side. A test can put `__state`, `__editor`, `__packs`, `__versions` or `__minecraft` on the window first. */
function installNative() {
  const options = new URLSearchParams(location.search);
  if (options.has('disconnected')) return;
  const signal = () => ({ listeners: [], connect(fn) { this.listeners.push(fn); }, disconnect(fn) { this.listeners = this.listeners.filter(item => item !== fn); }, emit(...args) { this.listeners.forEach(fn => fn(...args)); } });
  const coverUrl = seed => 'awake://ui/covers/' + String(seed).padStart(32, '0') + '-1';
  // The awake: scheme only exists in the launcher, so its images are requested from the test server instead.
  for (const name of ['src', 'srcset']) {
    const property = Object.getOwnPropertyDescriptor(HTMLImageElement.prototype, name);
    Object.defineProperty(HTMLImageElement.prototype, name, {...property, set(value) { property.set.call(this, String(value).replaceAll('awake://ui/', '/ui/')); }});
  }
  const count = Number(options.get('count') ?? 50);
  const state = { instances: Array.from({length: count}, (_, i) => ({id: 'fixture-' + i, name: 'Test fixture ' + String(i).padStart(2, '0'), group: i % 2 ? 'Test group' : '', minecraftVersion: '1.21.1', loader: '', loaderVersion: '', iconUrl: '', pinned: false, canLaunch: true, running: false, broken: false, lastLaunch: 0, totalTimePlayed: 0})), selectedId: count ? 'fixture-0' : '', locale: options.get('locale') || 'en_US', reducedMotion: false, compact: false, sortMode: 'Name', accountName: '' };
  state.totalMemoryMb = Number(options.get('ram') || 32768);
  state.deletion = {active:options.has('deleting'),id:'fixture-0',name:'Deleting fixture instance'};
  state.launcherSettings = {maxMem:8192,minMem:512,jvmPreset:'balanced',jvmArgs:'',version:'0.5.0'};
  state.updates = {status: options.get('updateStatus') || 'idle', currentVersion:'4.0.0', latestVersion:'4.1.0', notes:'Browser test fixture: improved launcher updates. <script>window.__unsafeNotes = true</script>', error:'Network error fixture', automatic:true, canInstall:!options.has('portable'), progress:43, portable:options.has('portable'), presentation:options.has('updates') ? 1 : 0, setupUrl:'https://github.com/awakenginexe/Awake-Launcher/releases/download/v0.5.0/Awake-Launcher-v0.5.0-Windows-x64-Setup.exe', portableUrl:'https://github.com/awakenginexe/Awake-Launcher/releases/download/v0.5.0/Awake-Launcher-v0.5.0-Windows-x64.zip', releaseUrl:'https://github.com/awakenginexe/Awake-Launcher/releases/tag/v0.5.0'};
  Object.assign(state, window.__state);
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
    stateChanged: signal(), modProgress: signal(), operationFailed: signal(), catalogFinished: signal(), editorChanged: signal(), editorRequested: signal(), accountsRequested: signal(),
    instanceDetails(id, section, cb) {
      window.__nativeTest.calls.push(['instanceDetails', id, section]);
      const editor = window.__nativeTest.editor;
      if (editor.failSection === section) { cb({ok:false,error:'Fixture editor read failed'}); return; }
      const deliver = () => cb({ok:true, name:'Test fixture', section, pack:section === 'versions' ? editor.pack : undefined, running:Boolean(editor.running) || section === 'log', ...editor.sections?.[section], rows:section === 'mods' ? editor.mods : editor.sections?.[section]?.rows ?? (section === 'versions' ? [{id:'minecraft',name:'Minecraft',detail:'1.21.1'}] : []), text:section === 'notes' ? editor.notes : section === 'log' ? editor.log : '', settings:section === 'settings' ? editor.settings : undefined,jvmConfig:{local:editor.localJvm || {jvmPreset:'custom',jvmArgs:''},global:{jvmPreset:state.launcherSettings.jvmPreset,jvmArgs:state.launcherSettings.jvmArgs}}});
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
    frontendReady(cb) { cb(); },
    selectInstance(id, cb) { state.selectedId = id; this.stateChanged.emit(structuredClone(state)); cb({ok:true}); },
    launchInstance(id, cb) { if (options.has('gpuDiscovery') && !state.gpuReady && !state.gpuSeen) { cb({ok:true,gpuDiscoveryRequired:true}); return; } if (options.has('gpuPrompt') && !state.gpuSeen && Number(options.get('gpuCount') || 2) > 1) { this.gpuSettings(gpuSettings => cb({ok:true,gpuChoiceRequired:true,gpuSettings})); return; } window.__nativeTest.calls.push(['launch', id]); cb({ok:true}); },
    invokeAction(action, id, cb) { window.__nativeTest.calls.push([action, id]); if (action === 'checkForUpdates') { state.updates.presentation++; state.updates.status = 'checking'; this.stateChanged.emit(structuredClone(state)); setTimeout(() => {state.updates.status = 'upToDate'; this.stateChanged.emit(structuredClone(state));}, 200); } cb({ok:true}); },
    setPreference(key, value, cb) {
      window.__nativeTest.calls.push(['preference', key, value]);
      if (key === 'pin') state.instances.find(i => i.id === value.id).pinned = value.pinned;
      else if (key === 'language') state.locale = value;
      else if (['maxMem','minMem','jvmArgs','jvmPreset','gameWidth','gameHeight','maximizeGame','closeOnLaunch'].includes(key)) state.launcherSettings[key] = value;
      else state[key] = value;
      this.stateChanged.emit(structuredClone(state)); cb({ok:true});
    },
    minecraftVersions(id, cb) { cb({ok:true}); this.catalogFinished.emit(id, {ok:true, minecraftVersions:window.__minecraft ?? [{version:'1.21.1',released:'2024-08-08',type:'release',recommended:true}]}); },
    searchPacks(id, provider, query, offset, cb) {
      window.__nativeTest.calls.push(['searchPacks', provider, query, offset]); cb({ok:true});
      setTimeout(() => this.catalogFinished.emit(id, query === 'fail' ? {ok:false,error:'Test provider unavailable'} : {ok:true,hasMore:offset === 0,packs:query === 'empty' ? [] : window.__packs ?? [{id:provider + '-' + offset,name:provider + ' API fixture ' + offset,author:'Test API',description:'Fixture for real bridge wiring',downloads:'42',icon:'',minecraft:'1.21.1',loader:'Fabric'}]}), query === 'slow' ? 1000 : 20);
    },
    packVersions(id, provider, packId, cb) { cb({ok:true}); this.catalogFinished.emit(id, {ok:true,versions:window.__versions ?? [{id:'release-123',name:'Actual API release',minecraft:'1.21.1',loader:'Fabric',date:'2026-10-12',releaseType:'release'},{id:'beta-124',name:'Beta API release',minecraft:'1.21.1',loader:'Fabric',date:'2026-10-20',releaseType:'beta'}]}); },
    packDetails(id, provider, packId, cb) {
      window.__nativeTest.calls.push(['packDetails', provider, packId]); cb({ok:true});
      setTimeout(() => this.catalogFinished.emit(id, {
        ok: true,
        details: window.__packDetails ?? {
          summary: 'Rich overview fixture for Discover modal.',
          blocks: [
            { type: 'heading', text: 'Highlights' },
            { type: 'paragraph', text: 'Explore the curated modpack with optimized performance and balanced progression.' },
            { type: 'list', items: ['Pre-configured performance mods', 'Curated quests and progression', 'Balanced world generation'] }
          ],
          media: [
            { kind: 'image', url: coverUrl(1) + '/640.webp', title: 'Featured screenshot' },
            { kind: 'video', url: coverUrl(2) + '/640.webp', title: 'Showcase trailer', videoUrl: 'https://www.youtube.com/watch?v=dQw4w9WgXcQ' }
          ],
          links: {
            website: 'https://modrinth.com/modpack/fixture',
            source: 'https://github.com/example/fixture'
          }
        }
      }), 10);
    },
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
    coverCommand(id, instance, command, cb) {
      window.__nativeTest.calls.push(['coverCommand', instance, command]); cb({ok:true});
      Object.assign(state.instances.find(item => item.id === instance), {customCover:command === 'browse', coverUrl:coverUrl(command === 'browse' ? 7 : 1)});
      this.stateChanged.emit(structuredClone(state));
      this.catalogFinished.emit(id, {ok:true});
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
  window.__nativeTest = {calls: [], modReviews:[], modActive:null, earlyInstallFailure:false, state, host, globalJava:{ok:true,profile:'awake',globalProfile:'awake',inherited:false,path:'',version:'',vendor:'',majors:[],running:false},instanceJava:{ok:true,profile:'awake',globalProfile:'awake',inherited:true,path:'',version:'',vendor:'',majors:[21],running:false},editor:{mods:[{id:'test.jar',name:'Test mod',detail:'test.jar',enabled:true,status:'Enabled'}],notes:'Existing notes',log:'[12:00:00] Minecraft test console',settings:{minMemory:512,maxMemory:4096,width:854,height:480,fullscreen:false,overrideMemory:true,overrideWindow:true,jvmArgs:'',jvmPreset:'balanced',useGlobalJvmArgs:true}}}; window.qt = {webChannelTransport: {}};
  Object.assign(window.__nativeTest.editor, window.__editor);
  window.QWebChannel = class { constructor(transport, callback) { callback({objects:{awake:host}}); } };
}

const types = { '.html': 'text/html', '.js': 'application/javascript', '.css': 'text/css', '.svg': 'image/svg+xml', '.png': 'image/png' };
export async function start() {
  const dist = resolve('dist');
  const server = createServer(async (request, response) => {
    const { pathname } = new URL(request.url, 'http://127.0.0.1');
    const send = (type, body) => response.setHeader('Content-Type', type).end(body);
    if (pathname === '/favicon.ico') { response.writeHead(204).end(); return; }
    if (pathname === '/qwebchannel.js') { send(types['.js'], `(${installNative})();`); return; }
    const image = /^\/ui\/(covers|images)\/(icon-|skin-)?(\d+)(?:-\d+)?(?:\/(320|640|1280)\.webp|\.png)$/.exec(pathname);
    if (image) { send(types['.png'], image[1] === 'covers' ? cover(Number(image[3]), Number(image[4])) : image[2] === 'icon-' ? icon(Number(image[3])) : skin(Number(image[3]))); return; }
    const path = resolve(dist, '.' + (pathname === '/' ? '/index.html' : pathname));
    if (!path.startsWith(dist + '/') && !path.startsWith(dist + '\\')) { response.writeHead(403).end(); return; }
    try { send(types[extname(path)] || 'application/octet-stream', await readFile(path)); }
    catch { response.writeHead(404).end(); }
  });
  await new Promise(ready => server.listen(0, '127.0.0.1', ready));
  const browser = await chromium.launch({ headless: true, channel: process.env.AWAKE_TEST_BROWSER || 'chrome' });
  return { browser, origin: `http://127.0.0.1:${server.address().port}`, async close() { await browser.close(); server.closeAllConnections(); await new Promise(done => server.close(done)); } };
}
