import { defineConfig } from "vite";

export default defineConfig({
    build: { rollupOptions: { input: ["index.html", "generated.html"] } },
    server: { proxy: { "/api": process.env.MAP_EDITOR_API ?? "http://127.0.0.1:8765" } },
    test: { exclude: ["**/node_modules/**", "**/dist/**", "**/*.spec.ts"] },
});
