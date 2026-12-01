// The pages of the site, in reading order. The layout's navigation and the start page both use this list.
export const pages = [
  {
    slug: 'beam-effects',
    nav: 'Beam effects and fixes',
    title: 'Beam effects and the 2026 fixes',
    description:
      'What the EIC beam effects are, what a Lorentz boost does, which problems were found in abconv and eicBeamShape in 2026, what each fix changes and whether existing samples are affected.',
    reader: 'Start here. No knowledge of accelerators is assumed.',
  },
  {
    slug: 'line-by-line',
    nav: 'Line by line',
    title: 'Beam effects line by line',
    description:
      'The afterburner code read in the order it runs: each step with its code lines, its formula, a picture and the numbers of one simulated event.',
    reader: 'For anyone who wants to see how one event gets its collision point, beam directions, rotation and boost.',
  },
  {
    slug: 'crossing-frame',
    nav: 'Crossing frame',
    title: 'The crossing frame of abconv',
    description:
      'The frame defects of abconv v0.2.1 step by step, what pull requests #38 and #42 change, and how the defects came in with the 2021 port.',
    reader: 'For reviewers and maintainers: every step of the transform, with drawings and measured numbers.',
  },
];
