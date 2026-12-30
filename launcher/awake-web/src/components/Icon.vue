<script lang="ts">
// Drawn on a 20px grid with square caps and mitred joins, so the set reads as blocks rather than as a rounded stock library.
const paths = {
  library: 'M2.5 8.5h15v9h-15zM4.5 5.5h11M6.5 2.5h7',
  grid: 'M3 3h6v6H3zM11 3h6v6h-6zM3 11h6v6H3zM11 11h6v6h-6z',
  list: 'M3 4h3v3H3zM3 12h3v3H3zM9 5.5h8M9 13.5h8',
  discover: 'M10 2.5 17.5 10 10 17.5 2.5 10zM10 7v6M7 10h6',
  skins: 'M7 3 2.5 6v4H6v7h8v-7h3.5V6L13 3c-.6 1.6-5.4 1.6-6 0z',
  settings: 'M2.5 5.5h7M13.5 5.5h4M2.5 14.5h4M10.5 14.5h7M9.5 3.5h4v4h-4zM6.5 12.5h4v4h-4z',
  search: 'M3 3h9v9H3zM12 12l5 5',
  plus: 'M10 3.5v13M3.5 10h13',
  import: 'M10 2.5v9M6.5 8 10 11.5 13.5 8M3 12.5v4.5h14v-4.5',
  export: 'M10 12V3M6.5 6.5 10 3l3.5 3.5M3 12.5v4.5h14v-4.5',
  download: 'M10 2.5v10M6 8.5l4 4 4-4M3 17h14',
  folder: 'M2.5 4h5.5l2 2.5h7.5V16h-15z',
  group: 'M5 2.5h12.5V13M2.5 6H14v11.5H2.5z',
  edit: 'M3 17v-3.5L13.5 3 17 6.5 6.5 17zM11 5.5 14.5 9',
  copy: 'M7 7h10v10H7zM13 4V3H3v10h1',
  trash: 'M3 5h14M7.5 5V2.5h5V5M5 5l.8 12h8.4L15 5M8.5 8.5v5M11.5 8.5v5',
  image: 'M2.5 3.5h15v13h-15zM3 14l4.5-4.5 3.5 3.5 2.5-2.5 4 4M12 7h1.5',
  undo: 'M7 3 3 7l4 4M3.5 7H13v8.5H6',
  refresh: 'M16.5 3v5h-5M16 8a6.5 6.5 0 1 0 .3 4',
  back: 'M9 3.5 2.5 10 9 16.5M3 10h14.5',
  left: 'M12.5 4 6.5 10l6 6',
  right: 'M7.5 4l6 6-6 6',
  down: 'M4 7.5l6 6 6-6',
  close: 'M4 4l12 12M16 4 4 16',
  check: 'M3 10.5 8 15.5 17 5.5',
  alert: 'M10 2.5 18 17H2zM10 8v4M10 13.7v1.3',
  info: 'M3 3h14v14H3zM10 9v5M10 5.7V7',
  log: 'M2.5 3.5h15v13h-15zM5.5 7.5 8 10l-2.5 2.5M10 13h4.5',
  user: 'M6.5 3h7v6.5h-7zM3 17.5V13h14v4.5',
  java: 'M3 7h11v9H3zM14 9h3.5v4.5H14M6 2v2.5M8.5 2v2.5M11 2v2.5',
  memory: 'M4.5 4.5h11v11h-11zM8 8h4v4H8zM7 2v2.5M13 2v2.5M7 15.5V18M13 15.5V18M2 7h2.5M2 13h2.5M15.5 7H18M15.5 13H18',
  graphics: 'M2.5 5h15v9h-15zM5.5 8h4v3h-4zM12 8h3M12 11h3M5 14v3M8 14v3',
  window: 'M2.5 3.5h15v13h-15zM2.5 7h15',
  appearance: 'M2.5 3.5h15v13h-15zM10 3.5v13M12.5 7h2.5M12.5 10h2.5',
  link: 'M8.5 6H3v8h5.5M11.5 6H17v8h-5.5M7 10h6',
  bug: 'M6.5 7h7v9.5h-7zM8 7V4h4v3M2.5 6l4 3M2.5 12h4M3 17.5l3.5-3M17.5 6l-4 3M17.5 12h-4M17 17.5l-3.5-3',
  external: 'M8 4H3v13h13v-5M11 3h6v6M17 3l-8 8',
  eye: 'M1.5 10 6 5h8l4.5 5-4.5 5H6zM8.5 8.5h3v3h-3z',
  eyeOff: 'M1.5 10 6 5h8l4.5 5-4.5 5H6zM8.5 8.5h3v3h-3zM3 17 17 3',
  rotateLeft: 'M3.5 3v5h5M4 8a6.5 6.5 0 1 1-.3 4',
} as const;
const solid = {
  play: 'M5 2.5 17 10 5 17.5z',
  stop: 'M4 4h12v12H4z',
  pin: 'M6 2h8v2l-1 1v4l3 3v1.5h-5V18H9v-4.5H4V12l3-3V5L6 4z',
  more: 'M3 8.5h3v3H3zM8.5 8.5h3v3h-3zM14 8.5h3v3h-3z',
  microsoft: 'M2.5 2.5h7v7h-7zM10.5 2.5h7v7h-7zM2.5 10.5h7v7h-7zM10.5 10.5h7v7h-7z',
} as const;
export type IconName = keyof typeof paths | keyof typeof solid;
</script>

<script setup lang="ts">
withDefaults(defineProps<{ name: IconName; size?: number }>(), { size: 18 });
</script>

<template>
  <svg v-if="name in solid" viewBox="0 0 20 20" :width="size" :height="size" fill="currentColor" aria-hidden="true"><path :d="solid[name as keyof typeof solid]" /></svg>
  <svg v-else viewBox="0 0 20 20" :width="size" :height="size" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="square" aria-hidden="true"><path :d="paths[name as keyof typeof paths]" /></svg>
</template>
