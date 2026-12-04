# afterburner documentation site

The site is built with [Astro](https://astro.build) and published with GitHub Pages at
https://eic.github.io/afterburner/ by `.github/workflows/docs.yml`.

## Run it locally

Node 22.23 or newer is needed.

```bash
cd docs
npm install
npm run dev
```

`npm run dev` serves the site at http://localhost:4321/afterburner/ and reloads on every change.
`npm run build` writes the static site to `docs/dist/`, and `npm run preview` serves that build.

## Layout

| path | content |
|---|---|
| `src/site.js` | the list of pages: address, titles, description. The navigation and the start page use it. |
| `src/layouts/Page.astro` | the frame of every page: header, navigation, footer, styles, KaTeX |
| `src/pages/index.astro` | the start page |
| `src/pages/<name>.astro` | one short file per page; it puts `src/fragments/<name>.html` into the frame |
| `src/fragments/<name>.html` | the page itself as plain HTML, with its own `<style>` and scripts |
| `src/styles/global.css` | colors (light and dark), typography, tables, figures, drawing classes |
| `public/beam-sim.js` | the simulation that the line-by-line page runs in the browser |
| `public/figure-data.js`, `public/charts.js` | measured numbers and chart code of the crossing-frame page |
| `scripts/fill_code_excerpts.py` | fills the code excerpts of the line-by-line page from `cpp/` |

The pages are kept as HTML fragments because their formulas and scripts are full of braces, which an `.astro` file
would read as expressions. Formulas are written as LaTeX between `\( \)` and `\[ \]` and rendered in the browser by
KaTeX, which is bundled with the site.

## Add a page

1. Write `src/fragments/<name>.html`, starting with `<main>`.
2. Copy one of the files in `src/pages/` to `src/pages/<name>.astro` and change the two names in it.
3. Add the page to `src/site.js`.

Link to another page of the site with a relative address, for example `../line-by-line/`.

## Publishing

A pull request that touches `docs/` builds the site as a check. A push to `main` builds and deploys it. The
repository needs **Settings > Pages > Source** set to **GitHub Actions** once. The workflow passes the address of the
repository it runs in to `astro.config.mjs` (`SITE`, `BASE`), so a fork publishes under its own address.
