<template>
  <!-- Le logo du projet (une flamme dans le cadre arrondi des logos ISNO), en currentColor : il prend la couleur du
       theme. Le meme dessin que l'icone de l'onglet (index.html). -->
  <svg class="logo" viewBox="0 0 32 32" fill="none" aria-hidden="true">
    <rect x="3" y="3" width="26" height="26" rx="6.5" stroke="currentColor" stroke-width="2.2" />
    <path d="M16 6.5c-3 4-5.2 7-5.2 11a5.2 5.2 0 0 0 10.4 0c0-4-2.2-7-5.2-11z" fill="currentColor" />
    <path d="M16 15c-1.4 1.9-2.2 3.2-2.2 4.6a2.2 2.2 0 0 0 4.4 0c0-1.4-.8-2.7-2.2-4.6z" fill="var(--surface)" />
  </svg>
</template>

<style scoped>
.logo{flex:none;color:var(--accent)}
</style>
