/* Beam-effects simulation used by beam-effects-line-by-line.html.
   A JavaScript re-implementation of ab::Afterburner::process_event and the abconv event loop
   (eic/afterburner, branch fix/ip6-frame, commit be8b50d). Lengths in mm, time in mm (c = 1), energies in GeV.
   The random generator is this file's own, so its seeds are unrelated to abconv's. */
(function (root) {
  "use strict";

  // ---- random numbers: mulberry32 uniform, Marsaglia polar Gaussian
  function makeRng(seed) {
    let a = seed >>> 0, spare = null, draws = 0;
    function uniform() {
      a = (a + 0x6D2B79F5) | 0;
      let t = Math.imul(a ^ (a >>> 15), 1 | a);
      t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
      return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    }
    return {
      gauss(width) {
        draws++;
        if (spare !== null) { const s = spare; spare = null; return s * width; }
        let u, v, r;
        do { u = 2 * uniform() - 1; v = 2 * uniform() - 1; r = u * u + v * v; } while (r >= 1 || r === 0);
        const f = Math.sqrt(-2 * Math.log(r) / r);
        spare = v * f;
        return u * f * width;
      },
      draws() { return draws; }
    };
  }

  // ---- three-vectors
  const add = (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]];
  const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
  const mul = (a, k) => [a[0] * k, a[1] * k, a[2] * k];
  const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
  const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
  const mag = (a) => Math.sqrt(dot(a, a));
  const unit = (a) => mul(a, 1 / mag(a));
  // active right-handed rotation of v about the unit axis n by angle (CLHEP::HepRotation(axis, angle) * v)
  function rotate(n, angle, v) {
    const c = Math.cos(angle), s = Math.sin(angle);
    return add(add(mul(v, c), mul(cross(n, v), s)), mul(n, dot(n, v) * (1 - c)));
  }

  // ---- the preset ip6_hidiv_100x10 (EicConfigurator.cc 1399-1431) and the head-on beams
  const PRESET = {
    name: "ip6_hidiv_100x10",
    crossHor: -25e-3, crossVer: 100e-6,
    ion: { energy: 100, mass: 0.93827208816, divHor: 220e-6, divVer: 220e-6, betaCrab: 500000, betaStarHor: 630, betaStarVer: 57,
           emitHor: 30e-6, emitVer: 2.7e-6, bunchLength: 70 },
    electron: { energy: 10, mass: 0.00051099895, divHor: 145e-6, divVer: 105e-6, betaCrab: 150000, betaStarHor: 960, betaStarVer: 120,
                emitHor: 20e-6, emitVer: 1.3e-6, bunchLength: 7 }
  };

  const collisionWidth = (a, b) => a * b / Math.sqrt(a * a + b * b);            // Afterburner.cc 37-40

  // Afterburner.cc 117-136
  function smearBeamDivergence(rng, beamDir, beam, bunchZ, crabHor) {
    const yAxis = [0, 1, 0];
    const horizontal = bunchZ * crabHor + rng.gauss(beam.divHor);
    const vertical = rng.gauss(beam.divVer);
    const outOfPlane = cross(yAxis, beamDir);
    const afterHor = rotate(yAxis, horizontal, beamDir);
    return { horizontal, vertical, dir: rotate(unit(outOfPlane), vertical, afterHor) };
  }

  // Afterburner.cc 162-201
  function crossingTransform(uIonIn, uEIn, vIon, vE) {
    const zAxis = [0, 0, 1];
    const uIon = unit(uIonIn), uE = unit(uEIn);
    const sinT = mag(cross(uIon, uE)), cosT = -dot(uIon, uE);
    let axis = uIon, beta = [0, 0, 0], g = 0, alphaIon = 0, alphaE = 0, boostDir = [0, 0, 0];
    if (sinT > 0) {
      const a = 1 / vIon + 1 / vE, k = 1 / (vIon * vE);
      g = 2 * sinT / (a * cosT + Math.sqrt(a * a * cosT * cosT + 4 * k * sinT * sinT));
      alphaIon = Math.atan(g / vIon); alphaE = Math.atan(g / vE);
      const sinSum = Math.sin(alphaIon + alphaE);
      axis = unit(mul(sub(mul(uIon, Math.sin(alphaE)), mul(uE, Math.sin(alphaIon))), 1 / sinSum));
      boostDir = unit(mul(add(mul(uIon, Math.cos(alphaE)), mul(uE, Math.cos(alphaIon))), 1 / sinSum));
      beta = mul(boostDir, g / Math.sqrt(1 + g * g));
    }
    const rotAxisRaw = cross(zAxis, axis), sinR = mag(rotAxisRaw), cosR = dot(zAxis, axis);
    let rotAxis = [0, 1, 0], rotAngle = 0;
    if (sinR > 0) { rotAxis = mul(rotAxisRaw, 1 / sinR); rotAngle = Math.atan2(sinR, cosR); }
    else if (cosR <= 0) { rotAngle = Math.PI; }
    return { theta: Math.atan2(sinT, cosT), g, alphaIon, alphaE, axis, boostDir, beta, gamma: Math.sqrt(1 + g * g), rotAxis, rotAngle };
  }

  // rotation, then boost, of a four-vector [x, y, z, t] (CLHEP::HepBoost * CLHEP::HepRotation)
  function applyTransform(tr, v) {
    const r = rotate(tr.rotAxis, tr.rotAngle, [v[0], v[1], v[2]]);
    const b2 = dot(tr.beta, tr.beta);
    if (b2 === 0) return [r[0], r[1], r[2], v[3]];
    const gamma = 1 / Math.sqrt(1 - b2), bp = dot(tr.beta, r);
    const k = (gamma - 1) * bp / b2 + gamma * v[3];
    return [r[0] + k * tr.beta[0], r[1] + k * tr.beta[1], r[2] + k * tr.beta[2], gamma * (v[3] + bp)];
  }
  const rotateOnly = (tr, v) => { const r = rotate(tr.rotAxis, tr.rotAngle, [v[0], v[1], v[2]]); return [r[0], r[1], r[2], v[3]]; };

  function headOnBeams(cfg) {
    const pI = Math.sqrt(cfg.ion.energy ** 2 - cfg.ion.mass ** 2), pE = Math.sqrt(cfg.electron.energy ** 2 - cfg.electron.mass ** 2);
    return { ion: [0, 0, pI, cfg.ion.energy], electron: [0, 0, -pE, cfg.electron.energy] };
  }

  // one event, every intermediate value kept
  function simulateEvent(cfg, rng) {
    const ev = {};
    const beams = headOnBeams(cfg);
    // Converter.cc 84-90: beam velocities
    ev.vIon = beams.ion[2] / beams.ion[3]; ev.vE = -beams.electron[2] / beams.electron[3];
    // Afterburner.cc 51-52: places in the bunches
    ev.ionZ = rng.gauss(cfg.ion.bunchLength);
    ev.electronZ = rng.gauss(cfg.electron.bunchLength);
    // 55-60: overlap widths
    ev.sigIonHor = Math.sqrt(cfg.ion.betaStarHor * cfg.ion.emitHor); ev.sigIonVer = Math.sqrt(cfg.ion.betaStarVer * cfg.ion.emitVer);
    ev.sigEHor = Math.sqrt(cfg.electron.betaStarHor * cfg.electron.emitHor); ev.sigEVer = Math.sqrt(cfg.electron.betaStarVer * cfg.electron.emitVer);
    ev.sigHor = collisionWidth(ev.sigIonHor, ev.sigEHor); ev.sigVer = collisionWidth(ev.sigIonVer, ev.sigEVer);
    // 72-78: when and where the two particles meet
    const half = cfg.crossHor / 2, cc = Math.cos(half), tc = Math.tan(half);
    ev.tInt = (ev.electronZ - ev.ionZ) / (2 * cc);
    ev.zInt = (ev.electronZ + ev.ionZ) / 2;
    ev.zBunch = cc * ev.tInt;
    ev.xOffset = ev.zBunch * tc;
    // 82-91: transverse position inside the overlap
    ev.xSmear = rng.gauss(ev.sigHor); ev.ySmear = rng.gauss(ev.sigVer);
    ev.xAcc = ev.xOffset + ev.xSmear; ev.yAcc = ev.ySmear;
    // 95-104: RotY(theta/2), Afterburner.cc 15-20
    ev.vertex = [ev.xAcc * Math.cos(half) + ev.zInt * Math.sin(half), ev.yAcc, ev.zInt * Math.cos(half) - ev.xAcc * Math.sin(half), ev.tInt];
    // 237-243: ideal beam directions
    const h = cfg.crossHor, v = cfg.crossVer;
    ev.idealE = [0, 0, -1];
    ev.idealIon = [Math.sin(h), Math.cos(h) * Math.sin(v), Math.cos(h) * Math.cos(v)];
    // 268-272: crab slopes
    ev.crabIon = half / Math.sqrt(cfg.ion.betaCrab * cfg.ion.betaStarHor);
    ev.crabE = half / Math.sqrt(cfg.electron.betaCrab * cfg.electron.betaStarHor);
    // 274-275: this event's beam directions
    ev.ionSmear = smearBeamDivergence(rng, ev.idealIon, cfg.ion, ev.ionZ, ev.crabIon);
    ev.eSmear = smearBeamDivergence(rng, ev.idealE, cfg.electron, ev.electronZ, ev.crabE);
    ev.uIon = ev.ionSmear.dir; ev.uE = ev.eSmear.dir;
    // 300: rotation and boost
    ev.tr = crossingTransform(ev.uIon, ev.uE, ev.vIon, ev.vE);
    // Converter.cc 105-127: apply to the beams
    ev.headOn = beams;
    ev.rotated = { ion: rotateOnly(ev.tr, beams.ion), electron: rotateOnly(ev.tr, beams.electron) };
    ev.out = { ion: applyTransform(ev.tr, beams.ion), electron: applyTransform(ev.tr, beams.electron) };
    return ev;
  }

  // a head-on particle with a decay vertex, taken through Converter.cc 105-127
  function transformDecay(ev, mom, flight) {
    const p = [mom[0], mom[1], mom[2]], pm = mag(p), speed = pm / mom[3];
    const posHeadOn = [p[0] / pm * flight, p[1] / pm * flight, p[2] / pm * flight, flight / speed];
    const momOut = applyTransform(ev.tr, mom), posBoosted = applyTransform(ev.tr, posHeadOn);
    const posOut = [posBoosted[0] + ev.vertex[0], posBoosted[1] + ev.vertex[1], posBoosted[2] + ev.vertex[2], posBoosted[3] + ev.vertex[3]];
    const d = [posBoosted[0], posBoosted[1], posBoosted[2]], po = [momOut[0], momOut[1], momOut[2]];
    return { momHeadOn: mom, posHeadOn, momOut, posOut, angle: Math.atan2(mag(cross(d, po)), dot(d, po)) };
  }

  function simulateMany(cfg, seed, n) {
    const rng = makeRng(seed), events = [];
    for (let i = 0; i < n; i++) events.push(simulateEvent(cfg, rng));
    return events;
  }

  const MM_TO_PS = 1 / 0.299792458;
  const api = { makeRng, PRESET, simulateEvent, simulateMany, transformDecay, applyTransform, crossingTransform, headOnBeams,
                vec: { add, sub, mul, dot, cross, mag, unit, rotate }, MM_TO_PS };
  if (typeof module !== "undefined" && module.exports) module.exports = api; else root.BeamSim = api;
})(typeof window !== "undefined" ? window : globalThis);
