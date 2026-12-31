<script setup lang="ts">
import { ref, watch } from 'vue';
const props = defineProps<{ url: string; name: string; size: number }>();
const failed = ref(false);
watch(() => props.url, () => { failed.value = false; });
</script>

<template>
  <img v-if="url && !failed" class="instance-icon" :src="url" :width="size" :height="size" loading="lazy" decoding="async" alt="" @error="failed = true" />
  <svg v-else class="instance-icon" :width="size" :height="size" viewBox="0 0 32 32" aria-hidden="true"><rect width="32" height="32" /><text x="16" y="22" text-anchor="middle">{{ [...name][0] }}</text></svg>
</template>

<style scoped>
.instance-icon { border-radius: 4px; object-fit: contain; }
rect { fill: var(--hover); }
text { fill: var(--text-secondary); font-size: 16px; font-weight: 600; }
</style>
