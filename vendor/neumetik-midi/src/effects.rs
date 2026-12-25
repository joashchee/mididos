// Copyright 2026 ansiapps. Neumetik MIDI, MIT licensed: see LICENSE.

//! The send effects every voice shares: a chorus and a reverb, each one
//! of GS's eight types or XG's own (its stages, rooms, celestes, flangers
//! and symphonic), and XG's variation: as a send, or inserted on one part.

use std::f32::consts::FRAC_PI_2;

use crate::xg_tables::{DELAY_MS, EQ_HZ, KARAOKE_MS, LFO_HZ, MOD_DELAY_MS, REVERB_SECS, ROOM_M};

/// One effect block's XG parameters (1 to 16, as Yamaha numbers them), as a song sent them: none is the type's own sound here.
/// A type change drops them, as XG resets a block's parameters to its type's.
pub(crate) type Params = [Option<u16>; 16];
pub(crate) const NO_PARAMS: Params = [None; 16];

/// Parameter `n` (1 to 16; 0 is none).
fn p(params: &Params, n: usize) -> Option<u16> {
    n.checked_sub(1).and_then(|i| params.get(i).copied().flatten())
}

/// A value from one of XG's tables, the last for anything past it.
fn table(t: &[f32], v: u16) -> f32 {
    t[usize::from(v).min(t.len() - 1)]
}

/// XG's -63 to +63 (1 to 127, 64 the middle) as -1 to 1.
fn signed(v: u16) -> f32 {
    (f32::from(v.clamp(1, 127)) - 64.0) / 63.0
}

/// A level as XG's 1 to 127 balance gives it (dry/wet, pan, ER/reverb): 64 is both whole, 1 all the first, 127 all the second.
pub(crate) fn balance(v: u16) -> (f32, f32) {
    let v = f32::from(v.clamp(1, 127));
    (((127.0 - v) / 63.0).min(1.0), ((v - 1.0) / 63.0).min(1.0))
}

/// XG's EQ gain, 52 to 76 (64 flat), in decibels.
fn eq_db(v: u16) -> f32 {
    f32::from(v.clamp(52, 76)) - 64.0
}

/// A biquad (Robert Bristow-Johnson's cookbook), its state a side.
#[derive(Clone, Copy, Default)]
struct Biquad {
    b: [f32; 3],
    a: [f32; 2],
    z: [[f32; 2]; 2],
}

impl Biquad {
    /// A low or high shelf, or (`q` given) a peak, at `hz`, `db` up or down.
    fn set(&mut self, kind: u8, hz: f32, db: f32, q: f32, rate: f32) {
        let a = 10f32.powf(db / 40.0);
        let w = std::f32::consts::TAU * hz.min(rate * 0.45) / rate;
        let (sin, cos) = w.sin_cos();
        let (b, a0, a1, a2) = match kind {
            // peak
            0 => {
                let alpha = sin / (2.0 * q);
                ([1.0 + alpha * a, -2.0 * cos, 1.0 - alpha * a], 1.0 + alpha / a, -2.0 * cos, 1.0 - alpha / a)
            }
            // low shelf
            1 => {
                let k = 2.0 * a.sqrt() * sin / 2.0 * std::f32::consts::SQRT_2;
                (
                    [a * ((a + 1.0) - (a - 1.0) * cos + k), 2.0 * a * ((a - 1.0) - (a + 1.0) * cos), a * ((a + 1.0) - (a - 1.0) * cos - k)],
                    (a + 1.0) + (a - 1.0) * cos + k,
                    -2.0 * ((a - 1.0) + (a + 1.0) * cos),
                    (a + 1.0) + (a - 1.0) * cos - k,
                )
            }
            // high shelf
            _ => {
                let k = 2.0 * a.sqrt() * sin / 2.0 * std::f32::consts::SQRT_2;
                (
                    [a * ((a + 1.0) + (a - 1.0) * cos + k), -2.0 * a * ((a - 1.0) + (a + 1.0) * cos), a * ((a + 1.0) + (a - 1.0) * cos - k)],
                    (a + 1.0) - (a - 1.0) * cos + k,
                    2.0 * ((a - 1.0) - (a + 1.0) * cos),
                    (a + 1.0) - (a - 1.0) * cos - k,
                )
            }
        };
        self.b = [b[0] / a0, b[1] / a0, b[2] / a0];
        self.a = [a1 / a0, a2 / a0];
    }

    fn run(&mut self, side: usize, x: f32) -> f32 {
        let z = &mut self.z[side];
        let y = self.b[0] * x + z[0];
        z[0] = self.b[1] * x - self.a[0] * y + z[1];
        z[1] = self.b[2] * x - self.a[1] * y;
        y
    }
}

/// XG's EQs (a low shelf, a peak, a high shelf), run only when a song set one off flat.
#[derive(Clone, Copy, Default)]
struct Eq {
    low: Biquad,
    mid: Biquad,
    high: Biquad,
}

impl Eq {
    /// The EQ a block's parameters ask for (their numbers: low frequency and gain, high frequency and gain, and the optional mid's
    /// frequency, gain and width), if any gain is set off flat; applied in place.
    fn run(&mut self, params: &Params, at: [usize; 4], mid: Option<[usize; 3]>, rate: f32, left: &mut [f32], right: &mut [f32]) {
        let gain = |n: usize| p(params, n).map_or(0.0, eq_db);
        let (low, high) = (gain(at[1]), gain(at[3]));
        let mid = mid.map(|m| (p(params, m[0]).map_or(1000.0, |v| table(&EQ_HZ, v)), gain(m[1]), p(params, m[2]).map_or(1.0, |v| f32::from(v.clamp(10, 120)) / 10.0)));
        if low == 0.0 && high == 0.0 && mid.is_none_or(|m| m.1 == 0.0) {
            return;
        }
        self.low.set(1, p(params, at[0]).map_or(125.0, |v| table(&EQ_HZ, v)), low, 0.0, rate);
        self.high.set(2, p(params, at[2]).map_or(4000.0, |v| table(&EQ_HZ, v)), high, 0.0, rate);
        if let Some((hz, db, q)) = mid {
            self.mid.set(0, hz, db, q, rate);
        }
        for (side, buf) in [left, right].into_iter().enumerate() {
            for x in buf.iter_mut() {
                let mut y = self.high.run(side, self.low.run(side, *x));
                if mid.is_some() {
                    y = self.mid.run(side, y);
                }
                *x = y;
            }
        }
    }
}

/// The chorus's types, Roland GS's eight in its order (its chorus macro,
/// 0 to 7). 2, Chorus 3, is GS's default and Neumetik's.
pub const CHORUS_TYPES: [&str; 8] = ["Chorus 1", "Chorus 2", "Chorus 3", "Chorus 4", "Feedback chorus", "Flanger", "Short delay", "Short delay (feedback)"];

/// The reverb's types, Roland GS's eight in its order (its reverb macro,
/// 0 to 7). 4, Hall 2, is GS's default and Neumetik's.
pub const REVERB_TYPES: [&str; 8] = ["Room 1", "Room 2", "Room 3", "Hall 1", "Hall 2", "Plate", "Delay", "Panning delay"];

/// XG's chorus types past GS's eight, as the chorus takes them (after
/// [`CHORUS_TYPES`]): Celeste 1 to 4, Flanger 1 to 3, Symphonic, then none.
pub(crate) const XG_CELESTE: u8 = 8;
pub(crate) const XG_FLANGER: u8 = 12;
pub(crate) const XG_SYMPHONIC: u8 = 15;
pub(crate) const CHORUS_OFF: u8 = 16;

/// XG's reverb types past GS's eight, as the reverb takes them (after
/// [`REVERB_TYPES`]): Stage 1 and 2, White Room, Tunnel, Basement, then none.
pub(crate) const XG_STAGE: u8 = 8;
pub(crate) const XG_WHITE_ROOM: u8 = 10;
pub(crate) const XG_TUNNEL: u8 = 11;
pub(crate) const XG_BASEMENT: u8 = 12;
pub(crate) const REVERB_OFF: u8 = 13;

pub(crate) const DEFAULT_CHORUS: u8 = 2;
pub(crate) const DEFAULT_REVERB: u8 = 4;
/// GS's default reverb and chorus levels: 64 of 127, the level each
/// sounded at before it could be changed.
pub(crate) const DEFAULT_LEVEL: f32 = 64.0 / 127.0;

/// A chorus type: its delay (the right side a millisecond longer) and how
/// far it moves, in seconds, the rate it moves at, in hertz, and how much
/// comes back into the line.
#[derive(Clone, Copy)]
struct ChorusShape {
    delay: f32,
    delay_right: f32,
    depth: f32,
    rate: f32,
    feedback: f32,
    /// How far the right side's wobble runs ahead of the left's, in radians.
    spread: f32,
}

const Q: f32 = FRAC_PI_2;
const THIRD: f32 = std::f32::consts::TAU / 3.0;

/// GS's eight, then XG's own (by ear and by their kind, not measured from
/// a Yamaha: the celestes three-phase and a little detuned, the flangers
/// short with feedback, the symphonic deep, slow and wide).
const CHORUS_SHAPES: [ChorusShape; 16] = [
    ChorusShape { delay: 0.007, delay_right: 0.008, depth: 0.0015, rate: 0.4, feedback: 0.0, spread: Q },
    ChorusShape { delay: 0.007, delay_right: 0.008, depth: 0.002, rate: 0.5, feedback: 0.15, spread: Q },
    ChorusShape { delay: 0.007, delay_right: 0.008, depth: 0.0025, rate: 0.6, feedback: 0.0, spread: Q },
    ChorusShape { delay: 0.009, delay_right: 0.01, depth: 0.003, rate: 0.35, feedback: 0.0, spread: Q },
    ChorusShape { delay: 0.007, delay_right: 0.008, depth: 0.0025, rate: 0.5, feedback: 0.45, spread: Q },
    ChorusShape { delay: 0.0015, delay_right: 0.0025, depth: 0.0012, rate: 0.25, feedback: 0.65, spread: Q },
    ChorusShape { delay: 0.02, delay_right: 0.021, depth: 0.0, rate: 0.0, feedback: 0.0, spread: Q },
    ChorusShape { delay: 0.02, delay_right: 0.021, depth: 0.0, rate: 0.0, feedback: 0.55, spread: Q },
    ChorusShape { delay: 0.010, delay_right: 0.011, depth: 0.0012, rate: 0.3, feedback: 0.0, spread: THIRD },
    ChorusShape { delay: 0.010, delay_right: 0.012, depth: 0.0018, rate: 0.45, feedback: 0.1, spread: THIRD },
    ChorusShape { delay: 0.012, delay_right: 0.013, depth: 0.0022, rate: 0.6, feedback: 0.0, spread: THIRD },
    ChorusShape { delay: 0.015, delay_right: 0.016, depth: 0.0015, rate: 0.25, feedback: 0.2, spread: THIRD },
    ChorusShape { delay: 0.002, delay_right: 0.0025, depth: 0.0015, rate: 0.2, feedback: 0.6, spread: Q },
    ChorusShape { delay: 0.003, delay_right: 0.0035, depth: 0.002, rate: 0.12, feedback: 0.7, spread: Q },
    ChorusShape { delay: 0.0012, delay_right: 0.0016, depth: 0.0009, rate: 0.5, feedback: 0.5, spread: Q },
    ChorusShape { delay: 0.012, delay_right: 0.015, depth: 0.004, rate: 0.25, feedback: 0.0, spread: std::f32::consts::PI },
];

/// A chorus shape with XG's parameters, where a song set them: the LFO's
/// rate (Table 1), its depth (0 to 127 as up to 5 ms of swing, 3 for the
/// flangers: Neumetik's scale, not measured), the feedback (-63 to +63 as
/// -0.95 to 0.95), the delay offset (Table 2; the right side a millisecond
/// on, as the shapes have it) and the LFO phase difference (-180 to 180
/// degrees, 3 a step).
fn shape_params(shape: &mut ChorusShape, kind: u8, params: &Params) {
    let flanger = (XG_FLANGER..XG_SYMPHONIC).contains(&kind) || kind == 5;
    let symphonic = kind == XG_SYMPHONIC;
    if let Some(v) = p(params, 1) {
        shape.rate = table(&LFO_HZ, v);
    }
    if let Some(v) = p(params, 2) {
        shape.depth = f32::from(v.min(127)) / 127.0 * if flanger { 0.003 } else { 0.005 };
    }
    if let (false, Some(v)) = (symphonic, p(params, 3)) {
        shape.feedback = signed(v) * 0.95;
    }
    if let Some(v) = p(params, if symphonic { 3 } else { 4 }) {
        let gap = shape.delay_right - shape.delay;
        shape.delay = table(&MOD_DELAY_MS, v) * 0.001 + shape.depth;
        shape.delay_right = shape.delay + gap;
    }
    if let Some(v) = p(params, 14) {
        shape.spread = (f32::from(v.clamp(4, 124)) - 64.0) * 3.0 * std::f32::consts::PI / 180.0;
    }
}

/// A stereo chorus: one delay line, read at two slowly moving places.
pub(crate) struct Chorus {
    line: Vec<f32>,
    /// A longer line, for XG's delay offsets (to 50 ms): used only while a song has set parameters, so the usual line (and its
    /// rounding) stays as it always was.
    long: Vec<f32>,
    at: usize,
    phase: f32,
    rate: f32,
    eq: Eq,
}

impl Chorus {
    pub(crate) fn new(rate: f32) -> Chorus {
        Chorus { line: vec![0.0; ((rate * 0.03) as usize).next_power_of_two()], long: vec![0.0; ((rate * 0.06) as usize).next_power_of_two()], at: 0, phase: 0.0, rate, eq: Eq::default() }
    }

    pub(crate) fn memory_bytes(&self) -> usize {
        (self.line.capacity() + self.long.capacity()) * 4
    }

    /// Its tail dropped: silent at once.
    pub(crate) fn clear(&mut self) {
        self.line.fill(0.0);
        self.long.fill(0.0);
    }

    /// `kind` one of [`CHORUS_TYPES`] or XG's after them ([`CHORUS_OFF`]
    /// none; others as the default), `level` its return, 0 to 1
    /// ([`DEFAULT_LEVEL`] as it always was); `params` XG's (1 LFO
    /// frequency, 2 depth, 3 feedback, 4 delay offset, 6 to 9 the EQ, 14 the
    /// LFO phase difference; for Symphonic 3 is the delay offset) and `pan`
    /// its output's balance.
    pub(crate) fn process(&mut self, kind: u8, level: f32, params: &Params, pan: (f32, f32), input: &[f32], left: &mut [f32], right: &mut [f32]) {
        if kind != CHORUS_OFF && (params.iter().any(Option::is_some) || pan != (1.0, 1.0)) {
            // Into its own buffer first, for the EQ and the pan.
            let n = input.len().min(crate::voice::BLOCK);
            let (mut l, mut r) = ([0f32; crate::voice::BLOCK], [0f32; crate::voice::BLOCK]);
            self.run(kind, level, params, &input[..n], &mut l[..n], &mut r[..n]);
            let rate = self.rate;
            self.eq.run(params, [6, 7, 8, 9], None, rate, &mut l[..n], &mut r[..n]);
            for i in 0..n {
                left[i] += l[i] * pan.0;
                right[i] += r[i] * pan.1;
            }
            return;
        }
        self.run(kind, level, params, input, left, right);
    }

    fn run(&mut self, kind: u8, level: f32, params: &Params, input: &[f32], left: &mut [f32], right: &mut [f32]) {
        let set = params.iter().any(Option::is_some);
        let line = if set { &mut self.long } else { &mut self.line };
        if kind == CHORUS_OFF {
            // Nothing sent: the line runs on empty, so its echo fades.
            let mask = line.len() - 1;
            for _ in 0..input.len() {
                line[self.at & mask] = 0.0;
                self.at = (self.at + 1) & mask;
            }
            return;
        }
        let mut shape = CHORUS_SHAPES[usize::from(if kind < 16 { kind } else { DEFAULT_CHORUS })];
        shape_params(&mut shape, kind, params);
        let shape = &shape;
        let mask = line.len() - 1;
        let at0 = self.at & mask;
        self.at = at0;
        let read = |line: &[f32], at: usize, delay: f32| {
            let delay = delay.min(mask as f32 - 1.0);
            let pos = at as f32 - delay;
            let i = pos.floor();
            let f = pos - i;
            let i = i as isize as usize;
            line[i & mask] * (1.0 - f) + line[i.wrapping_add(1) & mask] * f
        };
        let step = shape.rate / self.rate;
        let wet = 0.8 * (level / DEFAULT_LEVEL);
        for i in 0..input.len() {
            let wobble = (self.phase * std::f32::consts::TAU).sin();
            let wobble2 = (self.phase * std::f32::consts::TAU + shape.spread).sin();
            // Read before the write, for the feedback: every type's shortest
            // delay is over a frame, so it reads what was written before.
            let (l, r) = (read(line, self.at, (shape.delay + shape.depth * wobble) * self.rate), read(line, self.at, (shape.delay_right + shape.depth * wobble2) * self.rate));
            line[self.at & mask] = if shape.feedback == 0.0 { input[i] } else { input[i] + (l + r) * 0.5 * shape.feedback };
            left[i] += l * wet;
            right[i] += r * wet;
            self.phase = (self.phase + step).fract();
            self.at = (self.at + 1) & mask;
        }
    }
}

/// A reverb type made of the combs: how much of each comb's line it uses
/// (a smaller room), its feedback (how long it rings) and its damping (how
/// dark the tail grows).
struct RoomShape {
    size: f32,
    feedback: f32,
    damp: f32,
}

/// GS's six rooms, then XG's (by their kind, not measured): Stage 1 and 2,
/// White Room (small and bright), Tunnel (long), Basement (dark).
const ROOM_SHAPES: [RoomShape; 11] = [
    RoomShape { size: 0.55, feedback: 0.70, damp: 0.45 },
    RoomShape { size: 0.65, feedback: 0.74, damp: 0.30 },
    RoomShape { size: 0.75, feedback: 0.78, damp: 0.40 },
    RoomShape { size: 1.0, feedback: 0.86, damp: 0.35 },
    RoomShape { size: 1.0, feedback: 0.84, damp: 0.25 },
    RoomShape { size: 0.8, feedback: 0.80, damp: 0.08 },
    RoomShape { size: 0.9, feedback: 0.80, damp: 0.30 },
    RoomShape { size: 0.95, feedback: 0.82, damp: 0.22 },
    RoomShape { size: 0.6, feedback: 0.72, damp: 0.12 },
    RoomShape { size: 1.0, feedback: 0.89, damp: 0.18 },
    RoomShape { size: 0.7, feedback: 0.76, damp: 0.6 },
];

/// The most frames a comb is run over before the next one.
const STRETCH: usize = 64;

/// Freeverb, slimmed: four damped combs and two allpasses a side; and for
/// GS's Delay and Panning Delay types, a stereo delay line.
pub(crate) struct Reverb {
    combs: [[Comb; 4]; 2],
    allpasses: [[Allpass; 2]; 2],
    delay: [Vec<f32>; 2],
    delay_at: usize,
    rate: f32,
    /// The type last played, to drop the other path's tail on a change.
    kind: u8,
    /// XG's HPF (its last input and output) and initial delay, when a song set them.
    high_pass: [f32; 2],
}

struct Comb {
    line: Vec<f32>,
    at: usize,
    store: f32,
}

struct Allpass {
    line: Vec<f32>,
    at: usize,
}

impl Reverb {
    pub(crate) fn new(rate: f32) -> Reverb {
        let scale = rate / 44_100.0;
        let len = |n: usize, side: usize| (((n + side * 23) as f32 * scale) as usize).max(1);
        let combs = |side| [1116, 1277, 1356, 1491].map(|n| Comb { line: vec![0.0; len(n, side)], at: 0, store: 0.0 });
        let allpasses = |side| [556, 341].map(|n| Allpass { line: vec![0.0; len(n, side)], at: 0 });
        let delay = ((rate * 0.5) as usize).next_power_of_two();
        Reverb { combs: [combs(0), combs(1)], allpasses: [allpasses(0), allpasses(1)], delay: [vec![0.0; delay], vec![0.0; delay]], delay_at: 0, rate, kind: DEFAULT_REVERB, high_pass: [0.0; 2] }
    }

    /// Its tail dropped: silent at once.
    pub(crate) fn clear(&mut self) {
        self.clear_room();
        self.delay.iter_mut().for_each(|d| d.fill(0.0));
    }

    fn clear_room(&mut self) {
        self.high_pass = [0.0; 2];
        for c in self.combs.iter_mut().flatten() {
            c.line.fill(0.0);
            c.store = 0.0;
        }
        for a in self.allpasses.iter_mut().flatten() {
            a.line.fill(0.0);
        }
    }

    pub(crate) fn memory_bytes(&self) -> usize {
        let combs: usize = self.combs.iter().flatten().map(|c| c.line.capacity()).sum();
        let allpasses: usize = self.allpasses.iter().flatten().map(|a| a.line.capacity()).sum();
        (combs + allpasses + self.delay[0].capacity() + self.delay[1].capacity()) * 4
    }

    /// `kind` one of [`REVERB_TYPES`] or XG's after them ([`REVERB_OFF`]
    /// none; others as the default), `level` its return, 0 to 1
    /// ([`DEFAULT_LEVEL`] as it always was); `params` XG's, where a song set
    /// them (1 reverb time, 2 diffusion, 3 initial delay, 4 HPF, 5 LPF, for
    /// the rooms), and `pan` its output's balance.
    pub(crate) fn process(&mut self, kind: u8, level: f32, params: &Params, pan: (f32, f32), input: &[f32], left: &mut [f32], right: &mut [f32]) {
        let kind = if kind <= REVERB_OFF { kind } else { DEFAULT_REVERB };
        if kind == REVERB_OFF {
            if self.kind != REVERB_OFF {
                self.clear();
            }
            self.kind = kind;
            return;
        }
        let delay = |k: u8| k == 6 || k == 7;
        if self.kind == REVERB_OFF {
            self.kind = kind;
        }
        if delay(kind) != delay(self.kind) {
            if delay(kind) {
                self.clear_room();
            } else {
                self.delay.iter_mut().for_each(|d| d.fill(0.0));
            }
        }
        self.kind = kind;
        let gain = level / DEFAULT_LEVEL;
        if delay(kind) {
            self.process_delay(kind == 7, gain, pan, input, left, right);
            return;
        }
        let shape = &ROOM_SHAPES[usize::from(if kind < 6 { kind } else { kind - 2 })];
        let (mut feedback, mut damp) = (shape.feedback, shape.damp);
        // XG's reverb time: the combs' feedback for that long a fall of 60 dB over their mean length (Freeverb's 1,310 frames at
        // 44.1 kHz, as much of it as the room uses); its LPF the damping's corner; its diffusion the allpasses'.
        if let Some(v) = p(params, 1) {
            let mean = 1310.0 / 44_100.0 * shape.size;
            feedback = 10f32.powf(-3.0 * mean / table(&REVERB_SECS, v)).min(0.98);
        }
        if let Some(v) = p(params, 5) {
            damp = (-std::f32::consts::TAU * table(&EQ_HZ, v) / self.rate).exp().min(0.95);
        }
        let diffusion = p(params, 2).map_or(0.5, |v| 0.1 + 0.06 * f32::from(v.min(10)));
        let high_pass = p(params, 4).map(|v| (-std::f32::consts::TAU * table(&EQ_HZ, v) / self.rate).exp());
        let pre_delay = p(params, 3).map(|v| ((table(&DELAY_MS, v) * 0.001 * self.rate) as usize).min(self.delay[0].len() - 1));
        let (gain_l, gain_r) = (gain * pan.0, gain * pan.1);
        // A comb and an allpass at a time over a stretch of the input, with
        // no division a sample.
        let n = input.len().min(left.len()).min(right.len());
        let mut done = 0;
        while done < n {
            let mut x = [0f32; STRETCH];
            let k = (n - done).min(STRETCH);
            for (x, i) in x[..k].iter_mut().zip(&input[done..]) {
                *x = i * 0.06;
            }
            if let Some(d) = pre_delay {
                let mask = self.delay[0].len() - 1;
                for x in x[..k].iter_mut() {
                    self.delay[0][self.delay_at] = *x;
                    *x = self.delay[0][self.delay_at.wrapping_sub(d) & mask];
                    self.delay_at = (self.delay_at + 1) & mask;
                }
            }
            if let Some(a) = high_pass {
                let [last_in, last_out] = &mut self.high_pass;
                for x in x[..k].iter_mut() {
                    let y = a * (*last_out + *x - *last_in);
                    *last_in = *x;
                    *last_out = y;
                    *x = y;
                }
            }
            for (side, to) in [&mut *left, &mut *right].into_iter().enumerate() {
                let gain = if side == 0 { gain_l } else { gain_r };
                let mut out = [0f32; STRETCH];
                for c in &mut self.combs[side] {
                    let used = ((c.line.len() as f32 * shape.size) as usize).max(1);
                    let line = &mut c.line[..used];
                    let (mut at, mut store) = (if c.at >= used { 0 } else { c.at }, c.store);
                    for (out, &x) in out[..k].iter_mut().zip(&x) {
                        let y = line[at];
                        store = y * (1.0 - damp) + store * damp;
                        line[at] = x + store * feedback;
                        at += 1;
                        if at == used {
                            at = 0;
                        }
                        *out += y;
                    }
                    (c.at, c.store) = (at, store);
                }
                for a in &mut self.allpasses[side] {
                    let mut at = a.at;
                    for out in out[..k].iter_mut() {
                        let y = a.line[at];
                        a.line[at] = *out + y * diffusion;
                        at += 1;
                        if at == a.line.len() {
                            at = 0;
                        }
                        *out = y - *out;
                    }
                    a.at = at;
                }
                for (to, out) in to[done..done + k].iter_mut().zip(&out) {
                    *to += out * gain;
                }
            }
            done += k;
        }
    }

    /// Delay: each side its own time, fed back on itself. Panning delay:
    /// one time, the echoes crossing from side to side.
    fn process_delay(&mut self, panning: bool, gain: f32, pan: (f32, f32), input: &[f32], left: &mut [f32], right: &mut [f32]) {
        let mask = self.delay[0].len() - 1;
        let (tl, tr) = if panning { (0.25, 0.25) } else { (0.20, 0.30) };
        let (dl, dr) = ((tl * self.rate) as usize, (tr * self.rate) as usize);
        let wet = 0.35 * gain;
        for i in 0..input.len() {
            let at = self.delay_at;
            let l = self.delay[0][at.wrapping_sub(dl) & mask];
            let r = self.delay[1][at.wrapping_sub(dr) & mask];
            let x = input[i];
            if panning {
                self.delay[0][at] = x + r * 0.5;
                self.delay[1][at] = l * 0.5;
            } else {
                self.delay[0][at] = x + l * 0.4;
                self.delay[1][at] = x + r * 0.4;
            }
            left[i] += l * wet * pan.0;
            right[i] += r * wet * pan.1;
            self.delay_at = (at + 1) & mask;
        }
    }
}

/// XG's variation effect: its type (MSB, LSB) as XG numbers it.
///
/// As a send (XG's "system" connection) it adds its sound to the mix; as
/// an insertion it stands in one part's way. The types are XG's (the
/// studio4all.de transcription of Yamaha's tables, read 2026-12-08); how
/// each sounds is Neumetik's, by its kind, not measured from a Yamaha. Their
/// parameters (02 01 42 to 55, 70 to 75) are taken where a song sets them,
/// with XG's value tables (`xg_tables.rs`); one not set plays as the type
/// always has here (Yamaha's per-type defaults are not known), and those
/// with no counterpart in Neumetik's sound of the type are not read (the
/// reflections' type, diffusion and density, the amp's type, the edge,
/// the tremolo's pitch, the auto pan's front and back and direction, the
/// cross delay's input).
pub(crate) struct Variation {
    left: Vec<f32>,
    right: Vec<f32>,
    at: usize,
    rate: f32,
    /// The halls, rooms, stages and plate.
    room: Reverb,
    /// The choruses, celestes, flangers and symphonic.
    chorus: Chorus,
    /// The type last played, to drop another type's tail on a change.
    kind: (u8, u8),
    /// The LFO's place, 0 to 1.
    lfo: f32,
    /// A phaser's allpasses, a side each, and what it feeds back.
    phaser: [[f32; 8]; 2],
    phaser_back: [f32; 2],
    /// A one-pole low-pass a side (the drives' tone, the karaoke echo's).
    tone: [f32; 2],
    /// The auto wah's filter a side: its low and band outputs.
    wah: [[f32; 2]; 2],
    /// XG's EQ, for the types that have one, when a song sets it.
    eq: Eq,
    /// A one-pole low-pass a side in the delays' feedback (their high damp).
    damp: [f32; 2],
}

/// XG's delays (MSB 5 to 8): what [`Variation`] has always played.
fn is_delay(msb: u8) -> bool {
    (5..=8).contains(&msb)
}

/// Whether a type works on the sound in its way, standing in for it when
/// inserted (a tremolo, a drive, an EQ), rather than adding to it (an
/// echo, a reverb, a chorus).
pub(crate) fn in_line(msb: u8) -> bool {
    msb == 0x40 || (0x45..=0x4e).contains(&msb)
}

/// Early reflections and gated reverbs as taps: (milliseconds, level,
/// side: 0 left, 1 right).
const ER1: [(f32, f32, usize); 10] = [(7.0, 0.5, 0), (11.0, 0.45, 1), (17.0, 0.4, 0), (23.0, 0.36, 1), (29.0, 0.32, 1), (37.0, 0.28, 0), (43.0, 0.24, 1), (53.0, 0.2, 0), (61.0, 0.17, 1), (71.0, 0.14, 0)];
const ER2: [(f32, f32, usize); 8] = [(13.0, 0.5, 1), (21.0, 0.44, 0), (31.0, 0.38, 1), (47.0, 0.32, 0), (59.0, 0.26, 1), (73.0, 0.21, 0), (89.0, 0.16, 1), (101.0, 0.12, 0)];
const GATE_TAPS: usize = 20;

impl Variation {
    pub(crate) fn new(rate: f32) -> Variation {
        let len = (rate as usize).next_power_of_two();
        Variation {
            left: vec![0.0; len],
            right: vec![0.0; len],
            at: 0,
            rate,
            room: Reverb::new(rate),
            chorus: Chorus::new(rate),
            kind: (5, 0),
            lfo: 0.0,
            phaser: [[0.0; 8]; 2],
            phaser_back: [0.0; 2],
            tone: [0.0; 2],
            wah: [[0.0; 2]; 2],
            eq: Eq::default(),
            damp: [0.0; 2],
        }
    }

    /// Its tail dropped: silent at once.
    pub(crate) fn clear(&mut self) {
        self.left.fill(0.0);
        self.right.fill(0.0);
        self.room.clear();
        self.chorus.clear();
        self.phaser = [[0.0; 8]; 2];
        self.phaser_back = [0.0; 2];
        self.tone = [0.0; 2];
        self.wah = [[0.0; 2]; 2];
        self.eq = Eq::default();
        self.damp = [0.0; 2];
    }

    pub(crate) fn memory_bytes(&self) -> usize {
        (self.left.capacity() + self.right.capacity()) * 4 + self.room.memory_bytes() + self.chorus.memory_bytes()
    }

    /// The effect's own sound for `left_in` and `right_in` (the same slice
    /// twice for the send, which is mono), into `left` and `right` (silent
    /// as they come: an EQ works on them in place); `msb` and `lsb` its XG
    /// type and `params` the parameters a song set. For an [`in_line`] type
    /// it is the whole sound changed; for the rest only what the effect adds.
    pub(crate) fn process(&mut self, msb: u8, lsb: u8, params: &Params, left_in: &[f32], right_in: &[f32], left: &mut [f32], right: &mut [f32]) {
        if (msb, lsb) != self.kind {
            // A delay going on to another delay rings on, as it always did.
            if !(is_delay(msb) && is_delay(self.kind.0)) {
                self.clear();
            }
            self.kind = (msb, lsb);
        }
        let n = left_in.len().min(right_in.len()).min(left.len()).min(right.len());
        match msb {
            5..=8 => self.delays(msb, params, &left_in[..n], &right_in[..n], &mut left[..n], &mut right[..n]),
            // Hall, Room, Stage and Plate, and the later rooms: the reverb's.
            0x01..=0x04 | 0x10 | 0x11 | 0x13 => {
                let kind = match (msb, lsb) {
                    (0x01, 0) => 3,
                    (0x01, _) => 4,
                    (0x02, l) => l.min(2),
                    (0x03, l) => XG_STAGE + l.min(1),
                    (0x04, _) => 5,
                    (0x10, _) => XG_WHITE_ROOM,
                    (0x11, _) => XG_TUNNEL,
                    _ => XG_BASEMENT,
                };
                let mono = mono(&left_in[..n], &right_in[..n]);
                self.room.process(kind, DEFAULT_LEVEL, params, (1.0, 1.0), &mono[..n], &mut left[..n], &mut right[..n]);
            }
            0x09 => {
                let mut taps: Vec<(f32, f32, usize)> = (if lsb == 0 { &ER1[..] } else { &ER2[..] }).to_vec();
                room_taps(&mut taps, params, 2, 4);
                self.taps(&taps, &left_in[..n], &right_in[..n], &mut left[..n], &mut right[..n]);
            }
            0x0a | 0x0b => {
                // A gate: taps every 7.5 ms to 150 ms, level (or for the
                // reverse gate rising), then nothing.
                let mut taps = [(0.0, 0.0, 0); GATE_TAPS];
                for (i, t) in taps.iter_mut().enumerate() {
                    let up = (i + 1) as f32 / GATE_TAPS as f32;
                    *t = (7.5 * (i + 1) as f32, if msb == 0x0a { 0.22 } else { 0.3 * up }, i & 1);
                }
                room_taps(&mut taps, params, 2, 4);
                self.taps(&taps, &left_in[..n], &right_in[..n], &mut left[..n], &mut right[..n]);
            }
            0x14 => self.karaoke(lsb, params, &left_in[..n], &right_in[..n], &mut left[..n], &mut right[..n]),
            0x41..=0x44 => {
                let kind = match (msb, lsb) {
                    (0x41, 8) => 3,
                    (0x41, l) => l.min(2),
                    (0x42, 8) => XG_CELESTE + 3,
                    (0x42, l) => XG_CELESTE + l.min(2),
                    (0x43, 8) => XG_FLANGER + 2,
                    (0x43, l) => XG_FLANGER + l.min(1),
                    _ => XG_SYMPHONIC,
                };
                let mono = mono(&left_in[..n], &right_in[..n]);
                self.chorus.process(kind, DEFAULT_LEVEL, params, (1.0, 1.0), &mono[..n], &mut left[..n], &mut right[..n]);
            }
            0x40 | 0x4c | 0x4d => {
                // Thru, and the EQs (flat unless a song sets them).
                for i in 0..n {
                    left[i] += left_in[i];
                    right[i] += right_in[i];
                }
                let rate = self.rate;
                match msb {
                    0x4c => self.eq.run(params, [6, 1, 7, 5], Some([2, 3, 4]), rate, &mut left[..n], &mut right[..n]),
                    0x4d => self.eq.run(params, [1, 2, 3, 4], None, rate, &mut left[..n], &mut right[..n]),
                    _ => {}
                }
            }
            0x45..=0x48 | 0x4e => {
                self.modulated(msb, lsb, params, &left_in[..n], &right_in[..n], &mut left[..n], &mut right[..n]);
                let rate = self.rate;
                self.eq.run(params, [6, 7, 8, 9], None, rate, &mut left[..n], &mut right[..n]);
            }
            0x49..=0x4b => {
                self.drive(msb, params, &left_in[..n], &right_in[..n], &mut left[..n], &mut right[..n]);
                if msb != 0x4b {
                    let rate = self.rate;
                    self.eq.run(params, [2, 3, 2, 0], Some([7, 8, 9]), rate, &mut left[..n], &mut right[..n]);
                }
            }
            // No effect, and types XG doesn't have: silent rather than wrong.
            _ => {}
        }
    }

    /// 5 Delay L,C,R, 6 Delay L,R, 7 Echo, 8 Cross Delay. XG's parameters
    /// where set: the delays (tenths of a millisecond), the feedback level
    /// and delay, the centre's level, Echo's second delays and their level,
    /// and the high damp (0.1 to 1.0 of the highs kept each time round).
    fn delays(&mut self, kind: u8, params: &Params, left_in: &[f32], right_in: &[f32], left: &mut [f32], right: &mut [f32]) {
        let (time_l, time_r, feedback, cross) = match kind {
            5 => (0.30, 0.45, 0.35, false),
            6 => (0.25, 0.40, 0.35, false),
            7 => (0.28, 0.28, 0.5, false),
            _ => (0.25, 0.25, 0.45, true),
        };
        // Each type's own numbering (studio4all's tables).
        let (at_l, at_r, at_fb, fb_level, damp_at) = match kind {
            5 => (1, 2, [4, 4], [5, 5], 7),
            6 => (1, 2, [3, 4], [5, 5], 6),
            7 => (1, 3, [1, 3], [2, 4], 5),
            _ => (1, 2, [1, 2], [3, 3], 5),
        };
        let fb = [p(params, fb_level[0]).map_or(feedback, |v| signed(v) * 0.95), p(params, fb_level[1]).map_or(feedback, |v| signed(v) * 0.95)];
        let rate = self.rate;
        let mask = self.left.len() - 1;
        // A delay parameter, in tenths of a millisecond, as frames.
        let tenths = |n: usize| p(params, n).map(|v| ((f32::from(v.clamp(1, 7150)) * rate / 10_000.0).round() as usize).min(mask));
        let (dl, dr) = (tenths(at_l).unwrap_or((time_l * rate) as usize), tenths(at_r).unwrap_or((time_r * rate) as usize));
        // The feedback's own taps (Delay L,C,R's one, Delay L,R's two, Echo's and Cross Delay's their delays).
        let fb_at = [tenths(at_fb[0]).unwrap_or(dl), tenths(at_fb[1]).unwrap_or(dr)];
        let centre = (kind == 5).then(|| (tenths(3), p(params, 6).map(|v| f32::from(v.min(127)) / 127.0))).filter(|(t, _)| t.is_some());
        let echo2 = (kind == 7 && (p(params, 6).is_some() || p(params, 7).is_some())).then(|| (tenths(6).unwrap_or(dl), tenths(7).unwrap_or(dr), p(params, 8).map_or(0.0, |v| f32::from(v.min(127)) / 127.0)));
        let damp = p(params, damp_at).map(|v| 1.0 - f32::from(v.clamp(1, 10)) / 10.0);
        let simple = fb_at == [dl, dr] && centre.is_none() && echo2.is_none() && damp.is_none() && fb == [feedback, feedback];
        for i in 0..left_in.len() {
            let (l, r) = (self.left[(self.at.wrapping_sub(dl)) & mask], self.right[(self.at.wrapping_sub(dr)) & mask]);
            if simple {
                let (fl, fr) = if cross { (r, l) } else { (l, r) };
                if cross {
                    // The send is mono, and (x + x) * 0.5 is x: the same as it was.
                    self.left[self.at] = (left_in[i] + right_in[i]) * 0.5 + fl * feedback;
                    self.right[self.at] = fr * feedback;
                } else {
                    self.left[self.at] = left_in[i] + fl * feedback;
                    self.right[self.at] = right_in[i] + fr * feedback;
                }
                left[i] += l * 0.5;
                right[i] += r * 0.5;
            } else {
                let mut back = [self.left[self.at.wrapping_sub(fb_at[0]) & mask], self.right[self.at.wrapping_sub(fb_at[1]) & mask]];
                if let Some(d) = damp {
                    for side in 0..2 {
                        self.damp[side] += (back[side] - self.damp[side]) * (1.0 - d);
                        back[side] = self.damp[side];
                    }
                }
                if cross {
                    self.left[self.at] = (left_in[i] + right_in[i]) * 0.5 + back[1] * fb[0];
                    self.right[self.at] = back[0] * fb[1];
                } else {
                    self.left[self.at] = left_in[i] + back[0] * fb[0];
                    self.right[self.at] = right_in[i] + back[1] * fb[1];
                }
                let (mut ol, mut or) = (l, r);
                if let Some((Some(t), level)) = centre {
                    let c = (self.left[self.at.wrapping_sub(t) & mask] + self.right[self.at.wrapping_sub(t) & mask]) * 0.5 * level.unwrap_or(0.5);
                    ol += c;
                    or += c;
                }
                if let Some((t_l, t_r, level)) = echo2 {
                    ol += self.left[self.at.wrapping_sub(t_l) & mask] * level;
                    or += self.right[self.at.wrapping_sub(t_r) & mask] * level;
                }
                left[i] += ol * 0.5;
                right[i] += or * 0.5;
            }
            self.at = (self.at + 1) & mask;
        }
    }

    /// Taps off the line, no feedback: reflections and gates.
    fn taps(&mut self, taps: &[(f32, f32, usize)], left_in: &[f32], right_in: &[f32], left: &mut [f32], right: &mut [f32]) {
        let mask = self.left.len() - 1;
        for i in 0..left_in.len() {
            self.left[self.at] = (left_in[i] + right_in[i]) * 0.5;
            let (mut l, mut r) = (0.0, 0.0);
            for &(ms, level, side) in taps {
                let x = self.left[self.at.wrapping_sub((ms * 0.001 * self.rate) as usize) & mask] * level;
                if side == 0 {
                    l += x;
                } else {
                    r += x;
                }
            }
            left[i] += l;
            right[i] += r;
            self.at = (self.at + 1) & mask;
        }
    }

    /// Karaoke 1 to 3: an echo darkened each time round. XG's delay (Table
    /// 7), feedback and LPF where set.
    fn karaoke(&mut self, lsb: u8, params: &Params, left_in: &[f32], right_in: &[f32], left: &mut [f32], right: &mut [f32]) {
        let (mut time, mut feedback) = match lsb {
            0 => (0.10, 0.45),
            1 => (0.13, 0.5),
            _ => (0.17, 0.4),
        };
        if let Some(v) = p(params, 1) {
            time = table(&KARAOKE_MS, v) * 0.001;
        }
        if let Some(v) = p(params, 2) {
            feedback = signed(v) * 0.95;
        }
        let cut = p(params, 4).map_or(3000.0, |v| table(&EQ_HZ, v));
        let mask = self.left.len() - 1;
        let d = ((time * self.rate) as usize).max(1);
        let k = 1.0 - (-std::f32::consts::TAU * cut / self.rate).exp();
        for i in 0..left_in.len() {
            for (side, line) in [&mut self.left, &mut self.right].into_iter().enumerate() {
                let y = line[self.at.wrapping_sub(d) & mask];
                self.tone[side] += (y - self.tone[side]) * k;
                let x = if side == 0 { left_in[i] } else { right_in[i] };
                line[self.at] = x + self.tone[side] * feedback;
                if side == 0 {
                    left[i] += y * 0.5;
                } else {
                    right[i] += y * 0.5;
                }
            }
            self.at = (self.at + 1) & mask;
        }
    }

    /// The types an LFO moves: Rotary Speaker, Tremolo, Auto Pan, Phaser
    /// (LSB 8 its second, eight stages), Auto Wah.
    ///
    /// XG's parameters where set: 1 the LFO's frequency (Table 1), 2 its
    /// depth (0 to 127 as none to twice the type's own here, 64 as it is),
    /// the phaser's 3 phase shift offset, 4 feedback and 11 stages, the auto
    /// wah's 3 cutoff offset and 4 resonance.
    fn modulated(&mut self, msb: u8, lsb: u8, params: &Params, left_in: &[f32], right_in: &[f32], left: &mut [f32], right: &mut [f32]) {
        use std::f32::consts::TAU;
        let hz = p(params, 1).map_or(
            match msb {
                0x45 => 5.5,
                0x46 => 4.5,
                0x47 => 1.2,
                0x48 => 0.4,
                _ => 1.5,
            },
            |v| table(&LFO_HZ, v),
        );
        // Depth: 1 is each type's own.
        let depth = p(params, 2).map_or(1.0, |v| f32::from(v.min(127)) / 64.0);
        let offset = p(params, 3).map(|v| f32::from(v.min(127)) / 127.0);
        let feedback = p(params, 4).map(|v| signed(v) * 0.9);
        let resonance = p(params, 4).map(|v| f32::from(v.clamp(10, 120)) / 10.0);
        let stages_set = p(params, 11).map(|v| usize::from(v.clamp(3, 10)).min(8));
        let step = hz / self.rate;
        let mask = self.left.len() - 1;
        for i in 0..left_in.len() {
            let (x_l, x_r) = (left_in[i], right_in[i]);
            let s = (self.lfo * TAU).sin();
            let (y_l, y_r) = match msb {
                // The horn turning: louder as it faces each side, its pitch
                // rising as it comes near (a moving read of a short line).
                0x45 => {
                    self.left[self.at] = (x_l + x_r) * 0.5;
                    let c = (self.lfo * TAU).cos();
                    let read = |line: &[f32], ms: f32| {
                        let pos = self.at as f32 - ms * 0.001 * self.rate;
                        let j = pos.floor();
                        let f = pos - j;
                        let j = j as isize as usize;
                        line[j & mask] * (1.0 - f) + line[j.wrapping_add(1) & mask] * f
                    };
                    let (swing, loud) = if depth == 1.0 { (0.6, 0.4) } else { (0.6 * depth, (0.4 * depth).min(1.0)) };
                    let l = read(&self.left, 1.5 + swing * s) * (1.0 + loud * c);
                    let r = read(&self.left, 1.5 - swing * s) * (1.0 - loud * c);
                    (l, r)
                }
                0x46 => {
                    let g = if depth == 1.0 { 1.0 - 0.5 * (0.5 + 0.5 * s) } else { 1.0 - (0.5 * depth).min(1.0) * (0.5 + 0.5 * s) };
                    (x_l * g, x_r * g)
                }
                0x47 => {
                    let s = if depth == 1.0 { s } else { s * (depth * 0.5).min(1.0) };
                    let a = (s + 1.0) * 0.5 * FRAC_PI_2;
                    let m = (x_l + x_r) * 0.5 * std::f32::consts::SQRT_2;
                    (m * a.cos(), m * a.sin())
                }
                0x48 => {
                    let stages = stages_set.unwrap_or(if lsb >= 8 { 8 } else { 4 });
                    let mut out = [0.0; 2];
                    for side in 0..2 {
                        let sweep = if side == 0 { s } else { (self.lfo * TAU + FRAC_PI_2).sin() };
                        let f = if depth == 1.0 && offset.is_none() {
                            300.0 * 10f32.powf(0.5 + 0.5 * sweep)
                        } else {
                            // the offset moves the sweep's middle from 100 Hz to 3 kHz; the depth its width
                            100.0 * 30f32.powf(offset.unwrap_or(0.5)) * 10f32.powf(0.5 * sweep * depth.min(2.0))
                        };
                        let t = (std::f32::consts::PI * f.min(self.rate * 0.45) / self.rate).tan();
                        let a = (1.0 - t) / (1.0 + t);
                        let mut y = if side == 0 { x_l } else { x_r } + self.phaser_back[side] * feedback.unwrap_or(0.5);
                        for z in &mut self.phaser[side][..stages] {
                            let o = -a * y + *z;
                            *z = y + a * o;
                            y = o;
                        }
                        self.phaser_back[side] = y;
                        out[side] = (if side == 0 { x_l } else { x_r } + y) * 0.5;
                    }
                    (out[0], out[1])
                }
                _ => {
                    // A band-pass swept from 350 to 2,500 Hz (XG's cutoff offset moves it, from 200 Hz to 4 kHz at the bottom).
                    let f = if depth == 1.0 && offset.is_none() {
                        350.0 * (2500.0f32 / 350.0).powf(0.5 + 0.5 * s)
                    } else {
                        let bottom = offset.map_or(350.0, |o| 200.0 * 20f32.powf(o));
                        bottom * (2500.0f32 / 350.0).powf((0.5 + 0.5 * s) * depth.min(2.0))
                    };
                    let g = 2.0 * (std::f32::consts::PI * f.min(self.rate / 6.0) / self.rate).sin();
                    let damping = resonance.map_or(0.33, |q| 1.0 / q);
                    let mut out = [0.0; 2];
                    for (side, x) in [x_l, x_r].into_iter().enumerate() {
                        let [low, band] = &mut self.wah[side];
                        let high = x - *low - damping * *band;
                        *band += g * high;
                        *low += g * *band;
                        out[side] = *band * 1.5;
                    }
                    (out[0], out[1])
                }
            };
            left[i] += y_l;
            right[i] += y_r;
            self.lfo = (self.lfo + step).fract();
            self.at = (self.at + 1) & mask;
        }
    }

    /// Distortion, Overdrive and the Amp Simulator: a curve, then the tone
    /// darkened. XG's drive (0 to 127 as 1 to twice the type's gain here,
    /// 64 as it is), LPF (Table 3) and output level (0 to 127, 64 as it
    /// is) where set.
    fn drive(&mut self, msb: u8, params: &Params, left_in: &[f32], right_in: &[f32], left: &mut [f32], right: &mut [f32]) {
        let (mut gain, mut cut, mut level) = match msb {
            0x49 => (24.0, 5000.0, 0.25),
            0x4a => (6.0, 4000.0, 0.4),
            _ => (10.0, 3000.0, 0.3),
        };
        let (lpf, out) = if msb == 0x4b { (3, 4) } else { (4, 5) };
        if let Some(v) = p(params, 1) {
            gain = 1.0 + (gain - 1.0) * f32::from(v.min(127)) / 64.0;
        }
        if let Some(v) = p(params, lpf) {
            cut = table(&EQ_HZ, v);
        }
        if let Some(v) = p(params, out) {
            level *= f32::from(v.min(127)) / 64.0;
        }
        let k = 1.0 - (-std::f32::consts::TAU * cut / self.rate).exp();
        for i in 0..left_in.len() {
            for side in 0..2 {
                let x = if side == 0 { left_in[i] } else { right_in[i] } * gain;
                let y = match msb {
                    0x49 => x.tanh(),
                    0x4a => x / (1.0 + x.abs()),
                    _ => x.clamp(-1.0, 1.0) * (1.5 - 0.5 * x.clamp(-1.0, 1.0).powi(2)),
                };
                self.tone[side] += (y - self.tone[side]) * k;
                if side == 0 {
                    left[i] += self.tone[side] * level;
                } else {
                    right[i] += self.tone[side] * level;
                }
            }
        }
    }
}

/// Reflections' and gates' taps with XG's room size (Table 6, as their
/// times' scale against a 3.5 m room) and initial delay (Table 5, added).
fn room_taps(taps: &mut [(f32, f32, usize)], params: &Params, size: usize, initial: usize) {
    let scale = p(params, size).map_or(1.0, |v| table(&ROOM_M, v) / 3.5);
    let add = p(params, initial).map_or(0.0, |v| table(&DELAY_MS, v));
    if scale != 1.0 || add != 0.0 {
        for t in taps {
            t.0 = t.0 * scale + add;
        }
    }
}

/// Two sides as one, at most a block's worth (the send is already mono:
/// `(x + x) * 0.5` is `x`).
fn mono(left: &[f32], right: &[f32]) -> [f32; crate::voice::BLOCK] {
    let mut m = [0.0; crate::voice::BLOCK];
    for ((m, l), r) in m.iter_mut().zip(left).zip(right) {
        *m = (l + r) * 0.5;
    }
    m
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::voice::BLOCK;

    /// A type run over `input` (mono, the same both sides) a block at a time.
    fn run(v: &mut Variation, msb: u8, lsb: u8, params: &Params, input: &[f32]) -> (Vec<f32>, Vec<f32>) {
        let (mut l, mut r) = (Vec::new(), Vec::new());
        for chunk in input.chunks(BLOCK) {
            let (mut a, mut b) = ([0f32; BLOCK], [0f32; BLOCK]);
            v.process(msb, lsb, params, chunk, chunk, &mut a[..chunk.len()], &mut b[..chunk.len()]);
            l.extend_from_slice(&a[..chunk.len()]);
            r.extend_from_slice(&b[..chunk.len()]);
        }
        (l, r)
    }

    fn first(x: &[f32]) -> Option<usize> {
        x.iter().position(|v| v.abs() > 1e-6)
    }

    // Delay L,R (06 00): left and right delays in tenths of a millisecond, the feedback level 64 none.
    #[test]
    fn xg_delay_parameters_move_the_echoes() {
        let mut params = NO_PARAMS;
        params[0] = Some(1000);
        params[1] = Some(500);
        params[4] = Some(64);
        let mut input = vec![0.0; 44_100 / 2];
        input[0] = 1.0;
        let (l, r) = run(&mut Variation::new(44_100.0), 6, 0, &params, &input);
        assert_eq!((first(&l), first(&r)), (Some(4410), Some(2205)));
        // no feedback: one echo each
        assert!(l[4411..].iter().all(|v| v.abs() < 1e-6));
        // as it always was, with none set
        let (l, _) = run(&mut Variation::new(44_100.0), 6, 0, &NO_PARAMS, &input);
        assert_eq!(first(&l), Some((0.25 * 44_100.0) as usize));
    }

    // 2-band EQ (4D 00): high gain +12 dB lifts an 8 kHz tone about four times, a 100 Hz one hardly.
    #[test]
    fn xg_eq_gains_lift_their_band() {
        let tone = |hz: f32| (0..8192).map(|i| (std::f32::consts::TAU * hz * i as f32 / 44_100.0).sin() * 0.25).collect::<Vec<_>>();
        let rms = |x: &[f32]| (x[4096..].iter().map(|v| v * v).sum::<f32>() / 4096.0).sqrt();
        let mut params = NO_PARAMS;
        params[2] = Some(0x30);
        params[3] = Some(76);
        for (hz, lo, hi) in [(8000.0, 3.0, 4.5), (100.0, 0.95, 1.1)] {
            let x = tone(hz);
            let (l, _) = run(&mut Variation::new(44_100.0), 0x4d, 0, &params, &x);
            let gain = rms(&l) / rms(&x);
            assert!((lo..hi).contains(&gain), "{hz} Hz: {gain}");
        }
    }

    // The reverb's time (Table 4): 0.3 s dies sooner than 30 s.
    #[test]
    fn xg_reverb_time_lengthens_the_tail() {
        let tail = |v: u16| {
            let mut params = NO_PARAMS;
            params[0] = Some(v);
            let mut r = Reverb::new(44_100.0);
            let mut input = vec![0.0; 44_100];
            input[..BLOCK].fill(0.5);
            let (mut energy, mut at) = (0.0, 0);
            for chunk in input.chunks(BLOCK) {
                let (mut a, mut b) = ([0f32; BLOCK], [0f32; BLOCK]);
                r.process(3, DEFAULT_LEVEL, &params, (1.0, 1.0), chunk, &mut a, &mut b);
                if at > 22_050 {
                    energy += a.iter().map(|v| v * v).sum::<f32>();
                }
                at += BLOCK;
            }
            energy
        };
        let (short, long) = (tail(0), tail(69));
        assert!(short.is_finite() && long.is_finite());
        assert!(long > short * 100.0, "{short} {long}");
    }

    #[test]
    fn xg_balance_is_whole_at_the_middle() {
        assert_eq!(balance(64), (1.0, 1.0));
        assert_eq!(balance(1), (1.0, 0.0));
        assert_eq!(balance(127), (0.0, 1.0));
    }
}
