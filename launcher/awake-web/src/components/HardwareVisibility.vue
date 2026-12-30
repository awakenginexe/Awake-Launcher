<script setup lang="ts">
import Icon from './Icon.vue';
defineProps<{ visible: boolean; label: string }>();
const emit = defineEmits<{ (e: 'toggle'): void }>();
</script>

<template>
  <button class="icon-button hardware-visibility" type="button" :aria-label="label" :title="label" :aria-pressed="visible" @click="emit('toggle')"><Icon :name="visible ? 'eye' : 'eyeOff'" /></button>
</template>
