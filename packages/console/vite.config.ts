import { defineConfig } from "vite";
import react from "@vitejs/plugin-react";

export default defineConfig({
  plugins: [react()],
  server: {
    port: 3000,
    proxy: {
      "/documents": "http://localhost:7700",
      "/compact":   "http://localhost:7700",
      "/health":    "http://localhost:7700",
    },
  },
});
