<script lang="ts">
import { shallowReactive } from 'vue';

const stack = shallowReactive<HTMLElement[]>([]);
/** Only the topmost dialog accepts input; the page and any dialog underneath stay inert. */
function syncInert() {
  const shell = document.getElementById('shell');
  if (shell) shell.inert = stack.length > 0;
  stack.forEach((element, index) => { element.inert = index < stack.length - 1; });
}
export const dialogOpen = () => stack.length > 0;
/** The opener of a dialog that is closing in this update, for the dialog that takes its place. */
let handedOver: HTMLElement | null = null;
</script>

<script setup lang="ts">
import { nextTick, onBeforeUnmount, onMounted, onUnmounted, ref } from 'vue';
import type { MessageKey } from '../i18n/catalogs.ts';
import Icon from './Icon.vue';

defineOptions({ inheritAttrs: false });

const props = withDefaults(defineProps<{
  title: string; t: (key: MessageKey) => string; size?: 'small' | 'medium' | 'large'; role?: 'dialog' | 'alertdialog';
  describedby?: string; busy?: boolean; closable?: boolean;
}>(), { size: 'medium', role: 'dialog', describedby: undefined, closable: true });
const emit = defineEmits<{ (event: 'close'): void }>();
const overlay = ref<HTMLElement>();
const dialog = ref<HTMLElement>();
const previousFocus = document.activeElement === document.body ? handedOver : document.activeElement as HTMLElement | null;
const pressedBackdrop = ref(false);
const leaving = ref(false);
let leaveTimer: ReturnType<typeof setTimeout> | undefined;

function close() {
  if (props.busy || leaving.value) return;
  const reduced = Boolean(document.querySelector('.launcher')?.classList.contains('reduced-motion')) || matchMedia('(prefers-reduced-motion: reduce)').matches;
  if (reduced) { emit('close'); return; }
  leaving.value = true;
  leaveTimer = setTimeout(() => emit('close'), 200);
}
function focusable(): HTMLElement[] {
  return [...(dialog.value?.querySelectorAll<HTMLElement>('button:not(:disabled), input:not(:disabled), textarea:not(:disabled), select:not(:disabled), a[href], summary, [tabindex="0"]') ?? [])]
    .filter(item => item.getClientRects().length > 0);
}
function focusFirst() {
  (dialog.value?.querySelector<HTMLElement>('[data-autofocus]:not(:disabled)') ?? focusable()[0] ?? dialog.value)?.focus();
}
function keydown(event: KeyboardEvent) {
  if (event.defaultPrevented || stack.at(-1) !== overlay.value) return;
  if (event.key === 'Escape') { event.preventDefault(); close(); return; }
  if (event.key !== 'Tab') return;
  const controls = focusable();
  const first = controls[0], last = controls.at(-1);
  const outside = !controls.includes(document.activeElement as HTMLElement);
  if (event.shiftKey && (outside || document.activeElement === first)) { event.preventDefault(); last?.focus(); }
  else if (!event.shiftKey && (outside || document.activeElement === last)) { event.preventDefault(); first?.focus(); }
}
onMounted(async () => {
  stack.push(overlay.value!);
  syncInert();
  window.addEventListener('keydown', keydown);
  await nextTick();
  if (!dialog.value?.contains(document.activeElement)) focusFirst();
});
onBeforeUnmount(() => {
  clearTimeout(leaveTimer);
  window.removeEventListener('keydown', keydown);
  const index = stack.indexOf(overlay.value!);
  if (index >= 0) stack.splice(index, 1);
  syncInert();
  handedOver = previousFocus;
  void nextTick(() => { handedOver = null; });
});
onUnmounted(() => {
  if (previousFocus?.isConnected) previousFocus.focus();
  // The control that opened the dialog may be gone, for example after its instance was deleted.
  if (document.activeElement === document.body && !dialogOpen()) document.getElementById('page')?.focus();
});
defineExpose({ focusFirst, contains: (element: Element | null) => Boolean(element && dialog.value?.contains(element)), close });
</script>

<template>
  <Teleport defer to="#overlays">
    <div ref="overlay" class="dialog-overlay" :class="{ 'is-leaving': leaving }" @pointerdown="pressedBackdrop = $event.target === $event.currentTarget" @click.self="pressedBackdrop && closable && close()">
      <section ref="dialog" class="dialog" :class="`dialog-${size}`" :role="role" aria-modal="true" :aria-label="title" :aria-describedby="describedby" v-bind="$attrs" :aria-busy="busy" tabindex="-1">
        <header class="dialog-header">
          <h2>{{ title }}</h2>
          <slot name="header" />
          <button v-if="closable" type="button" class="icon-button dialog-close" :disabled="busy" :aria-label="t('close')" @click="close"><Icon name="close" :size="16" /></button>
        </header>
        <div class="dialog-body"><slot /></div>
        <footer v-if="$slots.footer" class="dialog-footer"><slot name="footer" /></footer>
      </section>
    </div>
  </Teleport>
</template>

<style>
.dialog-overlay { position: fixed; inset: 0; z-index: 40; display: grid; place-items: center; padding: 20px; background: rgba(6, 8, 11, .66); backdrop-filter: blur(8px) saturate(1.15); animation: dialog-shade 280ms var(--ease-liquid); }
.dialog-overlay.is-leaving { pointer-events: none; animation: dialog-shade-out 200ms var(--ease-out-soft) forwards; }
.dialog { display: flex; flex-direction: column; width: 100%; max-height: 100%; min-height: 0; border: 1px solid var(--hairline); border-radius: var(--radius-dialog); background: var(--surface); box-shadow: var(--shadow-float); animation: dialog-rise 340ms var(--ease-liquid); }
.dialog-overlay.is-leaving .dialog { animation: dialog-drop-out 200ms var(--ease-out-soft) forwards; }
.dialog-small { max-width: 460px; }
.dialog-medium { max-width: 620px; }
.dialog-large { max-width: 1040px; height: min(760px, 100%); }
.dialog-header { display: flex; align-items: center; gap: 14px; flex-shrink: 0; padding: 16px 16px 12px 24px; }
.dialog-header > h2 { flex: 1; min-width: 0; font-size: 20px; }
.dialog-body { flex: 1; min-height: 0; padding: 4px 24px 24px; overflow: auto; overscroll-behavior: contain; }
.dialog .segmented { background: var(--rail); }
.dialog-footer { display: flex; flex-wrap: wrap; align-items: center; justify-content: flex-end; gap: 10px; flex-shrink: 0; padding: 14px 24px; border-top: 1px solid var(--hairline); }
@keyframes dialog-shade { from { opacity: 0; backdrop-filter: blur(0px); } to { opacity: 1; backdrop-filter: blur(8px) saturate(1.15); } }
@keyframes dialog-shade-out { from { opacity: 1; backdrop-filter: blur(8px) saturate(1.15); } to { opacity: 0; backdrop-filter: blur(0px); } }
@keyframes dialog-rise { from { opacity: 0; transform: scale(.94) translateY(10px); filter: blur(4px); } to { opacity: 1; transform: none; filter: none; } }
@keyframes dialog-drop-out { from { opacity: 1; transform: none; filter: none; } to { opacity: 0; transform: scale(.95) translateY(8px); filter: blur(3px); } }
@media (max-height: 620px) { .dialog-overlay { padding: 12px; } }
@media (forced-colors: active) { .dialog { border-color: CanvasText; } }
</style>
