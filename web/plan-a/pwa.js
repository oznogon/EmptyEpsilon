// Shared PWA registration for the launcher and the game renderer.
if ('serviceWorker' in navigator) {
  window.addEventListener('load', () => {
    navigator.serviceWorker.register('./sw.js').catch((error) => {
      console.warn('service worker registration failed:', error);
    });
  });
}
