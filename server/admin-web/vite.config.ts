import vue from "@vitejs/plugin-vue";
import { defineConfig } from "vite";
export default defineConfig({
  plugins: [vue()],
  server: {
    proxy: {
      "/admin/api": { target: "http://127.0.0.1:12344", changeOrigin: false },
      "/api/v1": { target: "http://127.0.0.1:12344", changeOrigin: false },
    },
  },
});
