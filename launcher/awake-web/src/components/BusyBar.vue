<script setup lang="ts">
defineProps<{ label: string }>();
</script>

<template><div class="busy-bar" role="progressbar" :aria-label="label"></div></template>

<style scoped>
.busy-bar { position: relative; height: 4px; overflow: hidden; border-radius: 2px; background: var(--hover); }
.busy-bar::before { content: ''; position: absolute; inset: 0 60% 0 0; border-radius: inherit; background: var(--accent); animation: busy 1.4s ease-in-out infinite; }
@keyframes busy { from { transform: translateX(-100%); } to { transform: translateX(250%); } }
</style>
