import { fileURLToPath } from "node:url";
import { defineConfig } from "vitest/config";
import { manualPlugin } from "./build/manual_plugin";

// The Manual page is built from the user guide in docs/user (see build/manual.ts).
const docsUser = fileURLToPath(new URL("../docs/user", import.meta.url));

// The server embeds exactly four files with fixed names (no hash), so the build writes
// index.html, assets/app.js, assets/app.css and assets/logo.webp. The content policy of the
// server allows no inline script or style, so the module-preload polyfill (inline code) is off
// and every image is a file (assetsInlineLimit 0).
export default defineConfig({
  plugins: [manualPlugin(docsUser)],
  oxc: { jsx: { runtime: "automatic", importSource: "preact" } },
  build: {
    outDir: "../build/frontend/dist",
    emptyOutDir: true,
    assetsInlineLimit: 0,
    cssCodeSplit: false,
    sourcemap: false,
    modulePreload: { polyfill: false },
    rollupOptions: {
      output: {
        entryFileNames: "assets/app.js",
        chunkFileNames: "assets/[name].js",
        assetFileNames: (asset) =>
          (asset.names ?? []).some((name) => name.endsWith(".css"))
            ? "assets/app.css"
            : "assets/[name][extname]",
      },
    },
  },
  test: {
    environment: "node",
    include: ["src/**/*.test.ts", "build/**/*.test.ts"],
  },
});
