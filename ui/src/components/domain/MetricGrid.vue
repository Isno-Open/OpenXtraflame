<template>
  <!-- La grille des mesures (MetricTile) : declaree une fois, la meme partout. -->
  <div class="metrics"><slot /></div>
</template>

<style scoped>
.metrics{display:grid;gap:12px;grid-template-columns:repeat(auto-fill,minmax(170px,1fr))}
</style>
