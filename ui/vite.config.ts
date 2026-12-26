import { defineConfig } from "vite";
import { viteSingleFile } from "vite-plugin-singlefile";

// The plugin embeds a single self-contained index.html (scripts, styles and
// fonts inlined), so the WebView never needs to fetch anything.
export default defineConfig({
  plugins: [viteSingleFile()],
  build: {
    target: ["safari14", "chrome100"],
    assetsInlineLimit: 100_000_000,
    cssCodeSplit: false,
    reportCompressedSize: false,
  },
  // The browser mock reads the factory presets from ../assets
  server: { port: 5173, strictPort: true, fs: { allow: [".."] } },
});
