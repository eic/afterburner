import { defineConfig } from 'astro/config';

// GitHub Pages serves this site at https://eic.github.io/afterburner/.
// The workflow sets SITE and BASE from the repository it runs in, so a fork publishes under its own address.
export default defineConfig({
  site: process.env.SITE ?? 'https://eic.github.io',
  base: process.env.BASE ?? '/afterburner',
  trailingSlash: 'always',
});
