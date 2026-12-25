// Copyright 2026 ansiapps. Neumetik MIDI, MIT licensed: see LICENSE.

//! SoundFont 2, from the SoundFont 2.04 specification: `INFO` (the
//! name), `sdta` (the 16-bit samples) and `pdta` (presets, instruments
//! and samples, the zones between them and their generators).
//!
//! Each preset zone and each instrument zone inside it becomes a region:
//! the instrument's generators (its global zone's, then the zone's own)
//! over the defaults, the preset's (likewise) added, key and velocity
//! ranges crossed. The standard's default modulators are built in
//! (velocity to level, the mod wheel to vibrato), as most players do; of
//! a bank's own, the simple ones Neumetik writes itself are read
//! (velocity and key moving the cutoff, velocity the attack, the mod
//! wheel either LFO's vibrato), and the rest aren't. Like E-mu's own hardware, and Polyphone, FluidSynth and
//! the rest after it, the initial attenuation counts at 40%.

use std::io::{Read, Seek, SeekFrom};

use super::riff::{chunks, find, i16_at, name, u16_at, u32_at};
use super::{build, Envelope, Instrument, Looping, Region, SoundBank, SoundBankKind};
use crate::Error;

const GENERATORS: usize = 61;

// The generators read, by number.
const START: usize = 0;
const END: usize = 1;
const LOOP_START: usize = 2;
const LOOP_END: usize = 3;
const START_COARSE: usize = 4;
const MOD_LFO_PITCH: usize = 5;
const VIB_LFO_PITCH: usize = 6;
const MOD_ENV_PITCH: usize = 7;
const CUTOFF: usize = 8;
const Q: usize = 9;
const MOD_LFO_CUTOFF: usize = 10;
const MOD_ENV_CUTOFF: usize = 11;
const END_COARSE: usize = 12;
const MOD_LFO_VOLUME: usize = 13;
const CHORUS: usize = 15;
const REVERB: usize = 16;
const PAN: usize = 17;
const MOD_LFO_DELAY: usize = 21;
const MOD_LFO_FREQ: usize = 22;
const VIB_LFO_DELAY: usize = 23;
const VIB_LFO_FREQ: usize = 24;
/// The modulation envelope's delay, attack, hold, decay, sustain,
/// release, key to hold and key to decay, one after another; the volume
/// envelope's are the same eight from `VOL_ENV`.
const MOD_ENV: usize = 25;
const VOL_ENV: usize = 33;
const INSTRUMENT: usize = 41;
const KEY_RANGE: usize = 43;
const VEL_RANGE: usize = 44;
const LOOP_START_COARSE: usize = 45;
const KEYNUM: usize = 46;
const VELOCITY: usize = 47;
const ATTENUATION: usize = 48;
const LOOP_END_COARSE: usize = 50;
const COARSE_TUNE: usize = 51;
const FINE_TUNE: usize = 52;
const SAMPLE: usize = 53;
const SAMPLE_MODES: usize = 54;
const SCALE_TUNING: usize = 56;
const EXCLUSIVE: usize = 57;
const ROOT_KEY: usize = 58;

/// Generators a preset zone can't set (they're an instrument's alone).
const INSTRUMENT_ONLY: [usize; 13] = [START, END, LOOP_START, LOOP_END, START_COARSE, END_COARSE, LOOP_START_COARSE, LOOP_END_COARSE, KEYNUM, VELOCITY, SAMPLE_MODES, EXCLUSIVE, ROOT_KEY];

fn defaults() -> [i32; GENERATORS] {
    let mut g = [0; GENERATORS];
    g[CUTOFF] = 13_500;
    for i in [MOD_LFO_DELAY, VIB_LFO_DELAY, MOD_ENV, MOD_ENV + 1, MOD_ENV + 2, MOD_ENV + 3, MOD_ENV + 5, VOL_ENV, VOL_ENV + 1, VOL_ENV + 2, VOL_ENV + 3, VOL_ENV + 5] {
        g[i] = -12_000;
    }
    g[KEYNUM] = -1;
    g[VELOCITY] = -1;
    g[SCALE_TUNING] = 100;
    g[ROOT_KEY] = -1;
    g
}

/// The modulators read, as (source, destination): linear, unipolar and
/// rising, with no amount source; then the standard's own three for the
/// level (concave, falling: the velocity, channel volume and expression),
/// which a bank may give another amount.
const MODULATORS: [(u16, usize); 8] =
    [(2, CUTOFF), (3, CUTOFF), (2, VOL_ENV + 1), (0x81, VIB_LFO_PITCH), (0x81, MOD_LFO_PITCH), (0x0502, ATTENUATION), (0x0587, ATTENUATION), (0x058b, ATTENUATION)];
/// What each does when the bank says nothing: 50 cents of vibrato for the
/// mod wheel, and 960 centibels down at nothing for the three levels, which
/// makes the level the square of each.
const MODULATOR_DEFAULTS: [i32; MODULATORS.len()] = [0, 0, 0, 50, 0, 960, 960, 960];
/// The power a level modulator's amount makes: 960 is 2.
fn curve(amount: i32) -> f32 {
    (amount as f32 / 480.0).clamp(0.0, 8.0)
}

/// A zone: the generators and modulators it sets, and its key and
/// velocity ranges.
#[derive(Clone, Copy)]
struct Zone {
    set: [Option<i32>; GENERATORS],
    mods: [Option<i32>; MODULATORS.len()],
    keys: (u8, u8),
    vels: (u8, u8),
}

impl Zone {
    fn empty() -> Zone {
        Zone { set: [None; GENERATORS], mods: [None; MODULATORS.len()], keys: (0, 127), vels: (0, 127) }
    }

    /// Another zone's settings over this one's (a zone over its global zone).
    fn over(mut self, z: &Zone) -> Zone {
        for (mine, theirs) in self.set.iter_mut().zip(&z.set).chain(self.mods.iter_mut().zip(&z.mods)) {
            if theirs.is_some() {
                *mine = *theirs;
            }
        }
        if z.set[KEY_RANGE].is_some() {
            self.keys = z.keys;
        }
        if z.set[VEL_RANGE].is_some() {
            self.vels = z.vels;
        }
        self
    }
}

/// The zones of each preset or instrument: records of `size` bytes in
/// `headers`, each pointing at its first bag at `bag_at`; bags pointing at
/// their first generator and modulator.
fn zones(headers: &[u8], size: usize, bag_at: usize, bags: &[u8], gens: &[u8], mods: &[u8]) -> Vec<Vec<Zone>> {
    let count = headers.len() / size;
    let bag_count = bags.len() / 4;
    let gen_count = gens.len() / 4;
    let mod_count = mods.len() / 10;
    let mut out = Vec::with_capacity(count.saturating_sub(1));
    // The last header only marks the end.
    for h in 0..count.saturating_sub(1) {
        let first = usize::from(u16_at(headers, h * size + bag_at));
        let last = usize::from(u16_at(headers, (h + 1) * size + bag_at)).min(bag_count.saturating_sub(1));
        let mut list = Vec::new();
        for b in first..last {
            let g0 = usize::from(u16_at(bags, b * 4));
            let g1 = usize::from(u16_at(bags, (b + 1) * 4)).min(gen_count);
            let mut z = Zone::empty();
            for g in g0..g1.max(g0) {
                let op = usize::from(u16_at(gens, g * 4));
                let at = g * 4 + 2;
                match op {
                    KEY_RANGE => z.keys = (gens[at].min(127), gens[at + 1].min(127)),
                    VEL_RANGE => z.vels = (gens[at].min(127), gens[at + 1].min(127)),
                    _ => {}
                }
                if op < GENERATORS {
                    // The sample and instrument numbers are unsigned.
                    let v = if op == SAMPLE || op == INSTRUMENT { i32::from(u16_at(gens, at)) } else { i32::from(i16_at(gens, at)) };
                    z.set[op] = Some(v);
                }
            }
            let (m0, m1) = (usize::from(u16_at(bags, b * 4 + 2)), usize::from(u16_at(bags, (b + 1) * 4 + 2)).min(mod_count));
            for m in m0..m1.max(m0) {
                let d = &mods[m * 10..m * 10 + 10];
                let (src, dst, amount_src, transform) = (u16_at(d, 0), usize::from(u16_at(d, 2)), u16_at(d, 6), u16_at(d, 8));
                if amount_src != 0 || transform != 0 {
                    continue;
                }
                if let Some(i) = MODULATORS.iter().position(|&x| x == (src, dst)) {
                    z.mods[i] = Some(i32::from(i16_at(d, 4)));
                }
            }
            list.push(z);
        }
        out.push(list);
    }
    out
}

/// A zone list's global zone, if its first zone is one (it hasn't the
/// generator that ends a real zone), and the real zones.
fn split(list: &[Zone], last: usize) -> (Zone, impl Iterator<Item = &Zone>) {
    let global = list.first().filter(|z| z.set[last].is_none()).copied();
    let skip = usize::from(global.is_some());
    (global.unwrap_or_else(Zone::empty), list.iter().skip(skip).filter(move |z| z.set[last].is_some()))
}

fn cross(a: (u8, u8), b: (u8, u8)) -> Option<(u8, u8)> {
    let lo = a.0.max(b.0);
    let hi = a.1.min(b.1);
    (lo <= hi).then_some((lo, hi))
}

struct SampleHeader {
    start: u32,
    end: u32,
    loop_start: u32,
    loop_end: u32,
    rate: u32,
    pitch: u8,
    correction: i8,
    kind: u16,
}

/// A SoundFont 3's compressed sample decoder: an Ogg Vorbis stream's
/// bytes to its 16-bit points (the first channel), None when it can't.
pub type Decode<'a> = &'a mut dyn FnMut(&[u8]) -> Option<Vec<i16>>;

/// A host's choice of presets: whether to keep one (its drums flag, bank, program and name).
pub type Want<'a> = &'a mut dyn FnMut(Instrument<'_>) -> bool;

/// Points kept either side of each sample a trimmed read copies: the interpolators' neighbours (an SF2's own 46 of silence, and a few more).
const GUARD: usize = 48;

pub fn read_with(body: &[u8], decode: Option<Decode>, want: Option<Want>) -> Result<SoundBank, Error> {
    let info = find(body, b"INFO").unwrap_or(&[]);
    let sdta = find(body, b"sdta").ok_or(Error::BadSoundBank)?;
    let pdta = find(body, b"pdta").ok_or(Error::BadSoundBank)?;
    let smpl = find(sdta, b"smpl").unwrap_or(&[]);
    read_parts(info, pdta, Source::Bytes(smpl), decode, want).map_err(|e| match e {
        Fail::Bank(e) => e,
        // Bytes in memory are never read from a file, nor asked for whole.
        Fail::Read(_) | Fail::NeedsBytes => Error::BadSoundBank,
    })
}

/// Why [`read_parts`] didn't give a bank.
pub(super) enum Fail {
    Bank(Error),
    /// The file couldn't be read.
    Read(std::io::Error),
    /// A compressed SoundFont, whose samples must be in memory to be decoded.
    NeedsBytes,
}

impl From<Error> for Fail {
    fn from(e: Error) -> Fail {
        Fail::Bank(e)
    }
}

impl From<std::io::Error> for Fail {
    fn from(e: std::io::Error) -> Fail {
        Fail::Read(e)
    }
}

/// A SoundFont from its `INFO` and `pdta` lists and its sample chunk, wherever that is.
pub(super) fn read_parts(info: &[u8], pdta: &[u8], mut source: Source, mut decode: Option<Decode>, mut want: Option<Want>) -> Result<SoundBank, Fail> {
    let bank_name = find(info, b"INAM").map(name).unwrap_or_default();
    // A trimmed read of a plain SoundFont never makes the whole sample chunk into points: it copies what its presets use.
    let mut lazy = want.is_some();
    let mut total = source.len();
    let mut samples: Vec<i16> = Vec::new();

    let part = |id: &[u8; 4]| chunks(pdta).find(|c| &c.id == id).map(|c| c.data).ok_or(Error::BadSoundBank);
    let (phdr, pbag, pgen) = (part(b"phdr")?, part(b"pbag")?, part(b"pgen")?);
    let (inst, ibag, igen, shdr) = (part(b"inst")?, part(b"ibag")?, part(b"igen")?, part(b"shdr")?);

    let mut headers: Vec<SampleHeader> = shdr
        .chunks_exact(46)
        .map(|s| SampleHeader {
            start: u32_at(s, 20),
            end: u32_at(s, 24),
            loop_start: u32_at(s, 28),
            loop_end: u32_at(s, 32),
            rate: u32_at(s, 36),
            pitch: s[40],
            correction: s[41] as i8,
            kind: u16_at(s, 44),
        })
        .collect();
    // Ogg Vorbis samples: a SoundFont 3. Its start and end are the stream's
    // bytes in `smpl`, its loop points relative to its start: each decoded
    // into the bank's samples, and the header made an SF2's.
    let compressed = headers.iter().any(|h| h.kind & 0x10 != 0 && h.kind & 0x8000 == 0);
    if !lazy || compressed {
        if compressed {
            // Compressed samples are decoded all, then trimmed.
            if decode.is_none() {
                return Err(Error::CompressedSoundFont.into());
            }
            lazy = false;
        }
        samples = source.whole()?;
    }
    if compressed {
        let Some(decode) = decode.as_mut() else { return Err(Error::CompressedSoundFont.into()) };
        let Source::Bytes(smpl) = source else { return Err(Fail::NeedsBytes) };
        let mut out: Vec<i16> = Vec::new();
        for h in headers.iter_mut() {
            let (start, end) = (h.start as usize, h.end as usize);
            let pcm: Vec<i16> = if h.kind & 0x10 != 0 && h.kind & 0x8000 == 0 {
                let bytes = smpl.get(start..end.max(start)).unwrap_or(&[]);
                // Two points of silence (a region's least) when it can't be decoded: the sample is quiet, the bank still read.
                let pcm = decode(bytes).filter(|p| p.len() >= 2).unwrap_or_else(|| vec![0; 2]);
                // The loop, from the sample's start.
                h.loop_start = h.loop_start.min(pcm.len() as u32);
                h.loop_end = h.loop_end.min(pcm.len() as u32);
                pcm
            } else {
                h.loop_start = h.loop_start.saturating_sub(h.start);
                h.loop_end = h.loop_end.saturating_sub(h.start);
                samples.get(start..end.max(start)).unwrap_or(&[]).to_vec()
            };
            let at = out.len() as u32;
            h.start = at;
            h.end = at + pcm.len() as u32;
            h.loop_start += at;
            h.loop_end += at;
            h.kind &= !0x10;
            out.extend_from_slice(&pcm);
            // The 46 points of silence after each sample an SF2 has.
            out.extend_from_slice(&[0; 46]);
        }
        samples = out;
        total = samples.len();
    }

    let pmod = part(b"pmod").unwrap_or(&[]);
    let imod = part(b"imod").unwrap_or(&[]);
    let instruments = zones(inst, 22, 20, ibag, igen, imod);
    let presets = zones(phdr, 38, 24, pbag, pgen, pmod);
    let mut found: Vec<(bool, u8, u8, String, Vec<Region>)> = Vec::with_capacity(presets.len());
    for (p, list) in presets.iter().enumerate() {
        let h = &phdr[p * 38..];
        let program = u16_at(h, 20);
        let bank = u16_at(h, 22);
        // Bank 128 is the drum kits; others past MIDI's banks aren't for it.
        let drums = bank == 128;
        if program > 127 || (bank > 127 && !drums) {
            continue;
        }
        if let Some(want) = want.as_mut() {
            let shown = name(&h[..20]);
            let ibank = if drums { 0 } else { bank as u8 };
            if !want(Instrument { bank: ibank, program: program as u8, drums, name: &shown }) {
                continue;
            }
        }
        let (pglobal, pzones) = split(list, INSTRUMENT);
        let mut regions = Vec::new();
        for pz in pzones {
            let pz = pglobal.over(pz);
            let Some(izones) = pz.set[INSTRUMENT].and_then(|i| instruments.get(i as usize)) else { continue };
            let (iglobal, izones) = split(izones, SAMPLE);
            for iz in izones {
                let iz = iglobal.over(iz);
                let (Some(keys), Some(vels)) = (cross(pz.keys, iz.keys), cross(pz.vels, iz.vels)) else { continue };
                let mut g = defaults();
                let mut m = MODULATOR_DEFAULTS;
                for (i, v) in iz.mods.iter().enumerate() {
                    if let Some(v) = v {
                        m[i] = *v;
                    }
                }
                for (i, v) in pz.mods.iter().enumerate() {
                    m[i] += v.unwrap_or(0);
                }
                for (i, v) in iz.set.iter().enumerate() {
                    if let Some(v) = v {
                        g[i] = *v;
                    }
                }
                for (i, v) in pz.set.iter().enumerate() {
                    if let Some(v) = v {
                        if !INSTRUMENT_ONLY.contains(&i) && ![INSTRUMENT, SAMPLE, KEY_RANGE, VEL_RANGE].contains(&i) {
                            g[i] += v;
                        }
                    }
                }
                let Some(s) = headers.get(g[SAMPLE] as usize) else { continue };
                if s.kind & 0x8000 != 0 {
                    // In a sound card's ROM, not the file.
                    continue;
                }
                if let Some(r) = region(&g, &m, s, keys, vels, total) {
                    regions.push(r);
                }
            }
        }
        found.push((drums, if drums { 0 } else { bank as u8 }, program as u8, name(&h[..20]), regions));
    }
    if want.is_some() {
        let samples = if lazy { compact(&mut found, &mut source)? } else { compact(&mut found, &mut Source::Points(&samples))? };
        return Ok(build(bank_name, SoundBankKind::SoundFont, samples, found)?);
    }
    Ok(build(bank_name, SoundBankKind::SoundFont, samples, found)?)
}

/// A file to read a bank from.
pub(super) trait ReadSeek: Read + Seek {}

impl<T: Read + Seek> ReadSeek for T {}

/// The most bytes of samples held beside the points made of them.
const PIECE: usize = 1 << 18;

/// Where a SoundFont's sample chunk is.
pub(super) enum Source<'a> {
    /// The file's own little-endian 16-bit bytes.
    Bytes(&'a [u8]),
    Points(&'a [i16]),
    /// Still in the file: from byte `at`, `points` of them.
    File { file: &'a mut dyn ReadSeek, at: u64, points: usize },
}

impl Source<'_> {
    fn len(&self) -> usize {
        match self {
            Source::Bytes(b) => b.len() / 2,
            Source::Points(p) => p.len(),
            Source::File { points, .. } => *points,
        }
    }

    /// Adds points `from` to `to` to `out`, which has room made for them.
    fn copy(&mut self, from: usize, to: usize, out: &mut Vec<i16>) -> std::io::Result<()> {
        let add = |b: &[u8], out: &mut Vec<i16>| out.extend(b.chunks_exact(2).map(|c| i16::from_le_bytes([c[0], c[1]])));
        match self {
            Source::Bytes(b) => add(&b[from * 2..to * 2], out),
            Source::Points(p) => out.extend_from_slice(&p[from..to]),
            Source::File { file, at, .. } => {
                file.seek(SeekFrom::Start(*at + from as u64 * 2))?;
                let mut left = (to - from) * 2;
                let mut piece = vec![0u8; left.min(PIECE)];
                while left > 0 {
                    let n = left.min(PIECE);
                    file.read_exact(&mut piece[..n])?;
                    add(&piece[..n], out);
                    left -= n;
                }
            }
        }
        Ok(())
    }

    /// Every point, asked for at once: refused in words where there isn't the memory.
    fn whole(&mut self) -> std::io::Result<Vec<i16>> {
        let mut out = Vec::new();
        out.try_reserve_exact(self.len()).map_err(|_| std::io::Error::from(std::io::ErrorKind::OutOfMemory))?;
        self.copy(0, self.len(), &mut out)?;
        Ok(out)
    }
}

/// A new sample array of only what `found`'s regions use (each distinct sample once, with `GUARD` points either side), and their points moved to it.
pub(super) fn compact_points(found: &mut [(bool, u8, u8, String, Vec<Region>)], points: &[i16]) -> Vec<i16> {
    // Points in memory are never read from a file.
    compact(found, &mut Source::Points(points)).unwrap_or_default()
}

/// A region's points with the `GUARD` either side of them that the sample has, of `len` in all.
fn guarded(r: &Region, len: usize) -> (usize, usize) {
    let lo = (r.start as usize).saturating_sub(GUARD);
    (lo, (r.end as usize + GUARD).min(len).max(lo))
}

fn compact(found: &mut [(bool, u8, u8, String, Vec<Region>)], source: &mut Source) -> std::io::Result<Vec<i16>> {
    use std::collections::HashMap;
    let mut moved: HashMap<(u32, u32), i64> = HashMap::new();
    // What will be copied, counted first and asked for at once: a vector left to grow holds up to twice a large bank.
    let mut all = 0;
    for r in found.iter().flat_map(|(_, _, _, _, regions)| regions) {
        if moved.insert((r.start, r.end), 0).is_none() {
            let (lo, hi) = guarded(r, source.len());
            all += hi - lo;
        }
    }
    moved.clear();
    let mut out: Vec<i16> = Vec::new();
    out.try_reserve_exact(all).map_err(|_| std::io::Error::from(std::io::ErrorKind::OutOfMemory))?;
    for (_, _, _, _, regions) in found.iter_mut() {
        for r in regions.iter_mut() {
            let (lo, hi) = guarded(r, source.len());
            // The shift from the old place to the new, kept by the sample's own start and end.
            let shift = match moved.get(&(r.start, r.end)) {
                Some(&shift) => shift,
                None => {
                    let at = out.len() as i64;
                    source.copy(lo, hi, &mut out)?;
                    let shift = at - lo as i64;
                    moved.insert((r.start, r.end), shift);
                    shift
                }
            };
            for v in [&mut r.start, &mut r.end, &mut r.loop_start, &mut r.loop_end] {
                *v = (i64::from(*v) + shift) as u32;
            }
        }
    }
    Ok(out)
}

fn envelope(g: &[i32; GENERATORS], at: usize, volume: bool) -> Envelope {
    let tc = |i: usize| g[at + i] as f32;
    Envelope {
        delay: tc(0),
        attack: tc(1),
        hold: tc(2),
        decay: tc(3),
        sustain: if volume { tc(4).clamp(0.0, 1440.0) } else { 1.0 - tc(4).clamp(0.0, 1000.0) / 1000.0 },
        release: tc(5),
        key_hold: tc(6),
        key_decay: tc(7),
        key_center: 60.0,
        vel_attack: 0.0,
        range: if volume { 1000.0 } else { 1.0 },
    }
}

fn region(g: &[i32; GENERATORS], m: &[i32; MODULATORS.len()], s: &SampleHeader, keys: (u8, u8), vels: (u8, u8), len: usize) -> Option<Region> {
    let len = len as i64;
    let at = |base: u32, fine: usize, coarse: usize| (i64::from(base) + i64::from(g[fine]) + 32_768 * i64::from(g[coarse])).clamp(0, len) as u32;
    let start = at(s.start, START, START_COARSE);
    let end = at(s.end, END, END_COARSE);
    if end <= start + 1 {
        return None;
    }
    let loop_start = at(s.loop_start, LOOP_START, LOOP_START_COARSE).clamp(start, end);
    let loop_end = at(s.loop_end, LOOP_END, LOOP_END_COARSE).clamp(start, end);
    let looping = match g[SAMPLE_MODES] & 3 {
        _ if loop_end <= loop_start + 1 => Looping::Off,
        1 => Looping::On,
        3 => Looping::UntilRelease,
        _ => Looping::Off,
    };
    let root = match g[ROOT_KEY] {
        k @ 0..=127 => k as f32,
        _ if s.pitch <= 127 => f32::from(s.pitch),
        _ => 60.0,
    };
    let fixed = |v: i32| (0..=127).contains(&v).then_some(v as u8);
    let q = (g[Q] as f32 / 10.0).clamp(0.0, 96.0);
    let filtered = g[CUTOFF] < 13_500 || g[MOD_LFO_CUTOFF] != 0 || g[MOD_ENV_CUTOFF] != 0 || m[0] != 0 || m[1] != 0;
    let mut vol_env = envelope(g, VOL_ENV, true);
    vol_env.vel_attack = m[2] as f32;
    Some(Region {
        keys,
        vels,
        start,
        end,
        loop_start,
        loop_end,
        looping,
        root,
        tune: (g[COARSE_TUNE] * 100 + g[FINE_TUNE] + i32::from(s.correction)) as f32,
        scale: g[SCALE_TUNING] as f32,
        rate: if s.rate == 0 { 44_100.0 } else { s.rate as f32 },
        fixed_key: fixed(g[KEYNUM]),
        fixed_vel: fixed(g[VELOCITY]),
        // The resonance's peak is made up for by turning the level down
        // by half of it, so a resonant filter isn't louder than the rest;
        // as FluidSynth does, even with the filter open.
        attenuation: 0.4 * g[ATTENUATION].clamp(0, 1440) as f32 + 5.0 * q,
        vel_curve: curve(m[5]),
        volume_curve: curve(m[6]),
        expression_curve: curve(m[7]),
        pan: (g[PAN] as f32 / 500.0).clamp(-1.0, 1.0),
        reverb: (g[REVERB] as f32 / 1000.0).clamp(0.0, 1.0),
        chorus: (g[CHORUS] as f32 / 1000.0).clamp(0.0, 1.0),
        exclusive: g[EXCLUSIVE].clamp(0, 127) as u16,
        vol_env,
        mod_env: envelope(g, MOD_ENV, false),
        mod_env_pitch: g[MOD_ENV_PITCH] as f32,
        mod_env_cutoff: g[MOD_ENV_CUTOFF] as f32,
        mod_lfo: (g[MOD_LFO_DELAY] as f32, super::hz(g[MOD_LFO_FREQ] as f32)),
        mod_lfo_pitch: g[MOD_LFO_PITCH] as f32,
        mod_lfo_cutoff: g[MOD_LFO_CUTOFF] as f32,
        mod_lfo_volume: g[MOD_LFO_VOLUME] as f32,
        vib_lfo: (g[VIB_LFO_DELAY] as f32, super::hz(g[VIB_LFO_FREQ] as f32)),
        vib_lfo_pitch: g[VIB_LFO_PITCH] as f32,
        wheel_mod_lfo: m[4] as f32,
        wheel_vib_lfo: m[3] as f32,
        cutoff: g[CUTOFF] as f32,
        q,
        filtered,
        vel_cutoff: m[0] as f32,
        key_cutoff: m[1] as f32 / 128.0,
    })
}
