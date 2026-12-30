<script setup lang="ts">
defineProps<{ title: string; body?: string }>();
</script>

<template>
  <div class="empty-state">
    <h2>{{ title }}</h2>
    <p v-if="body" class="secondary">{{ body }}</p>
    <div v-if="$slots.default" class="empty-actions"><slot /></div>
  </div>
</template>

<style scoped>
.empty-state { display: grid; justify-items: center; gap: 8px; max-width: 520px; margin: 0 auto; padding: 72px 16px; text-align: center; }
.empty-actions { display: flex; flex-wrap: wrap; justify-content: center; gap: 10px; margin-top: 16px; }
</style>
