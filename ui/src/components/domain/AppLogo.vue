<template>
  <!-- Le logo du projet : une flamme bleue a gauche, une orange a droite et un reflet clair entre les deux. Le meme
       dessin que l'icone de l'onglet (index.html). -->
  <svg class="logo" viewBox="8 7 48 49" fill="none" aria-hidden="true">
    <defs>
      <linearGradient id="logo-blue" x1="16" y1="54" x2="36" y2="10" gradientUnits="userSpaceOnUse">
        <stop offset="0" stop-color="#3B6FB6" />
        <stop offset=".6" stop-color="#5B8FD9" />
        <stop offset="1" stop-color="#8AB4F8" />
      </linearGradient>
      <linearGradient id="logo-orange" x1="30" y1="54" x2="48" y2="18" gradientUnits="userSpaceOnUse">
        <stop offset="0" stop-color="#E87A3E" />
        <stop offset=".55" stop-color="#F29C58" />
        <stop offset="1" stop-color="#FFC278" />
      </linearGradient>
    </defs>
    <path fill="url(#logo-blue)"
          d="M32.5 7.5C29.5 14.5 23.5 19.5 19.2 26.2C14.8 33 14.2 41.2 18.8 47.8C22.2 52.7 27.6 55.5 33.4 55.5C26.8 53.2 23.2 46.8 24.4 39.8C25.5 33.2 30.8 28.5 33.5 22.8C34.9 19.8 35.1 14 32.5 7.5Z" />
    <path fill="url(#logo-orange)"
          d="M35.2 16.8C36.8 22.5 34.5 27.2 31.2 32C28.1 36.5 26.8 41.8 29.1 47C30.8 50.8 34.1 53.8 38.2 54.8C44.8 53.4 49.5 47.2 49.8 40C50.1 32.5 45.2 26.5 40.5 21.8C38.6 19.9 36.8 18.2 35.2 16.8Z" />
    <path fill="#FFE2B0" opacity=".35"
          d="M34.2 33.5C35.5 37.2 34.2 41.5 32.8 44.8C31.8 47.2 32.4 50.2 34.8 52.1C33.4 49.5 34.5 46.2 37.2 43.2C39.2 41 40.2 38.2 39.5 35.2C38.2 37.2 36.2 36 34.2 33.5Z" />
  </svg>
</template>

<style scoped>
.logo{flex:none;filter:drop-shadow(0 2px 6px rgba(0,0,0,.35))}
</style>
