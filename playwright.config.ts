import { defineConfig } from '@playwright/test';
const port = Number(process.env.PORT ?? 5199);
export default defineConfig({
  testDir: 'tests/e2e', timeout: 90000, workers: 1, reporter: 'line',
  use: { baseURL: `http://localhost:${port}`, viewport: { width: 1440, height: 900 }, launchOptions: { executablePath: process.env.CHROME ?? '/usr/bin/google-chrome', args: ['--no-sandbox', '--autoplay-policy=no-user-gesture-required', '--use-fake-ui-for-media-stream', '--use-fake-device-for-media-stream'] } },
  webServer: { command: `npx vite --port ${port} --strictPort`, port, reuseExistingServer: true },
});
