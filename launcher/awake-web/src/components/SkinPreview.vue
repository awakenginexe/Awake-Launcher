<script setup lang="ts">
import { onMounted, onUnmounted, reactive, ref, shallowRef, watch } from 'vue';
import { projectSkin, rasterSkin } from '../features/library/skins.ts';
import type { SkinVariant } from '../features/library/skins.ts';
import type { MessageKey } from '../i18n/catalogs.ts';
import Icon from './Icon.vue';

const props = defineProps<{ textureUrl: string; variant: SkinVariant; name: string; capeUrl?: string; thumbnail?: boolean; t: (key: MessageKey) => string }>();
const yaw = ref(-25), pitch = ref(-10), zoom = ref(props.thumbnail ? 3 : 9);
const stage = ref<HTMLElement>(), canvas = ref<HTMLCanvasElement>();
const texture = shallowRef<ImageData>(), cape = shallowRef<ImageData>();
const thumbnailUrl = ref(''), imageLoading = ref(false);
let thumbnailCanvas: HTMLCanvasElement | undefined;
const layers: { id: string; label: MessageKey }[] = [
  { id: 'cape', label: 'skinCape' }, { id: 'body-overlay', label: 'skinJacket' },
  { id: 'left-arm-overlay', label: 'skinLeftSleeve' }, { id: 'right-arm-overlay', label: 'skinRightSleeve' },
  { id: 'left-leg-overlay', label: 'skinLeftPantsLeg' }, { id: 'right-leg-overlay', label: 'skinRightPantsLeg' }, { id: 'head-overlay', label: 'skinHat' },
];
const visible = reactive<Record<string, boolean>>(Object.fromEntries(layers.map(layer => [layer.id, true])));
let generation = 0, frame = 0;
const observer = new ResizeObserver(scheduleDraw);
function loadImage(url: string): Promise<ImageData | undefined> {
  if (!url) return Promise.resolve(undefined);
  return new Promise(resolve => {
    const image = new Image();
    image.onload = () => {
      const source = document.createElement('canvas'); source.width = image.width; source.height = image.height;
      const context = source.getContext('2d');
      if (!context) { resolve(undefined); return; }
      context.drawImage(image, 0, 0); resolve(context.getImageData(0, 0, image.width, image.height));
    };
    image.onerror = () => resolve(undefined); image.src = url;
  });
}
watch(() => [props.textureUrl, props.capeUrl], async () => {
  const revision = ++generation;
  imageLoading.value = Boolean(props.textureUrl);
  const images = await Promise.all([loadImage(props.textureUrl), loadImage(props.capeUrl ?? '')]);
  if (revision !== generation) return;
  imageLoading.value = false;
  texture.value = images[0]; cape.value = images[1]; scheduleDraw();
}, { immediate: true });
watch([yaw, pitch, zoom, () => props.variant], scheduleDraw);
watch(visible, scheduleDraw);
function scheduleDraw() { if (!frame) frame = requestAnimationFrame(draw); }
function draw() {
  frame = 0;
  const target = props.thumbnail ? (thumbnailCanvas ??= document.createElement('canvas')) : canvas.value;
  const host = stage.value, context = target?.getContext('2d', { willReadFrequently: true });
  if (!target || !host || !context) return;
  // Skin textures are pixel art; higher scales only inflate the raster buffers on high-DPI screens.
  const ratio = Math.min(window.devicePixelRatio || 1, 2), width = host.clientWidth, height = host.clientHeight;
  if (width < 1 || height < 1) return;
  // The zoom range is tuned for a 440px stage; other heights show the same share of the figure.
  const fit = props.thumbnail ? 1 : Math.min(1.4, height / 440);
  if (target.width !== Math.round(width * ratio)) target.width = Math.round(width * ratio);
  if (target.height !== Math.round(height * ratio)) target.height = Math.round(height * ratio);
  const faces = projectSkin(props.variant, Boolean(cape.value), yaw.value, pitch.value, visible);
  const pixels = rasterSkin(faces, texture.value, cape.value, target.width, target.height, zoom.value * fit * ratio);
  context.putImageData(new ImageData(pixels, target.width, target.height), 0, 0);
  if (props.thumbnail) thumbnailUrl.value = target.toDataURL('image/png');
  target.dataset.yaw = String(yaw.value); target.dataset.variant = props.variant;
  target.dataset.layers = JSON.stringify(visible);
}
onMounted(() => { if (stage.value) observer.observe(stage.value); scheduleDraw(); });
onUnmounted(() => { generation++; observer.disconnect(); cancelAnimationFrame(frame); });
let drag: { x: number; y: number; id: number } | null = null;
function pointerDown(event: PointerEvent) {
  if (props.thumbnail || event.button !== 0) return;
  drag = { x: event.clientX, y: event.clientY, id: event.pointerId };
  (event.currentTarget as HTMLElement).setPointerCapture(event.pointerId);
}
function pointerMove(event: PointerEvent) {
  if (!drag || drag.id !== event.pointerId) return;
  yaw.value = (yaw.value + (event.clientX - drag.x) * 0.6) % 360;
  pitch.value = Math.max(-60, Math.min(60, pitch.value - (event.clientY - drag.y) * 0.4));
  drag.x = event.clientX; drag.y = event.clientY;
}
function rotate(event: KeyboardEvent) {
  if (!['ArrowLeft', 'ArrowRight', 'ArrowUp', 'ArrowDown', 'Home'].includes(event.key)) return;
  event.preventDefault();
  if (event.key === 'Home') { yaw.value = -25; pitch.value = -10; }
  else if (event.key === 'ArrowLeft' || event.key === 'ArrowRight') yaw.value += event.key === 'ArrowLeft' ? -15 : 15;
  else pitch.value = Math.max(-60, Math.min(60, pitch.value + (event.key === 'ArrowUp' ? 10 : -10)));
}
</script>

<template>
  <div v-if="thumbnail" ref="stage" class="skin-thumbnail-stage" role="img" :aria-label="name"><img class="skin-thumbnail-canvas" :src="thumbnailUrl || undefined" alt="" aria-hidden="true" /></div>
  <div v-else class="skin-preview">
    <div ref="stage" class="skin-stage" tabindex="0" role="group" :aria-label="`${t('skinPreview')}: ${name}. ${t('skinRotateHint')}`" :title="t('skinRotateHint')" @pointerdown="pointerDown" @pointermove="pointerMove" @pointerup="drag = null" @pointercancel="drag = null" @lostpointercapture="drag = null" @keydown="rotate">
      <canvas ref="canvas" class="skin-canvas" aria-hidden="true"></canvas>
      <span v-if="!texture && !imageLoading" class="skin-placeholder">{{ t('skinNoPreview') }}</span>
    </div>
    <div class="skin-view-controls">
      <button type="button" class="icon-button" :aria-label="t('skinRotateLeft')" :title="t('skinRotateLeft')" @click="yaw -= 30"><Icon name="rotateLeft" :size="16" /></button>
      <label>{{ t('skinZoom') }}<input v-model.number="zoom" type="range" min="5" max="11" step="0.5" /></label>
      <button type="button" class="icon-button skin-rotate-right" :aria-label="t('skinRotateRight')" :title="t('skinRotateRight')" @click="yaw += 30"><Icon name="rotateLeft" :size="16" /></button>
    </div>
    <fieldset class="skin-layer-options" :title="t('skinPartsHint')">
      <legend>{{ t('skinParts') }}<span class="hint">{{ t('skinPreviewOnly') }}</span></legend>
      <button v-for="layer in layers" :key="layer.id" type="button" :aria-pressed="visible[layer.id]" :data-skin-part="layer.id" @click="visible[layer.id] = !visible[layer.id]"><Icon :name="visible[layer.id] ? 'eye' : 'eyeOff'" :size="14" />{{ t(layer.label) }}</button>
    </fieldset>
  </div>
</template>

<style scoped>
.skin-preview { display: flex; flex-direction: column; gap: 10px; height: 100%; }
.skin-stage { position: relative; flex: 1; min-height: 160px; contain: layout paint; border-radius: var(--radius-card); background: var(--surface); cursor: grab; touch-action: none; user-select: none; }
.skin-stage:active { cursor: grabbing; }
.skin-canvas { display: block; width: 100%; height: 100%; }
.skin-placeholder { position: absolute; inset: 0; display: grid; place-items: center; padding: 16px; color: var(--text-secondary); text-align: center; }
.skin-view-controls { display: flex; align-items: center; justify-content: center; gap: 12px; }
.skin-view-controls > label { display: flex; align-items: center; gap: 10px; color: var(--text-secondary); font-size: 13px; }
.skin-view-controls input { width: 120px; }
.skin-rotate-right { transform: scaleX(-1); }
.skin-layer-options { display: flex; flex-wrap: wrap; gap: 4px; }
.skin-layer-options > legend { display: flex; gap: 10px; margin-bottom: 6px; font-weight: 500; }
.skin-layer-options > legend > .hint { font-weight: 400; }
.skin-layer-options > button { display: inline-flex; align-items: center; gap: 7px; min-height: 28px; padding: 2px 10px; border-radius: var(--radius-control); color: var(--text-muted); font-size: 12px; }
.skin-layer-options > button[aria-pressed='true'] { background: var(--surface); color: var(--text); }
.skin-layer-options > button:hover { background: var(--raised); }
.skin-thumbnail-stage { position: relative; width: 100%; height: 104px; contain: layout paint; }
.skin-thumbnail-canvas { width: 100%; height: 100%; }
</style>
