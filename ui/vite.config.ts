import { defineConfig } from 'vite';

// The plugin embeds these four files by name, so the names must not be hashed.
export default defineConfig({
  base: './',
  build: {
    target: 'safari15',
    assetsInlineLimit: 0,
    modulePreload: false,
    rollupOptions: {
      output: {
        entryFileNames: 'app.js',
        assetFileNames: (asset) => (asset.names?.[0]?.endsWith('.woff2') ? 'geist.woff2' : 'app[extname]'),
        codeSplitting: false,
      },
    },
  },
  server: { port: 5173, strictPort: true },
});
