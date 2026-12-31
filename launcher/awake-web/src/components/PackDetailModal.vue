<script setup lang="ts">
import { computed, ref, watch } from 'vue';
import type { PackDetails, PackEntry, PackMediaItem, PackVersion } from '../bridge/catalog.ts';
import type { Locale, MessageKey } from '../i18n/catalogs.ts';
import AppDialog from './AppDialog.vue';
import Icon from './Icon.vue';
import LoadingSkeleton from './LoadingSkeleton.vue';

const props = defineProps<{
  pack: PackEntry;
  providerIcon: string;
  groups: string[];
  enabled: boolean;
  locale: Locale;
  versions: PackVersion[];
  versionsLoading: boolean;
  versionError: string;
  details: PackDetails | null;
  detailsLoading: boolean;
  t: (key: MessageKey) => string;
}>();

const emit = defineEmits<{
  (event: 'close'): void;
  (event: 'retryVersions'): void;
  (event: 'install', payload: { versionId: string; name: string; group: string }): void;
}>();

const dialogRef = ref<InstanceType<typeof AppDialog>>();
const versionId = ref('');
const versionQuery = ref('');
const name = ref('');
const group = ref('');
const mediaIndex = ref(0);
const mediaDirection = ref<'next' | 'prev'>('next');
const failedIcon = ref(false);
const failedMedia = ref(new Set<string>());

const iconSrc = computed(() => (props.pack.icon && !failedIcon.value ? props.pack.icon : props.providerIcon));

const media = computed<PackMediaItem[]>(() => {
  const items = props.details?.media ?? [];
  return items.filter(item => item.kind === 'video' || (item.url && !failedMedia.value.has(item.url)));
});

const activeMedia = computed<PackMediaItem | null>(() => {
  if (!media.value.length) return null;
  const idx = Math.min(Math.max(mediaIndex.value, 0), media.value.length - 1);
  return media.value[idx] ?? null;
});
const activeMediaKey = computed(() => `${mediaIndex.value}-${activeMedia.value?.url || activeMedia.value?.videoUrl || ''}`);

const links = computed(() => {
  const l = props.details?.links;
  if (!l) return [];
  const items: { key: MessageKey; url: string }[] = [];
  if (l.website) items.push({ key: 'website', url: l.website });
  if (l.source) items.push({ key: 'source', url: l.source });
  if (l.wiki) items.push({ key: 'wiki', url: l.wiki });
  if (l.issues) items.push({ key: 'issues', url: l.issues });
  return items;
});

const filteredVersions = computed(() => {
  const q = versionQuery.value.trim().toLowerCase();
  if (!q) return props.versions;
  return props.versions.filter(v =>
    v.name.toLowerCase().includes(q) ||
    v.minecraft.toLowerCase().includes(q) ||
    v.loader.toLowerCase().includes(q) ||
    (v.versionNumber?.toLowerCase().includes(q) ?? false),
  );
});

const downloadsText = computed(() => {
  if (!props.pack.downloads) return '';
  const count = Number(props.pack.downloads);
  const formatted = Number.isFinite(count) ? new Intl.NumberFormat(props.locale, { notation: 'compact' }).format(count) : props.pack.downloads;
  return props.t('downloadsCount').replace('{count}', formatted);
});

const metaText = computed(() =>
  [props.pack.author, props.pack.minecraft && `${props.t('minecraft')} ${props.pack.minecraft}`, props.pack.loader, downloadsText.value]
    .filter(Boolean)
    .join(' · '),
);

function releaseBadge(type?: string): string {
  if (type === 'release') return props.t('releaseTypeRelease');
  if (type === 'beta') return props.t('releaseTypeBeta');
  if (type === 'alpha') return props.t('releaseTypeAlpha');
  return '';
}

function stepMedia(delta: number) {
  if (media.value.length < 2) return;
  mediaDirection.value = delta >= 0 ? 'next' : 'prev';
  mediaIndex.value = (mediaIndex.value + delta + media.value.length) % media.value.length;
}
function selectMedia(idx: number) {
  if (idx === mediaIndex.value || idx < 0 || idx >= media.value.length) return;
  mediaDirection.value = idx > mediaIndex.value ? 'next' : 'prev';
  mediaIndex.value = idx;
}

function onMediaError(url: string) {
  const next = new Set(failedMedia.value);
  next.add(url);
  failedMedia.value = next;
  if (mediaIndex.value >= media.value.length) mediaIndex.value = Math.max(0, media.value.length - 1);
}

function install() {
  if (!versionId.value || !props.enabled) return;
  emit('install', { versionId: versionId.value, name: name.value.trim() || props.pack.name, group: group.value.trim() });
  dialogRef.value?.close();
}

watch(() => props.pack.id, () => {
  name.value = '';
  group.value = '';
  versionQuery.value = '';
  mediaIndex.value = 0;
  failedIcon.value = false;
  failedMedia.value = new Set();
});

watch(() => props.versions, list => {
  if (!list.some(v => v.id === versionId.value)) {
    versionId.value = list[0]?.id ?? '';
  }
}, { immediate: true });
</script>

<template>
  <AppDialog ref="dialogRef" class="pack-modal" size="large" :title="pack.name" :t="t" @close="emit('close')">
    <template #header>
      <div class="pack-modal-head">
        <img class="pack-modal-icon" :src="iconSrc" width="44" height="44" alt="" @error="failedIcon = true" />
        <div class="pack-modal-title">
          <h2>{{ pack.name }}</h2>
          <p class="pack-modal-meta">{{ metaText }}</p>
        </div>
        <div v-if="links.length" class="pack-modal-links">
          <a v-for="link in links" :key="link.key" class="pack-ext-link" :href="link.url" target="_blank" rel="noopener noreferrer">
            {{ t(link.key) }}
            <Icon name="external" :size="12" />
          </a>
        </div>
      </div>
    </template>

    <div class="pack-modal-split">
      <div class="pack-modal-showcase">
        <section v-if="detailsLoading && !media.length" class="pack-media" :aria-label="t('gallery')">
          <div class="pack-media-stage pack-media-skeleton" role="status"><span class="visually-hidden">{{ t('working') }}</span></div>
        </section>

        <section v-else-if="activeMedia" class="pack-media" :aria-label="t('gallery')">
          <div class="pack-media-stage">
            <Transition :name="mediaDirection === 'next' ? 'media-next' : 'media-prev'">
              <div :key="activeMediaKey" class="pack-media-slide">
                <template v-if="activeMedia.kind === 'video'">
                  <img v-if="activeMedia.url && !failedMedia.has(activeMedia.url)" class="pack-media-img is-video-thumb" :src="activeMedia.url" :alt="activeMedia.title || t('video')" @error="onMediaError(activeMedia.url)" />
                  <div v-else class="pack-video-blank" aria-hidden="true"></div>
                  <a v-if="activeMedia.videoUrl" class="pack-video-cta" :href="activeMedia.videoUrl" target="_blank" rel="noopener noreferrer">
                    <span class="pack-video-play"><Icon name="play" :size="20" /></span>
                    <span>{{ t('watchVideo') }}</span>
                    <Icon name="external" :size="14" />
                  </a>
                </template>
                <img v-else class="pack-media-img" :src="activeMedia.url" :alt="activeMedia.title || pack.name" @error="onMediaError(activeMedia.url)" />
              </div>
            </Transition>

            <template v-if="media.length > 1">
              <button type="button" class="pack-media-nav is-prev" :aria-label="t('mediaPrev')" @click="stepMedia(-1)"><Icon name="left" :size="18" /></button>
              <button type="button" class="pack-media-nav is-next" :aria-label="t('mediaNext')" @click="stepMedia(1)"><Icon name="right" :size="18" /></button>
              <span class="pack-media-counter">{{ mediaIndex + 1 }} / {{ media.length }}</span>
            </template>
          </div>

          <p v-if="activeMedia.title || activeMedia.description" class="pack-media-caption">
            <strong v-if="activeMedia.title">{{ activeMedia.title }}</strong>
            <span v-if="activeMedia.title && activeMedia.description"> — </span>
            <span v-if="activeMedia.description">{{ activeMedia.description }}</span>
          </p>

          <div v-if="media.length > 1" class="pack-media-strip" role="tablist" :aria-label="t('gallery')">
            <button
              v-for="(item, idx) in media"
              :key="`${item.kind}-${idx}-${item.url || item.videoUrl}`"
              type="button"
              role="tab"
              class="pack-thumb"
              :class="{ 'is-active': idx === mediaIndex }"
              :aria-selected="idx === mediaIndex"
              :aria-label="item.title || (item.kind === 'video' ? `${t('video')} ${idx + 1}` : `${t('gallery')} ${idx + 1}`)"
              @click="selectMedia(idx)"
            >
              <img v-if="item.url && !failedMedia.has(item.url)" :src="item.url" alt="" @error="onMediaError(item.url)" />
              <span v-else class="pack-thumb-fallback"><Icon :name="item.kind === 'video' ? 'play' : 'image'" :size="16" /></span>
              <span v-if="item.kind === 'video'" class="pack-thumb-badge"><Icon name="play" :size="10" /></span>
            </button>
          </div>
        </section>

        <section class="pack-overview" :aria-label="t('overview')">
          <h3>{{ t('overview') }}</h3>
          <template v-if="details?.blocks?.length">
            <template v-for="(block, idx) in details.blocks" :key="idx">
              <h4 v-if="block.type === 'heading'" class="pack-block-heading">{{ block.text }}</h4>
              <ul v-else-if="block.type === 'list' && block.items?.length" class="pack-block-list">
                <li v-for="(entry, itemIdx) in block.items" :key="itemIdx">{{ entry }}</li>
              </ul>
              <p v-else-if="block.text" class="pack-block-para">{{ block.text }}</p>
            </template>
          </template>
          <p v-else-if="pack.description" class="pack-block-para">{{ pack.description }}</p>
          <p v-else class="secondary">{{ t('noDescription') }}</p>
        </section>
      </div>

      <aside class="pack-modal-rail" :aria-label="t('packVersion')">
        <div class="pack-rail-header">
          <h3>{{ t('packVersion') }}</h3>
          <span v-if="versions.length" class="pack-rail-count">{{ versions.length }}</span>
        </div>

        <label v-if="versions.length > 6" class="search-field pack-version-filter">
          <span class="visually-hidden">{{ t('filterVersions') }}</span>
          <Icon name="search" :size="14" />
          <input v-model="versionQuery" class="field" type="search" :placeholder="t('filterVersions')" autocomplete="off" spellcheck="false" />
        </label>

        <div class="pack-version-scroll">
          <LoadingSkeleton v-if="versionsLoading" :label="t('working')" :rows="4" />
          <div v-else-if="versionError" class="pack-version-error" role="alert">
            <p class="error-text">{{ versionError }}</p>
            <button type="button" class="button" @click="emit('retryVersions')">{{ t('retry') }}</button>
          </div>
          <p v-else-if="!versions.length" class="secondary pack-version-empty">{{ t('noPackVersions') }}</p>
          <p v-else-if="!filteredVersions.length" class="secondary pack-version-empty">{{ t('noResults') }}</p>
          <div v-else class="pack-version-list" role="listbox" :aria-label="t('packVersion')">
            <button
              v-for="ver in filteredVersions"
              :key="ver.id"
              type="button"
              role="option"
              class="pack-version-row"
              :class="{ 'is-selected': ver.id === versionId }"
              :aria-selected="ver.id === versionId"
              :data-version="ver.id"
              @click="versionId = ver.id"
            >
              <span class="pack-version-main">
                <strong class="pack-version-name">{{ ver.name }}</strong>
                <span class="pack-version-meta">
                  <span v-if="ver.minecraft">{{ ver.minecraft }}</span>
                  <span v-if="ver.loader">{{ ver.loader }}</span>
                  <span v-if="releaseBadge(ver.releaseType)" class="pack-release-tag" :class="`is-${ver.releaseType}`">{{ releaseBadge(ver.releaseType) }}</span>
                  <span v-if="ver.date">{{ ver.date }}</span>
                </span>
              </span>
              <Icon v-if="ver.id === versionId" class="pack-version-check" name="check" :size="16" />
            </button>
          </div>
        </div>

        <form class="pack-rail-form" @submit.prevent="install">
          <input id="pack-version" type="hidden" :value="versionId" />
          <label class="field-label">
            <span>{{ t('name') }}</span>
            <input id="pack-name" v-model="name" class="field" :placeholder="pack.name" autocomplete="off" />
          </label>
          <label class="field-label">
            <span>{{ t('group') }}</span>
            <input id="pack-group" v-model="group" class="field" list="pack-modal-groups" :placeholder="t('noGroup')" autocomplete="off" />
          </label>
          <datalist id="pack-modal-groups"><option v-for="item in groups" :key="item" :value="item"></option></datalist>
          <button type="submit" class="button button-primary button-large pack-install" :disabled="!enabled || !versionId">
            <Icon name="download" />
            {{ t('install') }}
          </button>
        </form>
      </aside>
    </div>
  </AppDialog>
</template>

<style scoped>
:global(.pack-modal.dialog-large) { max-width: 1120px; height: min(760px, 92vh); overflow: hidden; }
:global(.pack-modal .dialog-header) { padding: 14px 16px 14px 20px; border-bottom: 1px solid var(--hairline); align-items: center; }
:global(.pack-modal .dialog-header > h2) { display: none; }
:global(.pack-modal .dialog-body) { padding: 0; overflow: hidden; display: flex; flex-direction: column; }

.pack-modal-head { display: flex; align-items: center; gap: 14px; flex: 1; min-width: 0; }
.pack-modal-icon { border-radius: var(--radius-control); object-fit: cover; flex-shrink: 0; background: var(--rail); }
.pack-modal-title { flex: 1; min-width: 0; }
.pack-modal-title > h2 { font-size: 18px; font-weight: 700; line-height: 1.4; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; margin: 0; }
.pack-modal-meta { margin: 2px 0 0; font-size: 12px; line-height: 1.45; color: var(--text-secondary); overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.pack-modal-links { display: flex; align-items: center; gap: 6px; flex-shrink: 0; flex-wrap: wrap; }
.pack-ext-link { display: inline-flex; align-items: center; gap: 4px; padding: 5px 10px; border-radius: var(--radius-control); border: 1px solid var(--hairline); background: var(--raised); color: var(--text-secondary); font-size: 12px; text-decoration: none; white-space: nowrap; transition: background-color var(--motion), color var(--motion), transform var(--motion-fast); }
.pack-ext-link:hover { background: var(--hover); color: var(--text); }
.pack-ext-link:active { transform: scale(.96); }

.pack-modal-split { display: grid; grid-template-columns: minmax(0, 1fr) 340px; flex: 1; min-height: 0; overflow: hidden; }

.pack-modal-showcase { overflow-y: auto; padding: 20px 24px 28px; display: flex; flex-direction: column; gap: 22px; min-height: 0; overscroll-behavior: contain; animation: awake-panel-in 340ms var(--ease-liquid); }

.pack-media { display: flex; flex-direction: column; gap: 10px; }
.pack-media-stage { position: relative; aspect-ratio: 16 / 9; width: 100%; border-radius: var(--radius-card); overflow: hidden; background: var(--rail); border: 1px solid var(--hairline); display: grid; place-items: center; }
.pack-media-skeleton { background: linear-gradient(90deg, var(--rail) 25%, var(--raised) 50%, var(--rail) 75%); background-size: 200% 100%; animation: awake-shimmer 1.4s ease-in-out infinite; }
.pack-media-slide { position: absolute; inset: 0; display: grid; place-items: center; }
.media-next-enter-active, .media-prev-enter-active { transition: opacity 380ms var(--ease-liquid), transform 400ms var(--ease-liquid); }
.media-next-leave-active, .media-prev-leave-active { transition: opacity 320ms var(--ease-out-soft), transform 340ms var(--ease-out-soft); pointer-events: none; }
.media-next-enter-from { opacity: 0; transform: translateX(36px) scale(1.02); }
.media-next-leave-to { opacity: 0; transform: translateX(-28px) scale(.97); }
.media-prev-enter-from { opacity: 0; transform: translateX(-36px) scale(1.02); }
.media-prev-leave-to { opacity: 0; transform: translateX(28px) scale(.97); }
.pack-media-img { width: 100%; height: 100%; object-fit: contain; display: block; }
.pack-media-img.is-video-thumb { object-fit: cover; filter: brightness(0.75); }
.pack-video-blank { width: 100%; height: 100%; background: var(--rail); }
.pack-video-cta { position: absolute; display: inline-flex; align-items: center; gap: 10px; padding: 10px 18px; border-radius: 999px; background: rgba(11, 12, 14, .78); backdrop-filter: blur(8px); color: var(--text); font-weight: 600; text-decoration: none; border: 1px solid rgba(255, 255, 255, .18); transition: transform 280ms var(--ease-liquid), background-color var(--motion), box-shadow var(--motion); }
.pack-video-cta:hover { transform: scale(1.06); background: rgba(11, 12, 14, .92); box-shadow: 0 8px 24px rgba(0, 0, 0, .38); }
.pack-video-cta:active { transform: scale(.97); }
.pack-video-play { display: inline-flex; align-items: center; justify-content: center; width: 32px; height: 32px; border-radius: 999px; background: var(--accent); color: var(--accent-ink); }
.pack-media-nav { position: absolute; z-index: 2; top: 50%; transform: translateY(-50%); width: 36px; height: 36px; border-radius: 999px; display: grid; place-items: center; background: rgba(11, 12, 14, .72); backdrop-filter: blur(8px); color: var(--text); border: 1px solid rgba(255, 255, 255, .14); transition: background-color var(--motion), transform 260ms var(--ease-liquid); }
.pack-media-nav:hover { background: rgba(11, 12, 14, .92); transform: translateY(-50%) scale(1.1); }
.pack-media-nav:active { transform: translateY(-50%) scale(.94); }
.pack-media-nav.is-prev { left: 10px; }
.pack-media-nav.is-next { right: 10px; }
.pack-media-counter { position: absolute; z-index: 2; right: 10px; bottom: 10px; padding: 3px 9px; border-radius: 999px; background: rgba(11, 12, 14, .72); backdrop-filter: blur(8px); color: var(--text); font-size: 12px; font-variant-numeric: tabular-nums; }
.pack-media-caption { margin: 0; font-size: 13px; color: var(--text-secondary); line-height: 1.5; }
.pack-media-strip { display: flex; gap: 8px; overflow-x: auto; padding-bottom: 4px; }
.pack-thumb { position: relative; flex: 0 0 88px; height: 50px; border-radius: var(--radius-control); overflow: hidden; border: 2px solid transparent; background: var(--rail); padding: 0; opacity: 0.72; transition: opacity var(--motion), border-color var(--motion), transform 260ms var(--ease-liquid), box-shadow var(--motion); }
.pack-thumb:hover { opacity: 1; transform: translateY(-2px); }
.pack-thumb:active { transform: scale(.96); }
.pack-thumb.is-active { opacity: 1; border-color: var(--accent); box-shadow: 0 0 0 2px rgba(61, 180, 255, .28); }
.pack-thumb > img { width: 100%; height: 100%; object-fit: cover; display: block; }
.pack-thumb-fallback { display: grid; place-items: center; width: 100%; height: 100%; color: var(--text-muted); }
.pack-thumb-badge { position: absolute; right: 4px; bottom: 4px; width: 18px; height: 18px; border-radius: 999px; display: grid; place-items: center; background: var(--accent); color: var(--accent-ink); }

.pack-overview { display: flex; flex-direction: column; gap: 10px; animation: awake-panel-in 340ms var(--ease-liquid); }
.pack-overview > h3 { margin: 0; font-size: 15px; font-weight: 600; color: var(--text); padding-bottom: 6px; border-bottom: 1px solid var(--hairline); }
.pack-block-heading { margin: 8px 0 0; font-size: 15px; font-weight: 600; color: var(--text); }
.pack-block-para { margin: 0; font-size: 14px; line-height: 1.6; color: var(--text-secondary); overflow-wrap: anywhere; }
.pack-block-list { margin: 0; padding-left: 20px; display: grid; gap: 4px; font-size: 14px; line-height: 1.55; color: var(--text-secondary); overflow-wrap: anywhere; }

.pack-modal-rail { display: flex; flex-direction: column; min-height: 0; border-left: 1px solid var(--hairline); background: var(--background); animation: awake-panel-in 380ms var(--ease-liquid); }
.pack-rail-header { display: flex; align-items: center; justify-content: space-between; gap: 8px; padding: 16px 16px 10px; flex-shrink: 0; }
.pack-rail-header > h3 { margin: 0; font-size: 14px; font-weight: 600; }
.pack-rail-count { font-size: 12px; color: var(--text-muted); background: var(--raised); padding: 1px 8px; border-radius: 999px; font-variant-numeric: tabular-nums; }
.pack-version-filter { margin: 0 16px 10px; flex-shrink: 0; }
.pack-version-filter .field { height: 32px; font-size: 13px; }
.pack-version-scroll { flex: 1; min-height: 0; overflow-y: auto; padding: 0 12px 12px; overscroll-behavior: contain; }
.pack-version-empty, .pack-version-error { padding: 12px 4px; display: grid; gap: 10px; justify-items: start; }
.pack-version-list { display: grid; gap: 4px; }
.pack-version-row { display: flex; align-items: flex-start; justify-content: space-between; gap: 8px; width: 100%; padding: 9px 10px; border-radius: var(--radius-control); border: 1px solid transparent; background: transparent; text-align: left; color: var(--text); transition: background-color var(--motion), border-color var(--motion), box-shadow var(--motion), transform var(--motion-fast); }
.pack-version-row:hover { background: var(--surface); }
.pack-version-row:active { transform: scale(.985); }
.pack-version-row.is-selected { background: var(--raised); border-color: rgba(61, 180, 255, .42); box-shadow: inset 3px 0 0 var(--accent); }
.pack-version-main { min-width: 0; display: grid; gap: 3px; flex: 1; }
.pack-version-name { font-size: 13px; font-weight: 600; line-height: 1.4; overflow-wrap: anywhere; }
.pack-version-meta { display: flex; flex-wrap: wrap; align-items: center; gap: 6px; font-size: 11px; color: var(--text-muted); line-height: 1.45; }
.pack-release-tag { padding: 0 6px; border-radius: 4px; background: var(--surface); color: var(--text-secondary); font-weight: 600; }
.pack-release-tag.is-release { color: var(--running); }
.pack-release-tag.is-beta { color: var(--warning); }
.pack-release-tag.is-alpha { color: var(--danger); }
.pack-version-check { color: var(--accent); flex-shrink: 0; margin-top: 2px; animation: awake-pop-in 160ms var(--ease-spring); }

.pack-rail-form { display: grid; gap: 10px; padding: 14px 16px 16px; border-top: 1px solid var(--hairline); background: var(--surface); flex-shrink: 0; }
.pack-rail-form .field-label { font-size: 12px; gap: 4px; color: var(--text-secondary); }
.pack-rail-form .field { height: 34px; font-size: 13px; }
.pack-install { width: 100%; justify-content: center; margin-top: 2px; }

@media (max-width: 820px) {
  .pack-modal-split { grid-template-columns: 1fr; overflow-y: auto; }
  .pack-modal-showcase { overflow-y: visible; padding: 16px; }
  .pack-modal-rail { border-left: none; border-top: 1px solid var(--hairline); }
  .pack-version-scroll { max-height: 220px; }
  .pack-modal-links { display: none; }
}
</style>
