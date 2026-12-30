<script setup lang="ts">
import { computed, ref, watch } from 'vue';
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
const scopes = computed(() => {
  if (props.instances.length < 2) return [];
  // Counts follow the search, so a tab says how many hits are behind it.
  const matches = filterInstances(sorted.value, query.value, { kind: 'all' });
  const counts = new Map<string, number>();
  for (const { group } of matches) counts.set(group, (counts.get(group) ?? 0) + 1);
  return [
    { id: 'all', label: props.t('scopeAll'), count: matches.length },
    ...(scopeId.value === 'pinned' || props.instances.some(instance => instance.pinned) ? [{ id: 'pinned', label: props.t('pinned'), count: matches.filter(instance => instance.pinned).length }] : []),
    ...groups.value.map(group => ({ id: `group:${group}`, label: group, count: counts.get(group) ?? 0 })),
  ];
});
const searching = computed(() => Boolean(query.value.trim()));
const shown = computed(() => filterInstances(sorted.value, query.value, scope.value));
// The list has a group column, so only the cover grid is cut into group sections.
const sections = computed(() => scope.value.kind === 'all' && !searching.value && !props.compact && groups.value.length ? groupSections(shown.value, props.locale) : [{ group: '', items: shown.value }]);
const order = computed(() => sections.value.flatMap(section => section.items));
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
  const items = [...root.value!.querySelectorAll<HTMLElement>('.instance-item')];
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
  const item = root.value?.querySelector<HTMLElement>(`.instance-item[data-id="${CSS.escape(activeId.value)}"]`);
  (selectOf(item) ?? document.getElementById('page'))?.focus({ preventScroll: true });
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
        <template v-else>
          <div v-if="compact" class="list-head" aria-hidden="true"><span class="cell-name">{{ t('name') }}</span><span class="cell cell-group">{{ t('group') }}</span><span class="cell cell-version">{{ t('minecraft') }}</span><span class="cell cell-loader">{{ t('loaderColumn') }}</span><span class="cell cell-played">{{ t('lastPlayed') }}</span><span class="cell cell-time">{{ t('playTime') }}</span></div>
          <section v-for="section in sections" :key="section.group" class="library-section">
            <h2 v-if="sections.length > 1">{{ section.group || t('noGroup') }}<span>{{ section.items.length }}</span></h2>
            <ul :class="[compact ? 'list' : 'cards', { 'is-few': instances.length <= 3 }]">
              <template v-if="compact"><InstanceRow v-for="instance in section.items" :key="instance.id" :instance="instance" :locale="locale" :tabbable="tabStop === instance.id" :t="t" @open="open(instance.id)" @play="emit('play', instance.id)" @stop="emit('stop', instance.id)" @pin="emit('pin', instance)" @menu="button => openMenu(instance, button)" /></template>
              <template v-else><InstanceCard v-for="instance in section.items" :key="instance.id" :instance="instance" :sort="sort" :locale="locale" :tabbable="tabStop === instance.id" :t="t" @open="open(instance.id)" @play="emit('play', instance.id)" @stop="emit('stop', instance.id)" @pin="emit('pin', instance)" @menu="button => openMenu(instance, button)" /></template>
            </ul>
          </section>
        </template>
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
.cards { display: grid; grid-template-columns: repeat(auto-fill, minmax(clamp(236px, 15vw, 300px), 1fr)); gap: 12px 8px; margin: 0 -8px; }
.cards.is-few { grid-template-columns: repeat(auto-fill, minmax(min(100%, 340px), 1fr)); max-width: 1320px; }
.loading-cards { margin-top: 0; }
.loading-cards > div { padding: 8px; }
.loading-cards span { display: block; aspect-ratio: 16 / 9; border-radius: var(--radius-card); background: var(--surface); }
.loading-cards i { display: block; width: 60%; height: 14px; margin: 14px 0 26px; border-radius: 4px; background: var(--surface); }

.list { margin: 0 -8px; }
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
