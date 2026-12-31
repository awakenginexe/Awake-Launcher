<script setup lang="ts">
import { computed, ref, watch } from 'vue';
import type { Instance } from '../features/library/model.ts';
import InstanceIcon from './InstanceIcon.vue';

const props = defineProps<{ instance: Instance; sizes: string; eager?: boolean; iconSize?: number }>();
const failed = ref(false);
const cover = computed(() => failed.value ? '' : props.instance.coverUrl);
watch(() => props.instance.coverUrl, () => { failed.value = false; });
</script>

<template>
  <img v-if="cover" :key="cover" class="cover-image" :sizes="sizes" :srcset="`${cover}/320.webp 320w, ${cover}/640.webp 640w, ${cover}/1280.webp 1280w`" :src="`${cover}/640.webp`" width="640" height="360" :loading="eager ? 'eager' : 'lazy'" :fetchpriority="eager ? 'high' : undefined" decoding="async" draggable="false" alt="" @error="failed = true" />
  <span v-else class="cover-fallback"><InstanceIcon v-if="iconSize" :url="instance.iconUrl" :name="instance.name" :size="iconSize" /></span>
</template>

<style scoped>
.cover-image { width: 100%; height: 100%; object-fit: cover; }
.cover-fallback { display: grid; place-items: center; width: 100%; height: 100%; background: var(--raised); }
</style>
