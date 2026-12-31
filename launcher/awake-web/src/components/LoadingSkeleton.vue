<script setup lang="ts">
withDefaults(defineProps<{ label: string; rows?: number }>(), { rows: 3 });
</script>

<template>
  <div class="loading-skeleton" role="status" aria-busy="true">
    <span class="visually-hidden">{{ label }}</span>
    <div v-for="row in rows" :key="row" aria-hidden="true"></div>
  </div>
</template>

<style scoped>
.loading-skeleton { display: grid; gap: 8px; width: 100%; }
.loading-skeleton > div { height: 40px; border-radius: var(--radius-control); background: linear-gradient(90deg, var(--surface) 25%, var(--raised) 50%, var(--surface) 75%); background-size: 200% 100%; animation: awake-shimmer 1.4s ease-in-out infinite; }
</style>
