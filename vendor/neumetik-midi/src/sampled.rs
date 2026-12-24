// Copyright 2026 ansiapps. Neumetik MIDI, MIT licensed: see LICENSE.

//! A note played from a sound bank's sample: one region of a SoundFont or
//! DLS instrument, read at the note's pitch (between samples by straight
//! lines, a cubic or a windowed sinc: [`Interpolation`]), its loop gone
//! round, then the low-pass filter, the volume
//! envelope and the region's level. As for Neumetik's own voices, the
//! envelopes, LFOs, pitch and filter are worked out once a block; only
//! the sample, the filter and the level's ramp run every sample.

use std::sync::OnceLock;

use crate::bank::{seconds, Envelope, Looping, Region};
use crate::voice::{Coef, Controls, Memo, Svf};

/// How a sound bank's samples are read between their points, a quality
/// setting ([`Synth::set_interpolation`](crate::Synth::set_interpolation)).
/// Each costs more than the one before; a note keeps the one it started
/// with.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum Interpolation {
    /// A straight line between two points: the cheapest, and the default.
    #[default]
    Linear,
    /// A cubic (Hermite, Catmull-Rom) through four points: smoother, less
    /// of the dull top and of the images a straight line leaves.
    Cubic,
    /// A windowed sinc of sixteen points (Kaiser, a table made once): the
    /// cleanest, flat almost to the top.
    Sinc,
}

/// The sinc's taps, and its table's phases a point.
const TAPS: usize = 16;
const PHASES: usize = 1024;

/// The windowed sinc for every phase between two points: `PHASES + 1` rows
/// of `TAPS`, for the points from 7 before to 8 after, each row summing to 1.
pub(crate) fn sinc_table() -> &'static [[f32; TAPS]] {
    static TABLE: OnceLock<Vec<[f32; TAPS]>> = OnceLock::new();
    TABLE.get_or_init(|| {
        // Kaiser window, beta 7; the cutoff at Nyquist. Chosen by measuring
        // a sine read at random places: 68, 62 and 58 dB at 5, 10 and 15
        // kHz (at 44.1 kHz), where eight points reach 64, 40 and 17.
        let bessel = |x: f64| {
            let (mut sum, mut term) = (1.0, 1.0);
            for k in 1..40 {
                term *= (x / 2.0 / f64::from(k)).powi(2);
                sum += term;
            }
            sum
        };
        let (beta, cutoff, half) = (7.0, 1.0, TAPS as f64 / 2.0);
        (0..=PHASES)
            .map(|p| {
                let f = p as f64 / PHASES as f64;
                let mut row = [0f64; TAPS];
                for (k, w) in row.iter_mut().enumerate() {
                    let x = k as f64 - (TAPS / 2 - 1) as f64 - f;
                    let sinc = if x.abs() < 1e-12 { 1.0 } else { (std::f64::consts::PI * x * cutoff).sin() / (std::f64::consts::PI * x) };
                    let r = (x / half).clamp(-1.0, 1.0);
                    *w = sinc * bessel(beta * (1.0 - r * r).sqrt()) / bessel(beta);
                }
                let sum: f64 = row.iter().sum();
                row.map(|w| (w / sum) as f32)
            })
            .collect()
    })
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
enum Stage {
    Delay,
    Attack,
    Hold,
    Decay,
    Sustain,
    Release,
    Done,
}

/// The quietest level that counts: -96 dB, in centibels.
const SILENT: f32 = 960.0;

/// An envelope as it plays: the volume envelope's level is an
/// attenuation (centibels down from the peak), straight lines in decibels
/// as both formats have it, but for its attack, a straight line up in
/// level; the modulation envelope's is a level, 0 to 1, all straight.
#[derive(Clone, Copy, Debug)]
struct Env {
    volume: bool,
    stage: Stage,
    /// Seconds into the stage.
    t: f32,
    delay: f32,
    attack: f32,
    hold: f32,
    /// How fast the decay and release fall: centibels (or level) a second.
    decay: f32,
    release: f32,
    sustain: f32,
    /// The attenuation in the decay and release (the volume envelope's),
    /// or the level (the modulation envelope's).
    at: f32,
    /// Its output, 0 to 1.
    out: f32,
    /// The volume's attenuation as a level.
    linear: Memo,
}

impl Env {
    /// `times`: octaves the attack, decay and release move by (the sound
    /// controllers, 0 none).
    fn new(e: &Envelope, volume: bool, key: f32, vel: f32, times: [f32; 3]) -> Env {
        let [ta, td, tr] = times.map(|o| 2f32.powf(o));
        let below = e.key_center - key;
        // The shortest release that doesn't click.
        let release = (seconds(e.release) * tr).max(if volume { 0.004 } else { 0.001 });
        let full = if volume { e.range } else { 1.0 };
        Env {
            volume,
            stage: Stage::Delay,
            t: 0.0,
            delay: seconds(e.delay),
            attack: seconds(e.attack + e.vel_attack * vel) * ta,
            hold: seconds(e.hold + e.key_hold * below),
            decay: full / (seconds(e.decay + e.key_decay * below) * td).max(0.001),
            release: full / release,
            sustain: e.sustain,
            at: if volume { 0.0 } else { 1.0 },
            out: 0.0,
            linear: Memo::default(),
        }
    }

    fn level(&mut self) -> f32 {
        if self.volume {
            if self.at >= SILENT {
                0.0
            } else {
                self.linear.get(self.at, |at| 10f32.powf(-at / 200.0))
            }
        } else {
            self.at.max(0.0)
        }
    }

    fn release(&mut self) {
        if self.stage == Stage::Done || self.stage == Stage::Release {
            return;
        }
        if self.volume {
            // From where it's got to, in decibels.
            self.at = if self.out > 1e-5 { -200.0 * self.out.log10() } else { SILENT };
        } else {
            self.at = self.out;
        }
        self.stage = Stage::Release;
        self.t = 0.0;
    }

    /// Steps `dt` seconds on; its output then.
    fn step(&mut self, dt: f32) -> f32 {
        self.t += dt;
        loop {
            let next = match self.stage {
                Stage::Delay if self.t >= self.delay => Stage::Attack,
                Stage::Attack if self.t >= self.attack => Stage::Hold,
                Stage::Hold if self.t >= self.hold => Stage::Decay,
                _ => break,
            };
            self.t -= match self.stage {
                Stage::Delay => self.delay,
                Stage::Attack => self.attack,
                _ => self.hold,
            };
            self.stage = next;
            if next == Stage::Decay {
                self.at = if self.volume { 0.0 } else { 1.0 };
            }
        }
        self.out = match self.stage {
            Stage::Delay => 0.0,
            Stage::Attack => (self.t / self.attack.max(1e-6)).min(1.0),
            Stage::Hold => 1.0,
            Stage::Decay => {
                let fall = self.decay * dt.min(self.t);
                if self.volume {
                    self.at += fall;
                    if self.at >= self.sustain {
                        self.at = self.sustain;
                        self.stage = Stage::Sustain;
                    }
                } else {
                    self.at -= fall;
                    if self.at <= self.sustain {
                        self.at = self.sustain;
                        self.stage = Stage::Sustain;
                    }
                }
                self.level()
            }
            Stage::Sustain => self.level(),
            Stage::Release => {
                if self.volume {
                    self.at += self.release * dt;
                    if self.at >= SILENT {
                        self.stage = Stage::Done;
                    }
                } else {
                    self.at -= self.release * dt;
                    if self.at <= 0.0 {
                        self.stage = Stage::Done;
                    }
                }
                self.level()
            }
            Stage::Done => 0.0,
        };
        if self.volume && self.stage == Stage::Sustain && self.sustain >= SILENT {
            self.stage = Stage::Done;
        }
        self.out
    }
}

/// What a block of a sampled note keeps to as it reads.
struct Run {
    /// The level's ramp and the pitch's step, a sample.
    step: f32,
    inc: f64,
    looping: bool,
    /// The loop's ends and length, and where the sample stops.
    start: f64,
    end: f64,
    length: f64,
    stop: f64,
    coef: Coef,
}

/// A triangle, 0 at its start and rising: SoundFont's and DLS's LFOs.
fn triangle(phase: f32) -> f32 {
    let p = phase + 0.25;
    1.0 - 4.0 * (p - p.floor() - 0.5).abs()
}

/// A sampled note.
#[derive(Clone, Copy, Debug)]
pub struct Sampled {
    r: Region,
    key: f32,
    vel: f32,
    /// The region's level and the velocity's, before the envelope.
    gain: f32,
    /// Where in the bank's samples it's reading.
    pos: f64,
    released: bool,
    vol: Env,
    modenv: Env,
    /// Seconds since it started.
    t: f32,
    filter: Svf,
    coef: Coef,
    /// The cutoff (cents) and resonance (dB) `coef` was worked out for.
    coef_for: (f32, f32),
    /// The pitch's cents as a ratio.
    ratio: Memo,
    /// The level at the end of the last block, ramped from in the next.
    level: f32,
    interpolation: Interpolation,
    /// It has gone round its loop: the points before the loop's start are
    /// its end's now.
    wrapped: bool,
    pub done: bool,
}

impl Sampled {
    pub fn new(r: &Region, key: u8, vel: u8, times: [f32; 3], interpolation: Interpolation) -> Sampled {
        let key = f32::from(r.fixed_key.unwrap_or(key));
        let v = f32::from(r.fixed_vel.unwrap_or(vel).max(1)) / 127.0;
        Sampled {
            r: *r,
            key,
            vel: v,
            // A bank can ask for anything: up to 24 dB of boost.
            gain: 10f32.powf(-r.attenuation.clamp(-240.0, 1440.0) / 200.0) * v.powf(r.vel_curve.clamp(0.0, 8.0)),
            pos: f64::from(r.start),
            released: false,
            vol: Env::new(&r.vol_env, true, key, v, times),
            modenv: Env::new(&r.mod_env, false, key, v, times),
            t: 0.0,
            filter: Svf::default(),
            coef: Coef::default(),
            coef_for: (f32::NAN, 0.0),
            ratio: Memo::default(),
            level: 0.0,
            interpolation,
            wrapped: false,
            done: false,
        }
    }

    pub fn release(&mut self) {
        self.released = true;
        self.vol.release();
        self.modenv.release();
    }

    /// The sample it plays and where: its region's start and pan.
    pub fn sample(&self) -> (u32, f32) {
        (self.r.start, self.r.pan)
    }

    /// How loud it is now, for choosing which voice to steal.
    pub fn loudness(&self) -> f32 {
        self.level
    }

    /// Its bank's powers for the channel's volume and expression, when they
    /// are not both the usual square.
    pub fn level_curves(&self) -> Option<(f32, f32)> {
        let (v, e) = (self.r.volume_curve, self.r.expression_curve);
        (v != 2.0 || e != 2.0).then_some((v, e))
    }

    pub fn pan(&self) -> f32 {
        self.r.pan
    }

    pub fn reverb(&self) -> f32 {
        self.r.reverb
    }

    pub fn chorus(&self) -> f32 {
        self.r.chorus
    }

    pub fn exclusive(&self) -> u16 {
        self.r.exclusive
    }

    /// Reads a block, each point and the fraction past it made a sample by
    /// `between` (told whether the loop has gone round).
    #[inline(always)]
    fn read<const FILTERED: bool>(&mut self, out: &mut [f32], run: &Run, level: &mut f32, wrapped: &mut bool, between: impl Fn(usize, f32, bool) -> f32) {
        let (mut pos, mut at, mut round) = (self.pos, *level, *wrapped);
        let mut filter = self.filter;
        for o in out.iter_mut() {
            at += run.step;
            let i = pos as usize;
            let f = (pos - i as f64) as f32;
            let mut s = between(i, f, round);
            if FILTERED {
                s = filter.tick(&run.coef, crate::patch::Filter::Low, s);
            }
            *o = s * at;
            pos += run.inc;
            if run.looping {
                if pos >= run.end {
                    pos = run.start + (pos - run.end) % run.length;
                    round = true;
                }
            } else if pos >= run.stop {
                self.done = true;
                break;
            }
        }
        self.pos = pos;
        self.filter = filter;
        (*level, *wrapped) = (at, round);
    }

    /// Renders `out.len()` samples (a block at most) into `out`, which is
    /// zeroed, at `rate`, reading `samples`.
    pub fn render(&mut self, out: &mut [f32], ctl: &Controls, samples: &[i16], rate: f32) {
        let n = out.len();
        let dt = n as f32 / rate;
        // A copy, so that the reading below may change the note.
        let r = &{ self.r };
        let lfo = |(delay, hz): (f32, f32), t: f32| {
            let d = seconds(delay);
            if t < d {
                0.0
            } else {
                triangle((t - d) * hz)
            }
        };
        let mod_lfo = lfo(r.mod_lfo, self.t);
        let vib_lfo = lfo(r.vib_lfo, self.t);
        let menv = self.modenv.step(dt);
        let env = self.vol.step(dt);
        if self.vol.stage == Stage::Done {
            self.done = true;
        }

        let cents = (self.key - r.root) * r.scale
            + r.tune
            + ctl.bend * 100.0
            + menv * r.mod_env_pitch
            + mod_lfo * (r.mod_lfo_pitch + ctl.modulation * r.wheel_mod_lfo)
            + vib_lfo * (r.vib_lfo_pitch + ctl.modulation * r.wheel_vib_lfo);
        // Ten octaves either way, which no bank needs, keep it finite.
        let inc = f64::from(r.rate.clamp(1.0, 1e6) / rate * self.ratio.get(cents.clamp(-12_000.0, 12_000.0) / 1200.0, |x| 2f32.powf(x)));

        let filtered = r.filtered || ctl.brightness < 0.0;
        if filtered {
            let cents = menv * r.mod_env_cutoff + mod_lfo * r.mod_lfo_cutoff + self.vel * r.vel_cutoff + self.key * r.key_cutoff + ctl.brightness * 1200.0;
            let wanted = ((r.cutoff + cents).clamp(1500.0, 13_500.0), r.q + ctl.resonance * 24.0);
            if wanted != self.coef_for {
                self.coef_for = wanted;
                self.coef = Coef::lowpass(crate::bank::hz(wanted.0), wanted.1, rate);
            }
        }

        let tremolo = if r.mod_lfo_volume != 0.0 { 10f32.powf((mod_lfo * r.mod_lfo_volume).clamp(-960.0, 240.0) / 200.0) } else { 1.0 };
        let target = if self.done { 0.0 } else { env * self.gain * tremolo };
        let step = (target - self.level) / n as f32;
        let mut level = self.level;

        let looping = r.looping == Looping::On || (r.looping == Looping::UntilRelease && !self.released);
        let (start, end) = (f64::from(r.loop_start), f64::from(r.loop_end));
        let length = end - start;
        let sample = |i: usize| f32::from(samples.get(i).copied().unwrap_or(0)) * (1.0 / 32_768.0);
        // A point `d` from point `i`, as the note reads it: round the loop
        // while it loops (both ways, once it has gone round), silence past
        // the end and before the start.
        let (first, last, ls, le) = (i64::from(r.start), i64::from(r.end), i64::from(r.loop_start), i64::from(r.loop_end));
        let mut wrapped = self.wrapped;
        let near = |i: usize, d: i64, wrapped: bool| {
            let mut j = i as i64 + d;
            if looping && le > ls {
                if j >= le {
                    j = ls + (j - le) % (le - ls);
                } else if wrapped && j < ls && i as i64 >= ls {
                    j = le - 1 - (ls - 1 - j) % (le - ls);
                }
            }
            if j < first || j >= last {
                0.0
            } else {
                sample(j as usize)
            }
        };
        // How far a point and the one after it are plainly the samples'.
        let plain = (r.end as usize).min(if looping { r.loop_end as usize } else { usize::MAX }).min(samples.len());
        let run = Run { step, inc, looping, start, end, length, stop: f64::from(r.end), coef: self.coef };
        let line = |i: usize, f: f32, _: bool| {
            let (a, b) = if i + 1 < plain {
                // Both within `samples`, as `plain` is.
                match samples.get(i..i + 2) {
                    Some(two) => (f32::from(two[0]) * (1.0 / 32_768.0), f32::from(two[1]) * (1.0 / 32_768.0)),
                    None => (0.0, 0.0),
                }
            } else {
                let b = if looping && i + 1 >= r.loop_end as usize {
                    sample(r.loop_start as usize)
                } else if i + 1 < r.end as usize {
                    sample(i + 1)
                } else {
                    0.0
                };
                (sample(i), b)
            };
            a + (b - a) * f
        };
        // The points from `back` before point `i` to `ahead` after it, as
        // they lie in `samples`: when the loop and the sample's ends are
        // all further off.
        let window = |i: usize, back: usize, ahead: usize, wrapped: bool| {
            let low = if looping && wrapped && i >= r.loop_start as usize { r.loop_start.max(r.start) } else { r.start } as usize;
            let high = (r.end as usize).min(if looping { r.loop_end as usize } else { usize::MAX });
            if i >= low + back && i + ahead < high {
                samples.get(i - back..=i + ahead)
            } else {
                None
            }
        };
        let cubic = |i: usize, f: f32, wrapped: bool| {
            let point = |s: i16| f32::from(s) * (1.0 / 32_768.0);
            let (p0, p1, p2, p3) = match window(i, 1, 2, wrapped) {
                Some(w) => (point(w[0]), point(w[1]), point(w[2]), point(w[3])),
                None => (near(i, -1, wrapped), sample(i), near(i, 1, wrapped), near(i, 2, wrapped)),
            };
            let c1 = 0.5 * (p2 - p0);
            let c2 = p0 - 2.5 * p1 + 2.0 * p2 - 0.5 * p3;
            let c3 = 0.5 * (p3 - p0) + 1.5 * (p1 - p2);
            ((c3 * f + c2) * f + c1) * f + p1
        };
        match (self.interpolation, filtered) {
            (Interpolation::Linear, false) => self.read::<false>(out, &run, &mut level, &mut wrapped, line),
            (Interpolation::Linear, true) => self.read::<true>(out, &run, &mut level, &mut wrapped, line),
            (Interpolation::Cubic, false) => self.read::<false>(out, &run, &mut level, &mut wrapped, cubic),
            (Interpolation::Cubic, true) => self.read::<true>(out, &run, &mut level, &mut wrapped, cubic),
            (Interpolation::Sinc, filtered) => {
                let table = sinc_table();
                let sinc = |i: usize, f: f32, wrapped: bool| {
                    let row = &table[(f * PHASES as f32) as usize];
                    let mut acc = 0.0;
                    match window(i, TAPS / 2 - 1, TAPS / 2, wrapped) {
                        Some(points) => {
                            for (w, &s) in row.iter().zip(points) {
                                acc += w * (f32::from(s) * (1.0 / 32_768.0));
                            }
                        }
                        None => {
                            for (k, w) in row.iter().enumerate() {
                                acc += w * near(i, k as i64 - (TAPS / 2 - 1) as i64, wrapped);
                            }
                        }
                    }
                    acc
                };
                if filtered {
                    self.read::<true>(out, &run, &mut level, &mut wrapped, sinc);
                } else {
                    self.read::<false>(out, &run, &mut level, &mut wrapped, sinc);
                }
            }
        }
        self.level = level;
        self.wrapped = wrapped;
        self.t += dt;
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_triangle_starts_at_zero_and_rises() {
        assert!(triangle(0.0).abs() < 1e-6);
        assert!((triangle(0.25) - 1.0).abs() < 1e-6);
        assert!(triangle(0.5).abs() < 1e-6);
        assert!((triangle(0.75) + 1.0).abs() < 1e-6);
        assert!(triangle(0.1) > 0.0);
    }

    fn env(attack: f32, decay: f32, sustain: f32, release: f32) -> Envelope {
        let s = |x: f32| 1200.0 * x.log2();
        Envelope { delay: f32::NEG_INFINITY, attack: s(attack), hold: f32::NEG_INFINITY, decay: s(decay), sustain, release: s(release), key_hold: 0.0, key_decay: 0.0, key_center: 60.0, vel_attack: 0.0, range: 1000.0 }
    }

    #[test]
    fn the_volume_envelope_falls_in_decibels_to_its_sustain_then_releases() {
        // 10 ms attack, a second to fall 100 dB, sustain at -20 dB.
        let mut e = Env::new(&env(0.01, 1.0, 200.0, 0.5), true, 60.0, 1.0, [0.0; 3]);
        let mut t = 0.0;
        while t < 0.01 {
            e.step(0.001);
            t += 0.001;
        }
        assert!(e.out > 0.9, "{}", e.out);
        // 0.1 s into the decay: 10 dB down.
        for _ in 0..100 {
            e.step(0.001);
        }
        assert!((e.out - 10f32.powf(-0.5)).abs() < 0.02, "{}", e.out);
        for _ in 0..400 {
            e.step(0.001);
        }
        assert_eq!(e.stage, Stage::Sustain);
        assert!((e.out - 0.1).abs() < 1e-3);
        e.release();
        // From -20 dB, 76 dB to go at 200 dB a second.
        for _ in 0..390 {
            e.step(0.001);
        }
        assert_eq!(e.stage, Stage::Done);
    }
}
