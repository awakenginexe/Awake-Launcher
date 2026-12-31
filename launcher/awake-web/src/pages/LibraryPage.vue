<script setup lang="ts">
import { computed, nextTick, onBeforeUnmount, onMounted, ref, shallowRef, watch } from 'vue';
import type { Directive } from 'vue';
import type { Instance, Scope, SortMode } from '../features/library/model.ts';
import { filterInstances, groupNames, groupSections, sortInstances } from '../features/library/model.ts';
import { formatPlaytime } from '../features/library/playtime.ts';
import type { Locale, MessageKey } from '../i18n/catalogs.ts';
import ContinueBand from '../components/ContinueBand.vue';
import EmptyState from '../components/EmptyState.vue';
import Icon from '../components/Icon.vue';
import InstanceCard from '../components/InstanceCard.vue';
import InstanceRow from '../components/InstanceRow.vue';
import TabStrip from '../components/TabStrip.vue';
import ThemedSelect from '../components/ThemedSelect.vue';
import type { MenuAnchor } from '../components/ActionMenu.vue';

const props = defineProps<{
  instances: Instance[]; sort: SortMode; compact: boolean; locale: Locale; totalPlaytime: number; loading: boolean; enabled: boolean; t: (key: MessageKey) => string;
}>();
const emit = defineEmits<{
  (event: 'open', id: string): void; (event: 'play', id: string): void; (event: 'stop', id: string): void;
  (event: 'pin', instance: Instance): void; (event: 'menu', instance: Instance, anchor: MenuAnchor, invoker: HTMLElement): void;
  (event: 'sort', sort: SortMode): void; (event: 'compact', compact: boolean): void;
  (event: 'create', tab: 'custom' | 'import'): void; (event: 'discover'): void;
}>();

const root = ref<HTMLElement>();
const searchInput = ref<HTMLInputElement>();
const query = ref('');
const scopeId = ref('all');
/** The one card in the tab order. Arrow keys move it, so 500 instances are a single tab stop. */
const activeId = ref('');

const sorted = computed(() => sortInstances(props.instances, props.sort, props.locale));
const groups = computed(() => groupNames(props.instances, props.locale));
const scope = computed<Scope>(() => scopeId.value === 'pinned' ? { kind: 'pinned' } : scopeId.value.startsWith('group:') ? { kind: 'group', group: scopeId.value.slice(6) } : { kind: 'all' });
const matches = computed(() => filterInstances(sorted.value, query.value, { kind: 'all' }));
const scopes = computed(() => {
  if (props.instances.length < 2) return [];
  // Counts follow the search, so a tab says how many hits are behind it.
  const counts = new Map<string, number>();
  for (const { group } of matches.value) counts.set(group, (counts.get(group) ?? 0) + 1);
  return [
    { id: 'all', label: props.t('scopeAll'), count: matches.value.length },
    ...(scopeId.value === 'pinned' || props.instances.some(instance => instance.pinned) ? [{ id: 'pinned', label: props.t('pinned'), count: matches.value.filter(instance => instance.pinned).length }] : []),
    ...groups.value.map(group => ({ id: `group:${group}`, label: group, count: counts.get(group) ?? 0 })),
  ];
});
const searching = computed(() => Boolean(query.value.trim()));
const shown = computed(() => scope.value.kind === 'all' ? matches.value : filterInstances(matches.value, '', scope.value));
// The list has a group column, so only the cover grid is cut into group sections.
const sections = computed(() => scope.value.kind === 'all' && !searching.value && !props.compact && groups.value.length ? groupSections(shown.value, props.locale) : [{ group: '', items: shown.value }]);
const order = computed(() => sections.value.flatMap(section => section.items));
const visibleIds = computed(() => new Set(shown.value.map(instance => instance.id)));
const gridEntries = computed(() => {
  const grouped = scope.value.kind === 'all' && !searching.value && groups.value.length;
  const allSections = grouped ? groupSections(sorted.value, props.locale) : [{ group: '', items: sorted.value }];
  return allSections.flatMap(section => [
    ...(grouped && allSections.length > 1 ? [{ key: `group:${section.group}`, group: section.group, count: section.items.length }] : []),
    ...section.items.map(instance => ({ key: `instance:${instance.id}`, instance })),
  ]);
});
const nearby = shallowRef(new Set<string>());
const windowCovers = computed(() => props.instances.length > 100 && typeof IntersectionObserver !== 'undefined');
let observer: IntersectionObserver | undefined;
const vObserveCard: Directive<HTMLElement> = {
  mounted(element) {
    if (typeof IntersectionObserver === 'undefined') return;
    observer ??= new IntersectionObserver(entries => {
      if (!windowCovers.value || !root.value?.getClientRects().length) return;
      const next = new Set(nearby.value);
      for (const entry of entries) {
        const id = (entry.target as HTMLElement).dataset.id!;
        if (entry.isIntersecting) next.add(id);
        else if (visibleIds.value.has(id)) next.delete(id);
      }
      nearby.value = next;
    }, { root: element.closest('.page-scroll'), rootMargin: '1000px 0px' });
    observer.observe(element);
  },
  unmounted(element) {
    observer?.unobserve(element);
    const id = element.dataset.id!;
    if (nearby.value.has(id)) {
      const next = new Set(nearby.value);
      next.delete(id);
      nearby.value = next;
    }
  },
};
let scroller: HTMLElement | null = null;
let lastScroll = 0;
function revealViewport() {
  if (!scroller || props.compact || props.instances.length <= 100) return;
  const bounds = scroller.getBoundingClientRect();
  const next = new Set(nearby.value);
  for (const card of root.value!.querySelectorAll<HTMLElement>('.instance-card')) {
    const id = card.dataset.id!;
    if (!visibleIds.value.has(id) || next.has(id)) continue;
    const box = card.getBoundingClientRect();
    if (!box.width || !box.height) continue;
    if (box.bottom > bounds.top && box.top < bounds.bottom) next.add(id);
  }
  if (next.size !== nearby.value.size) nearby.value = next;
}
function scrolled() {
  if (!scroller) return;
  const delta = Math.abs(scroller.scrollTop - lastScroll);
  lastScroll = scroller.scrollTop;
  if (delta > 400) revealViewport();
}
onMounted(() => {
  scroller = root.value?.closest<HTMLElement>('.page-scroll') ?? null;
  scroller?.addEventListener('scroll', scrolled, { passive: true });
  window.addEventListener('resize', revealViewport);
});
onBeforeUnmount(() => {
  observer?.disconnect();
  scroller?.removeEventListener('scroll', scrolled);
  scroller = null;
  window.removeEventListener('resize', revealViewport);
});
watch([shown, () => props.sort, () => props.compact], async () => { await nextTick(); revealViewport(); }, { flush: 'post' });
function reveal(id: string) { nearby.value = new Set([...nearby.value, id]); }
const firstCards = computed(() => new Set(order.value.slice(0, 30).map(instance => instance.id)));
function deferred(id: string) {
  return windowCovers.value && (!visibleIds.value.has(id) || (shown.value.length > 30 && !nearby.value.has(id) && !firstCards.value.has(id) && tabStop.value !== id));
}
const continued = computed(() => {
  if (searching.value || scope.value.kind !== 'all' || props.instances.length < 2) return undefined;
  const candidates = props.instances.filter(instance => instance.running || (instance.lastLaunch && instance.canLaunch && !instance.broken));
  return candidates.reduce<Instance | undefined>((best, item) => !best || Number(item.running) - Number(best.running) > 0 || (item.running === best.running && item.lastLaunch > best.lastLaunch) ? item : best, undefined);
});
const tabStop = computed(() => order.value.some(instance => instance.id === activeId.value) ? activeId.value : order.value[0]?.id);
const sortOptions = computed(() => [
  { value: 'Name', label: props.t('name') }, { value: 'LastLaunch', label: props.t('lastPlayed') }, { value: 'TotalTimePlayed', label: props.t('playTime') },
]);

watch(groups, names => { if (scope.value.kind === 'group' && !names.includes(scope.value.group)) scopeId.value = 'all'; });

function open(id: string) { activeId.value = id; emit('open', id); }
function openMenu(instance: Instance, button: HTMLElement) {
  activeId.value = instance.id;
  const bounds = button.getBoundingClientRect();
  emit('menu', instance, { x: bounds.right, y: bounds.bottom + 4, top: bounds.top - 4, right: true }, button);
}
function openFirst() { const first = order.value[0]; if (first && query.value.trim()) open(first.id); }
function clearFilters() { query.value = ''; scopeId.value = 'all'; searchInput.value?.focus(); }
const itemOf = (target: EventTarget | null) => (target as HTMLElement | null)?.closest<HTMLElement>('.instance-item');
const instanceOf = (item: HTMLElement) => props.instances.find(instance => instance.id === item.dataset.id);
const selectOf = (item?: HTMLElement | null) => item?.querySelector<HTMLElement>('.instance-select');

function contextmenu(event: MouseEvent) {
  const item = itemOf(event.target);
  const instance = item && instanceOf(item);
  if (!instance) return;
  event.preventDefault();
  activeId.value = instance.id;
  emit('menu', instance, { x: event.clientX, y: event.clientY }, selectOf(item)!);
}
function keydown(event: KeyboardEvent) {
  const item = itemOf(event.target);
  if (!item) return;
  if (event.key === 'ContextMenu' || (event.key === 'F10' && event.shiftKey)) {
    const instance = instanceOf(item);
    if (!instance) return;
    event.preventDefault();
    const bounds = selectOf(item)!.getBoundingClientRect();
    emit('menu', instance, { x: bounds.left, y: bounds.bottom, top: bounds.top }, event.target as HTMLElement);
    return;
  }
  if (event.altKey || event.ctrlKey || event.metaKey || !['ArrowDown', 'ArrowUp', 'ArrowLeft', 'ArrowRight', 'Home', 'End'].includes(event.key)) return;
  event.preventDefault();
  const items = [...root.value!.querySelectorAll<HTMLElement>('.instance-item')].filter(item => item.getClientRects().length);
  const next = neighbour(items, items.indexOf(item), event.key);
  if (!next) return;
  activeId.value = next.dataset.id!;
  selectOf(next)?.focus();
}
/** Up and down follow what is on screen: the closest card in the next visual row, across group headings and short last rows. */
function neighbour(items: HTMLElement[], index: number, key: string): HTMLElement | undefined {
  if (key === 'Home') return items[0];
  if (key === 'End') return items.at(-1);
  if (key === 'ArrowLeft' || key === 'ArrowRight') return props.compact ? undefined : items[index + (key === 'ArrowRight' ? 1 : -1)];
  const step = key === 'ArrowDown' ? 1 : -1;
  const from = items[index]!.getBoundingClientRect();
  let best: HTMLElement | undefined, bestDistance = Infinity, rowTop: number | undefined;
  for (let i = index + step; items[i]; i += step) {
    const bounds = items[i]!.getBoundingClientRect();
    if (Math.abs(bounds.top - from.top) < 2) continue;
    rowTop ??= bounds.top;
    if (Math.abs(bounds.top - rowTop) >= 2) break;
    const distance = Math.abs(bounds.left - from.left);
    if (distance < bestDistance) { best = items[i]; bestDistance = distance; }
  }
  return best;
}
function focusSearch() { searchInput.value?.focus(); searchInput.value?.select(); }
function focusActive() {
  const candidates = [activeId.value, tabStop.value].filter((id): id is string => Boolean(id));
  for (const id of candidates) {
    const item = root.value?.querySelector<HTMLElement>(`.instance-item[data-id="${CSS.escape(id)}"]`);
    if (item && item.getClientRects().length) {
      selectOf(item)?.focus({ preventScroll: true });
      return;
    }
  }
  document.getElementById('page')?.focus({ preventScroll: true });
}
defineExpose({ focusSearch, focusActive });
</script>

<template>
  <div ref="root" class="library-page" :class="{ 'is-list': compact }">
    <h1 class="visually-hidden">{{ t('library') }}</h1>
    <template v-if="loading">
      <div role="status" aria-busy="true"><span class="visually-hidden">{{ t('loading') }}</span></div>
      <div class="cards loading-cards" aria-hidden="true"><div v-for="n in 8" :key="n"><span></span><i></i></div></div>
    </template>
    <EmptyState v-else-if="!instances.length" class="library-empty" :title="t('emptyTitle')" :body="t('emptyBody')">
      <button type="button" class="button button-primary" :disabled="!enabled" @click="emit('create', 'custom')"><Icon name="plus" :size="16" />{{ t('create') }}</button>
      <button type="button" class="button" @click="emit('discover')"><Icon name="discover" :size="16" />{{ t('discoverPacks') }}</button>
      <button type="button" class="button" :disabled="!enabled" @click="emit('create', 'import')"><Icon name="import" :size="16" />{{ t('import') }}</button>
    </EmptyState>
    <template v-else>
      <ContinueBand v-if="continued" :key="continued.id" :instance="continued" :locale="locale" :enabled="enabled" :t="t" @open="open(continued!.id)" @play="emit('play', continued!.id)" @stop="emit('stop', continued!.id)" />
      <div class="library-toolbar">
        <div class="library-controls">
          <label class="search-field"><span class="visually-hidden">{{ t('search') }}</span><Icon name="search" :size="16" /><input id="instance-search" ref="searchInput" v-model="query" class="field" type="search" :placeholder="t('search')" autocomplete="off" spellcheck="false" @keydown.enter="openFirst" /></label>
          <ThemedSelect id="sort-mode" class="sort-select" :label="t('sort')" :model-value="sort" :options="sortOptions" @update:model-value="value => emit('sort', value as SortMode)" />
          <div class="segmented view-toggle" role="group" :aria-label="t('viewLabel')">
            <button id="view-grid" type="button" :aria-pressed="!compact" :aria-label="t('gridView')" :title="t('gridView')" @click="compact && emit('compact', false)"><Icon name="grid" :size="16" /></button>
            <button id="view-list" type="button" :aria-pressed="compact" :aria-label="t('compact')" :title="t('compact')" @click="!compact && emit('compact', true)"><Icon name="list" :size="16" /></button>
          </div>
          <button type="button" class="button library-import" :title="t('import')" :disabled="!enabled" @click="emit('create', 'import')"><Icon name="import" :size="16" />{{ t('import') }}</button>
          <button type="button" class="button library-create" :disabled="!enabled" @click="emit('create', 'custom')"><Icon name="plus" :size="16" />{{ t('create') }}</button>
        </div>
        <TabStrip v-if="scopes.length > 1" v-model="scopeId" class="library-scopes" :items="scopes" :label="t('filters')" panel="library-items" :t="t" />
      </div>

      <div id="library-items" :role="scopes.length > 1 ? 'tabpanel' : undefined" :aria-label="t('library')" @contextmenu="contextmenu" @keydown="keydown">
        <EmptyState v-if="!shown.length" class="library-no-results" :title="t('noResults')" :body="searching ? t('noResultsFor').replace('{query}', query.trim()) : t('noPinned')">
          <button type="button" class="button clear-filters" @click="clearFilters">{{ t('clearFilters') }}</button>
        </EmptyState>
        <template v-if="compact && shown.length">
          <div class="list-head" aria-hidden="true"><span class="cell-name">{{ t('name') }}</span><span class="cell cell-group">{{ t('group') }}</span><span class="cell cell-version">{{ t('minecraft') }}</span><span class="cell cell-loader">{{ t('loaderColumn') }}</span><span class="cell cell-played">{{ t('lastPlayed') }}</span><span class="cell cell-time">{{ t('playTime') }}</span></div>
          <section v-for="section in sections" :key="section.group" class="library-section">
            <h2 v-if="sections.length > 1">{{ section.group || t('noGroup') }}<span>{{ section.items.length }}</span></h2>
            <ul class="list">
              <InstanceRow v-for="instance in section.items" :key="instance.id" :instance="instance" :locale="locale" :tabbable="tabStop === instance.id" :t="t" @open="open(instance.id)" @play="emit('play', instance.id)" @stop="emit('stop', instance.id)" @pin="emit('pin', instance)" @menu="button => openMenu(instance, button)" />
            </ul>
          </section>
        </template>
        <section v-if="!compact" v-show="shown.length" class="library-section">
          <ul class="cards" :class="{ 'is-few': instances.length <= 3 }">
            <template v-for="entry in gridEntries" :key="entry.key">
              <li v-if="'group' in entry" class="grid-heading"><h2>{{ entry.group || t('noGroup') }}<span>{{ entry.count }}</span></h2></li>
              <InstanceCard v-else v-show="visibleIds.has(entry.instance.id)" v-observe-card :instance="entry.instance" :sort="sort" :locale="locale" :tabbable="tabStop === entry.instance.id" :deferred="deferred(entry.instance.id)" :t="t" @reveal="reveal(entry.instance.id)" @open="open(entry.instance.id)" @play="emit('play', entry.instance.id)" @stop="emit('stop', entry.instance.id)" @pin="emit('pin', entry.instance)" @menu="button => openMenu(entry.instance, button)" />
            </template>
          </ul>
        </section>
      </div>
      <p v-if="totalPlaytime && instances.length > 1 && scope.kind === 'all' && !searching" class="library-playtime">{{ t('allInstancesPlaytime') }}: <strong>{{ formatPlaytime(totalPlaytime, locale) }}</strong></p>
    </template>
  </div>
</template>

<style>
.library-page { container-type: inline-size; padding: 24px var(--page-gutter-end) 40px var(--page-gutter); }
.library-toolbar { position: sticky; top: 0; z-index: 5; margin: 0 -8px; padding: 20px 8px 0; background: var(--background); }
.library-page > .library-toolbar:nth-child(2) { margin-top: -20px; }
.library-controls { display: flex; align-items: center; gap: 10px; padding-bottom: 6px; }
.library-controls > .search-field { flex: 1 1 200px; max-width: 340px; }
.library-controls > .sort-select { width: 158px; }
.library-controls > .library-import { margin-left: auto; }
.library-scopes { border-bottom: 1px solid var(--hairline); }
.library-section { padding-top: 20px; }
.library-section > h2 { display: flex; align-items: baseline; gap: 10px; margin-bottom: 6px; font-size: 16px; }
.library-section > h2 > span { color: var(--text-muted); font-size: 13px; font-weight: 400; }
.library-section + .library-section { padding-top: 28px; }
.library-page > .library-empty { padding-top: min(22vh, 260px); }
.library-playtime { margin-top: 32px; color: var(--text-muted); font-size: 13px; }
.library-playtime > strong { color: var(--text-secondary); font-weight: 500; }

/* Cards carry their own 8px padding, so the negative margin lines the artwork up with the toolbar above it. */
.cards { display: grid; grid-template-columns: repeat(auto-fill, minmax(clamp(236px, 15vw, 300px), 1fr)); gap: 12px 8px; margin: 0 -8px; animation: awake-panel-in 320ms var(--ease-liquid); }
.cards.is-few { grid-template-columns: repeat(auto-fill, minmax(min(100%, 340px), 1fr)); max-width: 1320px; }
.grid-heading { grid-column: 1 / -1; padding: 16px 8px 0; }
.grid-heading:first-child { padding-top: 0; }
.grid-heading h2 { display: flex; align-items: baseline; gap: 10px; margin-bottom: -6px; font-size: 16px; }
.grid-heading h2 > span { color: var(--text-muted); font-size: 13px; font-weight: 400; }
.loading-cards { margin-top: 0; }
.loading-cards > div { padding: 8px; }
.loading-cards span { display: block; aspect-ratio: 16 / 9; border-radius: var(--radius-card); background: linear-gradient(90deg, var(--surface) 25%, var(--raised) 50%, var(--surface) 75%); background-size: 200% 100%; animation: awake-shimmer 1.4s ease-in-out infinite; }
.loading-cards i { display: block; width: 60%; height: 14px; margin: 14px 0 26px; border-radius: 4px; background: linear-gradient(90deg, var(--surface) 25%, var(--raised) 50%, var(--surface) 75%); background-size: 200% 100%; animation: awake-shimmer 1.4s ease-in-out infinite; }

.list { margin: 0 -8px; animation: awake-panel-in 320ms var(--ease-liquid); }
.list-head { display: flex; align-items: center; gap: 12px; margin-top: 12px; padding-right: 114px; color: var(--text-muted); font-size: 12px; }
.list-head > .cell-name { flex: 1; }
.is-list .library-section { padding-top: 6px; }
.cell { flex-shrink: 0; width: 92px; overflow: hidden; color: var(--text-secondary); font-size: 13px; text-overflow: ellipsis; white-space: nowrap; }
.list-head .cell { color: inherit; font-size: inherit; }
.cell-group { width: 136px; }
.cell-played { width: 116px; }
.cell-played::first-letter { text-transform: uppercase; }
.cell-version { width: 72px; }
.cell-time { width: 84px; }
@container (max-width: 1000px) { .cell-group { display: none; } }
@container (max-width: 820px) { .cell-time { display: none; } }
@media (max-height: 640px) {
  .library-page { padding-top: 16px; }
  .library-toolbar { padding-top: 12px; }
  .library-page > .library-toolbar:nth-child(2) { margin-top: -12px; }
  .library-section { padding-top: 12px; }
}
@media (max-width: 1040px) { .library-controls > .library-import { width: 36px; padding: 0; font-size: 0; gap: 0; } }
</style>
