// Copyright 2026 ansiapps. Neumetik MIDI, MIT licensed: see LICENSE.

//! The synthesizer: 16 MIDI channels, `POLYPHONY` voices, the chorus and
//! the reverb. Driven by MIDI messages, live or from a file, and rendered
//! a buffer at a time.

use std::f32::consts::FRAC_PI_2;
use std::sync::Arc;

use crate::bank::SoundBank;
use crate::cores::Cores;
use crate::sampled::Interpolation;
use crate::effects::{balance, in_line, Chorus, Params, Reverb, Variation, CHORUS_OFF, NO_PARAMS, DEFAULT_CHORUS, DEFAULT_LEVEL, DEFAULT_REVERB, REVERB_OFF, XG_BASEMENT, XG_CELESTE, XG_FLANGER, XG_STAGE, XG_SYMPHONIC, XG_TUNNEL, XG_WHITE_ROOM};
use crate::output;
use crate::patch::Patch;
use crate::smf::Message;
use crate::voice::{Controls, Voice, BLOCK};
use crate::drums::Drum;
use crate::{drums, gm, patch, MAX_POLYPHONY, POLYPHONY};

/// The lowest and highest sample rates the synthesizer runs at; others
/// are clamped to them.
pub const MIN_RATE: u32 = 8_000;
pub const MAX_RATE: u32 = 192_000;

/// The most frames the cores render the voices for at once: whole blocks.
const WIDE: usize = 16 * BLOCK;
/// Fewer voices than this, or frames, aren't worth waking a core for.
const SHARE_VOICES: usize = 4;
const SHARE_FRAMES: usize = 4 * BLOCK;

/// One voice's frames as a core rendered them, and what mixing them needs.
#[derive(Clone)]
struct Lane {
    sound: [f32; WIDE],
    /// Blocks rendered: fewer than asked for a voice that ended.
    blocks: usize,
    gains: Gains,
}

impl Default for Lane {
    fn default() -> Lane {
        Lane { sound: [0.0; WIDE], blocks: 0, gains: Gains::default() }
    }
}

/// Where a voice goes in the mix.
#[derive(Clone, Copy, Default)]
struct Gains {
    left: f32,
    right: f32,
    chorus: f32,
    reverb: f32,
    variation: f32,
    /// Its part has XG's variation inserted: its dry sound goes there.
    insert: bool,
}

/// A block of the mix: the voices dry, and what each effect is sent.
struct Buses {
    dry: [[f32; BLOCK]; 2],
    chorus: [f32; BLOCK],
    reverb: [f32; BLOCK],
    variation: [f32; BLOCK],
    /// The dry sound of the part XG's variation is inserted on.
    insert: [[f32; BLOCK]; 2],
}

impl Buses {
    fn new() -> Buses {
        Buses { dry: [[0.0; BLOCK]; 2], chorus: [0.0; BLOCK], reverb: [0.0; BLOCK], variation: [0.0; BLOCK], insert: [[0.0; BLOCK]; 2] }
    }

    /// Adds one voice's block, and says its peak. The voices are mixed into
    /// whole blocks (of which the frames asked for are used), so that the
    /// processor takes several frames at a time.
    #[inline(always)]
    fn add(&mut self, one: &[f32; BLOCK], g: &Gains) -> f32 {
        let dry = if g.insert { &mut self.insert } else { &mut self.dry };
        for i in 0..BLOCK {
            let s = one[i];
            dry[0][i] += s * g.left;
            dry[1][i] += s * g.right;
            self.chorus[i] += s * g.chorus;
            self.reverb[i] += s * g.reverb;
            self.variation[i] += s * g.variation;
        }
        let mut peaks = [0f32; 4];
        for four in one.chunks_exact(4) {
            for (p, s) in peaks.iter_mut().zip(four) {
                *p = p.max(s.abs());
            }
        }
        peaks[0].max(peaks[1]).max(peaks[2].max(peaks[3]))
    }
}

/// What the channels make of a voice: its gains, `panned` being the last
/// pan's (most voices stand where the one before did).
#[inline(always)]
fn gains(v: &Voice, c: &Channel, muted: bool, drum_pan: &[f32; 128], panned: &mut (f32, f32, f32)) -> Gains {
    let mute = if muted { 0.0 } else { 1.0 };
    let level = if v.is_sampled() { SAMPLED_LEVEL } else { 1.0 };
    let gain = match v.level_curves() {
        None => c.volume * c.volume * c.expression * c.expression * 0.25 * mute * level,
        Some((volume, expression)) => c.volume.powf(volume) * c.expression.powf(expression) * 0.25 * mute * level,
    };
    let key_pan = if c.drums { drum_pan[usize::from(v.key & 127)] } else { 0.0 };
    let pan = (c.pan + v.own_pan() + key_pan).clamp(-1.0, 1.0);
    if pan != panned.0 {
        let angle = (pan + 1.0) * 0.5 * FRAC_PI_2;
        *panned = (pan, angle.cos(), angle.sin());
    }
    Gains {
        left: panned.1 * gain,
        right: panned.2 * gain,
        chorus: (c.chorus + v.own_chorus()).min(1.0) * gain * v.sends[1],
        reverb: (c.reverb + v.own_reverb()).min(1.0) * gain * v.sends[0],
        variation: c.variation * gain * v.sends[2],
        insert: c.inserted,
    }
}

/// A synthesized drum with its XG drum setup's key: pitch, level, pan and
/// alternate group. (A sound bank's drums take only the sends.)
fn xg_drum(drum: &mut Drum, k: &DrumKey) {
    if k.coarse != 0 || k.fine != 0 {
        let p = 2f32.powf((f32::from(k.coarse) + f32::from(k.fine) / 100.0) / 12.0);
        drum.tone *= p;
        drum.tone_end *= p;
        drum.metal_freq *= p;
        drum.noise_cut = (drum.noise_cut * p).min(18_000.0);
    }
    if let Some(level) = k.level {
        // 100 the kit's own (XG's defaults differ by key; not known here).
        drum.gain *= f32::from(level) / 100.0;
    }
    if let Some(pan) = k.pan {
        drum.pan = pan;
    }
    if let Some(group) = k.group {
        drum.choke = group;
    }
    // XG's filter (its noise's, here) and decay rate, each step a sixteenth of an octave (Neumetik's scale, not measured): a higher
    // rate a shorter decay.
    if k.cutoff != 0 {
        drum.noise_cut = (drum.noise_cut * 2f32.powf(f32::from(k.cutoff) / 16.0)).clamp(20.0, 18_000.0);
    }
    if k.resonance != 0 {
        drum.noise_reso = (drum.noise_reso + f32::from(k.resonance) / 80.0).clamp(0.0, 0.9);
    }
    if k.decay != 0 {
        let f = 2f32.powf(-f32::from(k.decay) / 16.0);
        drum.tone_decay *= f;
        drum.noise_decay *= f;
        drum.metal_decay *= f;
    }
}

/// XG's default variation effect: a delay.
const DEFAULT_VARIATION: u8 = 5;

/// A sound bank's voices against Neumetik's own: the level that puts a
/// General MIDI SoundFont's instruments about as loud as Neumetik's.
const SAMPLED_LEVEL: f32 = 2.0;

#[derive(Clone, Copy)]
pub(crate) struct Channel {
    /// The bank the instrument is looked up in: Bank Select MSB, or in
    /// XG mode what MSB and LSB make of it ([`Mode::bank`]).
    bank: u8,
    msb: u8,
    lsb: u8,
    variation: f32,
    program: u8,
    patch: &'static Patch,
    drums: bool,
    kit: u8,
    /// XG: the drum setup (0 or 1) a drum part's keys are set by.
    setup: u8,
    /// XG: the variation effect is inserted on this part.
    inserted: bool,
    volume: f32,
    expression: f32,
    pan: f32,
    modulation: f32,
    bend: f32,
    bend_range: f32,
    tuning: f32,
    /// XG: master tune and transpose, in semitones, for every part.
    fine: f32,
    /// XG: this part's note shift in semitones (melodic parts) and the notes it plays (its limits).
    shift: i8,
    low: u8,
    high: u8,
    sustain: bool,
    reverb: f32,
    chorus: f32,
    brightness: f32,
    resonance: f32,
    /// The sound controllers' octaves on the envelope's times: CC 73
    /// attack, 75 decay, 72 release (64 none, an octave each 16).
    attack: f32,
    decay: f32,
    release: f32,
    /// The RPN being set (CC 101, 100), or none.
    rpn: Option<(u8, u8)>,
}

impl Channel {
    fn new(drums: bool) -> Channel {
        Channel {
            bank: 0,
            msb: 0,
            lsb: 0,
            variation: 0.0,
            program: 0,
            patch: &gm::GM[0],
            drums,
            kit: 0,
            setup: 0,
            inserted: false,
            volume: 100.0 / 127.0,
            expression: 1.0,
            pan: 0.0,
            modulation: 0.0,
            bend: 0.0,
            bend_range: 2.0,
            tuning: 0.0,
            fine: 0.0,
            shift: 0,
            low: 0,
            high: 127,
            sustain: false,
            reverb: 40.0 / 127.0,
            chorus: 0.0,
            brightness: 0.0,
            resonance: 0.0,
            attack: 0.0,
            decay: 0.0,
            release: 0.0,
            rpn: None,
        }
    }

    /// Reset All Controllers (CC 121), as GM says.
    fn reset_controllers(&mut self) {
        self.expression = 1.0;
        self.modulation = 0.0;
        self.bend = 0.0;
        self.sustain = false;
        self.rpn = None;
    }

    fn controls(&self) -> Controls {
        Controls { bend: self.bend * self.bend_range + self.tuning + self.fine, modulation: self.modulation, brightness: self.brightness, resonance: self.resonance, attack: self.attack, decay: self.decay, release: self.release }
    }
}

/// What the channels are set to: everything a MIDI file changes but its
/// notes. Kept apart from the voices so a player can work out where a
/// file stands at any moment (to seek, or to loop) without sounding it.
#[derive(Clone, Copy)]
pub(crate) struct State {
    channels: [Channel; 16],
    mode: Mode,
    master: f32,
    /// XG's master tune and transpose, in semitones.
    xg_tune: f32,
    xg_transpose: f32,
    /// XG's variation effect: its type (the MSB of the XG type number).
    variation_type: u8,
    /// The rest of XG's effect settings.
    xg: XgEffects,
    /// XG's two drum setups: each drum key's own settings.
    drum_setups: [[DrumKey; 128]; 2],
    /// The reverb's and chorus's types (GS's numbers, `REVERB_TYPES` and
    /// `CHORUS_TYPES`) and levels (0 to 1).
    reverb: (u8, f32),
    chorus: (u8, f32),
}

/// XG's effect settings past the three types (02 01 xx).
#[derive(Clone, Copy, PartialEq, Debug)]
pub(crate) struct XgEffects {
    /// The variation type's LSB (its type is [`State::variation_type`]).
    variation_lsb: u8,
    /// The variation's return, 1 as it always was (XG's 64, 0 dB).
    variation_return: f32,
    /// What the variation sends on to the reverb and the chorus, and the
    /// chorus to the reverb, 0 to 1.
    variation_to_reverb: f32,
    variation_to_chorus: f32,
    chorus_to_reverb: f32,
    /// XG's variation connection: inserted (on `variation_part`, when a
    /// part 0 to 15) or, as Neumetik has always played it, a send.
    insertion: bool,
    variation_part: u8,
    /// Each block's parameters as a song set them (02 01 02 to 15, 22 to 35, 42 to 55 and 70 to 75; `effects::Params`), dropped
    /// when its type changes, and its pan (02 01 0D, 2D, 57; 64 the middle).
    reverb_params: Params,
    chorus_params: Params,
    variation_params: Params,
    pans: [u8; 3],
}

impl XgEffects {
    const fn new() -> XgEffects {
        XgEffects {
            variation_lsb: 0,
            variation_return: 1.0,
            variation_to_reverb: 0.0,
            variation_to_chorus: 0.0,
            chorus_to_reverb: 0.0,
            insertion: false,
            variation_part: 127,
            reverb_params: NO_PARAMS,
            chorus_params: NO_PARAMS,
            variation_params: NO_PARAMS,
            pans: [64; 3],
        }
    }

    /// The part the variation is inserted on, if any.
    fn inserted_part(&self) -> Option<usize> {
        (self.insertion && self.variation_part < 16).then_some(usize::from(self.variation_part))
    }
}

/// One drum key's settings in an XG drum setup (30 or 31 rr pp); as it
/// starts, the kit's own.
#[derive(Clone, Copy, PartialEq, Debug)]
pub(crate) struct DrumKey {
    /// Semitones and cents from the kit's pitch.
    coarse: i8,
    fine: i8,
    /// Level, pan (-1 to 1) and alternate group, when set; else the kit's.
    level: Option<u8>,
    pan: Option<f32>,
    group: Option<u8>,
    /// Its reverb, chorus and variation sends, 0 to 1 of the part's.
    sends: [f32; 3],
    /// Whether it plays at all (receive note on).
    note_on: bool,
    /// Receive note off (a note off ends it) and key assign (`true` single: the same key again ends the last), when set; else
    /// Neumetik's drums play out and overlap, as they always have.
    note_off: Option<bool>,
    single: Option<bool>,
    /// The filter's cutoff and resonance and the decay (XG's EG decay 1), -64 to +63 from the kit's.
    cutoff: i8,
    resonance: i8,
    decay: i8,
}

impl DrumKey {
    const KIT: DrumKey = DrumKey { coarse: 0, fine: 0, level: None, pan: None, group: None, sends: [1.0; 3], note_on: true, note_off: None, single: None, cutoff: 0, resonance: 0, decay: 0 };
}

/// Which family of instruments the file talks to, set by its reset.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub(crate) enum Mode {
    /// General MIDI (or nothing said yet).
    Gm,
    /// Roland GS: bank 127 is a GS bank, not XG's drums.
    Gs,
    /// Yamaha XG: Bank Select is MSB and LSB, 127 and 126 are drum kits,
    /// 64 the sound effects, and CC 94 sends to the variation effect.
    Xg,
}

impl Mode {
    /// The bank a Bank Select asks for, as a sound bank (a SoundFont
    /// keeps one bank number) knows it: in XG mode an MSB of 0 picks the
    /// variation by the LSB, and MSB 64 (SFX) stays 64.
    fn bank(self, msb: u8, lsb: u8) -> u8 {
        match self {
            Mode::Xg if msb == 0 => lsb,
            _ => msb,
        }
    }

    /// Neumetik's own banks: XG's variations aren't Neumetik's, so they
    /// play the capital tone, but the classic banks stay.
    fn builtin_bank(self, msb: u8) -> u8 {
        match self {
            Mode::Xg if !(80..=82).contains(&msb) => 0,
            _ => msb,
        }
    }
}

/// What a message asks of the voices, once the channels have taken it.
enum Effect {
    None,
    NoteOn(usize, u8, u8),
    NoteOff(usize, u8),
    /// The pedal let up: release what it held.
    PedalUp(usize),
    /// All Sound Off (CC 120).
    Cut(usize),
    /// All Notes Off and the modes that imply it (CC 123 to 127).
    Release(usize),
    /// A GM or GS reset: let everything go.
    ReleaseAll,
}

impl State {
    pub(crate) fn new() -> State {
        State { channels: std::array::from_fn(|i| Channel::new(i == 9)), mode: Mode::Gm, master: 1.0, xg_tune: 0.0, xg_transpose: 0.0, variation_type: DEFAULT_VARIATION, xg: XgEffects::new(), drum_setups: [[DrumKey::KIT; 128]; 2], reverb: (DEFAULT_REVERB, DEFAULT_LEVEL), chorus: (DEFAULT_CHORUS, DEFAULT_LEVEL) }
    }

    /// Marks the part XG's variation is inserted on.
    fn mark_inserted(&mut self) {
        let part = self.xg.inserted_part();
        for (i, c) in self.channels.iter_mut().enumerate() {
            c.inserted = part == Some(i);
        }
    }

    /// A drum key's XG setup, on a drum part in XG mode.
    fn drum_key(&self, ch: usize, key: u8) -> Option<&DrumKey> {
        let c = &self.channels[ch];
        (self.mode == Mode::Xg && c.drums).then(|| &self.drum_setups[usize::from(c.setup & 1)][usize::from(key & 127)])
    }

    fn apply_fine(&mut self) {
        let fine = self.xg_tune + self.xg_transpose;
        for c in &mut self.channels {
            c.fine = fine;
        }
    }

    fn reset(&mut self, mode: Mode) {
        *self = State::new();
        self.mode = mode;
        if mode == Mode::Xg {
            self.channels[9].msb = 127;
            self.channels[9].bank = 127;
        }
    }

    /// Takes a message into the channels; says what it asks of the voices.
    fn apply(&mut self, message: &Message) -> Effect {
        match message {
            Message::Channel(status, a, b) => self.channel(*status, *a, *b),
            Message::SysEx(data) => self.sysex(data),
        }
    }

    /// A message for where a file stands, never its notes: for seeking.
    pub(crate) fn chase(&mut self, message: &Message) {
        if let Message::Channel(status, _, _) = message {
            if matches!(status & 0xf0, 0x80 | 0x90) {
                return;
            }
        }
        let _ = self.apply(message);
    }

    /// What a channel plays: whether it's a drum part, its bank and its
    /// program.
    pub(crate) fn instrument(&self, ch: usize) -> (bool, u8, u8) {
        let c = &self.channels[ch & 15];
        (c.drums, c.bank, c.program)
    }

    /// A key after XG's note shift (melodic parts only).
    fn shifted(&self, ch: usize, key: u8) -> u8 {
        let c = &self.channels[ch];
        if c.drums || c.shift == 0 {
            key
        } else {
            (i32::from(key) + i32::from(c.shift)).clamp(0, 127) as u8
        }
    }

    fn channel(&mut self, status: u8, a: u8, b: u8) -> Effect {
        let ch = usize::from(status & 0x0f);
        let (a, b) = (a & 0x7f, b & 0x7f);
        match status & 0xf0 {
            0x80 => Effect::NoteOff(ch, self.shifted(ch, a)),
            0x90 if b == 0 => Effect::NoteOff(ch, self.shifted(ch, a)),
            0x90 if (self.channels[ch].low..=self.channels[ch].high).contains(&a) => Effect::NoteOn(ch, self.shifted(ch, a), b),
            0x90 => Effect::None,
            0xb0 => self.control(ch, a, b),
            0xc0 => {
                self.program(ch, a);
                Effect::None
            }
            0xe0 => {
                let raw = (i32::from(b) << 7 | i32::from(a)) - 8192;
                self.channels[ch].bend = raw as f32 / 8192.0;
                Effect::None
            }
            _ => Effect::None,
        }
    }

    fn sysex(&mut self, d: &[u8]) -> Effect {
        match d {
            // GM System On (and GM2's).
            [0x7e, _, 0x09, 0x01 | 0x03, ..] => {
                self.reset(Mode::Gm);
                Effect::ReleaseAll
            }
            // Master volume.
            [0x7f, _, 0x04, 0x01, _, msb, ..] => {
                self.master = f32::from(*msb) / 127.0;
                Effect::None
            }
            // Roland GS: a data set to the Sound Canvas.
            [0x41, _, 0x42, 0x12, 0x40, 0x00, 0x7f, 0x00, ..] => {
                self.reset(Mode::Gs);
                Effect::ReleaseAll
            }
            // GS's reverb and chorus: macro (type) and level.
            [0x41, _, 0x42, 0x12, 0x40, 0x01, addr @ (0x30 | 0x33 | 0x38 | 0x3a), v, ..] => {
                match addr {
                    0x30 => self.reverb.0 = (*v).min(7),
                    0x33 => self.reverb.1 = f32::from(*v & 0x7f) / 127.0,
                    0x38 => self.chorus.0 = (*v).min(7),
                    _ => self.chorus.1 = f32::from(*v & 0x7f) / 127.0,
                }
                Effect::None
            }
            // Yamaha XG: a parameter change to the XG model (4C).
            [0x43, dev, 0x4c, a, b, c, data @ ..] if dev & 0xf0 == 0x10 && !data.is_empty() => return self.xg(*a, *b, *c, data),
            // Use For Rhythm Part: parts 1 to 9 at 1 to 9, part 10 at 0,
            // 11 to 16 at A to F.
            [0x41, _, 0x42, 0x12, 0x40, addr, 0x15, map, ..] if addr & 0xf0 == 0x10 => {
                let part = usize::from(addr & 0x0f);
                let ch = match part {
                    0 => 9,
                    1..=9 => part - 1,
                    _ => part,
                };
                self.channels[ch].drums = *map != 0;
                Effect::None
            }
            _ => Effect::None,
        }
    }

    fn program(&mut self, ch: usize, program: u8) {
        let mode = self.mode;
        let c = &mut self.channels[ch];
        c.program = program;
        c.bank = mode.bank(c.msb, c.lsb);
        match mode {
            // XG: the Bank Select says whether it's a kit, and says it
            // again whenever it changes.
            Mode::Xg => c.drums = matches!(c.msb, 126 | 127),
            Mode::Gm if c.msb == 127 => c.drums = true,
            _ => {}
        }
        if c.drums {
            // XG's 126 is the sound effect kits: Neumetik's SFX kit.
            c.kit = if mode == Mode::Xg && c.msb == 126 { 56 } else { drums::kit_for(program) };
        } else {
            c.patch = patch(mode.builtin_bank(c.msb), program);
        }
    }

    /// XG Parameter Change (address `a b c`, the XG model's).
    fn xg(&mut self, a: u8, b: u8, c: u8, data: &[u8]) -> Effect {
        let v = data[0];
        match (a, b, c) {
            // XG System On, and All Parameter Reset.
            (0x00, 0x00, 0x7e | 0x7f) => {
                self.reset(Mode::Xg);
                return Effect::ReleaseAll;
            }
            // Master tune: four bytes, a nibble each, 0x400 the middle, in tenths of a cent (-102.4 to +102.3).
            (0x00, 0x00, 0x00) if data.len() >= 4 => {
                let n = data[..4].iter().fold(0i32, |n, &d| n << 4 | i32::from(d & 15));
                self.xg_tune = (n - 0x400) as f32 / 1000.0;
                self.apply_fine();
            }
            // Master volume.
            (0x00, 0x00, 0x04) => self.master = f32::from(v) / 127.0,
            // Drum Setup Reset: setup 1 or 2 back to the kit's own.
            (0x00, 0x00, 0x7d) if v < 2 => self.drum_setups[usize::from(v)] = [DrumKey::KIT; 128],
            // A drum setup's key (13 to 91 on Yamaha's): its own settings.
            (0x30 | 0x31, key, p) if key < 128 => {
                let k = &mut self.drum_setups[usize::from(a - 0x30)][usize::from(key)];
                let send = f32::from(v & 0x7f) / 127.0;
                match p {
                    0x00 => k.coarse = (i16::from(v & 0x7f) - 64) as i8,
                    0x01 => k.fine = (i16::from(v & 0x7f) - 64) as i8,
                    0x02 => k.level = Some(v & 0x7f),
                    0x03 => k.group = Some(v & 0x7f),
                    // 0 is random in XG: take it as the kit's own.
                    0x04 => k.pan = (v != 0).then(|| (f32::from(v & 0x7f) - 64.0) / 63.0),
                    0x05 => k.sends[0] = send,
                    0x06 => k.sends[1] = send,
                    0x07 => k.sends[2] = send,
                    0x08 => k.single = Some(v == 0),
                    0x09 => k.note_off = Some(v != 0),
                    0x0a => k.note_on = v != 0,
                    0x0b => k.cutoff = (i16::from(v & 0x7f) - 64) as i8,
                    0x0c => k.resonance = (i16::from(v & 0x7f) - 64) as i8,
                    0x0e => k.decay = (i16::from(v & 0x7f) - 64) as i8,
                    // The attack (0D: Neumetik's drums start at once) and the second decay (0F) are not read.
                    _ => {}
                }
            }
            // Transpose: 0x28 to 0x58, 0x40 none, in semitones.
            (0x00, 0x00, 0x06) => {
                self.xg_transpose = (f32::from(v) - 64.0).clamp(-24.0, 24.0);
                self.apply_fine();
            }
            // Variation effect type (MSB, then LSB); its parameters go back to the type's own.
            (0x02, 0x01, 0x40) => {
                self.variation_type = v;
                self.xg.variation_lsb = data.get(1).copied().unwrap_or(0);
                self.xg.variation_params = NO_PARAMS;
            }
            (0x02, 0x01, 0x41) => {
                self.xg.variation_lsb = v;
                self.xg.variation_params = NO_PARAMS;
            }
            // Variation parameters 1 to 10: two bytes each (MSB at the even address, LSB at the odd), 11 to 16 one.
            (0x02, 0x01, a @ 0x42..=0x55) => {
                let slot = &mut self.xg.variation_params[usize::from(a - 0x42) / 2];
                let old = slot.unwrap_or(0);
                *slot = Some(if (a - 0x42) % 2 == 0 {
                    match data.get(1) {
                        Some(&lsb) if lsb < 0x80 => u16::from(v & 0x7f) << 7 | u16::from(lsb),
                        _ => u16::from(v & 0x7f) << 7 | (old & 0x7f),
                    }
                } else {
                    (old & !0x7f) | u16::from(v & 0x7f)
                });
            }
            (0x02, 0x01, a @ 0x70..=0x75) => self.xg.variation_params[usize::from(a - 0x70) + 10] = Some(u16::from(v & 0x7f)),
            (0x02, 0x01, 0x57) => self.xg.pans[2] = v & 0x7f,
            // Reverb parameters 1 to 10 and 11 to 16, and its pan.
            (0x02, 0x01, a @ (0x02..=0x0b | 0x10..=0x15)) => {
                let i = if a < 0x10 { a - 0x02 } else { a - 0x10 + 10 };
                self.xg.reverb_params[usize::from(i)] = Some(u16::from(v & 0x7f));
            }
            (0x02, 0x01, 0x0d) => self.xg.pans[0] = v & 0x7f,
            // Chorus parameters 1 to 10 and 11 to 16, and its pan.
            (0x02, 0x01, a @ (0x22..=0x2b | 0x30..=0x35)) => {
                let i = if a < 0x30 { a - 0x22 } else { a - 0x30 + 10 };
                self.xg.chorus_params[usize::from(i)] = Some(u16::from(v & 0x7f));
            }
            (0x02, 0x01, 0x2d) => self.xg.pans[1] = v & 0x7f,
            // Its return (64 is 0 dB, 127 about +6), sends and connection.
            (0x02, 0x01, 0x56) => self.xg.variation_return = f32::from(v & 0x7f) / 64.0,
            (0x02, 0x01, 0x58) => self.xg.variation_to_reverb = f32::from(v & 0x7f) / 127.0,
            (0x02, 0x01, 0x59) => self.xg.variation_to_chorus = f32::from(v & 0x7f) / 127.0,
            (0x02, 0x01, 0x5a) => {
                self.xg.insertion = v == 0;
                self.mark_inserted();
            }
            (0x02, 0x01, 0x5b) => {
                self.xg.variation_part = v;
                self.mark_inserted();
            }
            (0x02, 0x01, 0x2e) => self.xg.chorus_to_reverb = f32::from(v & 0x7f) / 127.0,
            // Reverb type (MSB, then LSB): GS's halls, rooms and plate where
            // they are the same, XG's stages and later rooms its own, and
            // "no effect" none; types XG hasn't are left as they are.
            (0x02, 0x01, 0x00) => {
                let lsb = data.get(1).copied().unwrap_or(0);
                let kind = match v {
                    0x00 => Some(REVERB_OFF),
                    0x01 => Some(if lsb == 0 { 3 } else { 4 }),
                    0x02 => Some(lsb.min(2)),
                    0x03 => Some(XG_STAGE + lsb.min(1)),
                    0x04 => Some(5),
                    0x10 => Some(XG_WHITE_ROOM),
                    0x11 | 0x12 => Some(XG_TUNNEL),
                    0x13 => Some(XG_BASEMENT),
                    _ => None,
                };
                if let Some(kind) = kind {
                    self.reverb.0 = kind;
                    self.xg.reverb_params = NO_PARAMS;
                }
            }
            (0x02, 0x01, 0x0c) => self.reverb.1 = f32::from(v & 0x7f) / 127.0,
            // Chorus type: chorus (1 to 3 GS's, 4 at LSB 8), celeste,
            // flanger, symphonic, or none.
            (0x02, 0x01, 0x20) => {
                let lsb = data.get(1).copied().unwrap_or(0);
                let kind = match (v, lsb) {
                    (0x00, _) => Some(CHORUS_OFF),
                    (0x41, 8) => Some(3),
                    (0x41, l) => Some(l.min(2)),
                    (0x42, 8) => Some(XG_CELESTE + 3),
                    (0x42, l) => Some(XG_CELESTE + l.min(2)),
                    (0x43, 8) => Some(XG_FLANGER + 2),
                    (0x43, l) => Some(XG_FLANGER + l.min(1)),
                    (0x44, _) => Some(XG_SYMPHONIC),
                    _ => None,
                };
                if let Some(kind) = kind {
                    self.chorus.0 = kind;
                    self.xg.chorus_params = NO_PARAMS;
                }
            }
            (0x02, 0x01, 0x2c) => self.chorus.1 = f32::from(v & 0x7f) / 127.0,
            // Multi part, one parameter each: only in XG mode.
            (0x08, part, p) if self.mode == Mode::Xg && part < 16 => {
                let ch = usize::from(part);
                let ch_c = &mut self.channels[ch];
                match p {
                    0x01 => ch_c.msb = v,
                    0x02 => ch_c.lsb = v,
                    0x03 => self.program(ch, v),
                    // Part mode: 0 is melodic, the rest drum kits (2 and 3
                    // drum setups 1 and 2; 1 takes setup 1 too).
                    0x07 => {
                        ch_c.drums = v != 0;
                        ch_c.setup = u8::from(v == 3);
                        ch_c.msb = if v != 0 { 127 } else { 0 };
                        let program = ch_c.program;
                        self.program(ch, program);
                    }
                    // Note shift: 0x28 to 0x58, 0x40 none, in semitones; the note limits.
                    0x08 => ch_c.shift = (i16::from(v) - 64).clamp(-24, 24) as i8,
                    0x0f => ch_c.low = v,
                    0x10 => ch_c.high = v,
                    0x0b => ch_c.volume = f32::from(v) / 127.0,
                    // Pan: 0 is random in XG; take it as the middle.
                    0x0e => ch_c.pan = if v == 0 { 0.0 } else { (f32::from(v) - 64.0) / 63.0 },
                    0x12 => ch_c.chorus = f32::from(v) / 127.0,
                    0x13 => ch_c.reverb = f32::from(v) / 127.0,
                    0x14 => ch_c.variation = f32::from(v) / 127.0,
                    // 15 to 17 are the vibrato's rate, depth and delay (not read).
                    0x18 => ch_c.brightness = (f32::from(v) - 64.0) / 64.0 * 2.0,
                    0x19 => ch_c.resonance = ((f32::from(v) - 64.0) / 64.0 * 0.5).max(0.0),
                    _ => {}
                }
            }
            _ => {}
        }
        Effect::None
    }

    fn control(&mut self, ch: usize, cc: u8, value: u8) -> Effect {
        let v = f32::from(value) / 127.0;
        let mode = self.mode;
        let c = &mut self.channels[ch];
        match cc {
            0 => {
                c.msb = value;
                c.bank = mode.bank(c.msb, c.lsb);
            }
            32 => {
                c.lsb = value;
                c.bank = mode.bank(c.msb, c.lsb);
            }
            1 => c.modulation = v,
            6 => match c.rpn {
                Some((0, 0)) => c.bend_range = f32::from(value),
                Some((0, 2)) => c.tuning = f32::from(value) - 64.0,
                _ => {}
            },
            38 => {
                if c.rpn == Some((0, 1)) {
                    c.tuning = c.tuning.trunc() + (f32::from(value) - 64.0) / 64.0;
                }
            }
            7 => c.volume = v,
            10 => c.pan = (f32::from(value) - 64.0) / 63.0,
            11 => c.expression = v,
            64 => {
                c.sustain = value >= 64;
                if !c.sustain {
                    return Effect::PedalUp(ch);
                }
            }
            71 => c.resonance = ((f32::from(value) - 64.0) / 64.0 * 0.5).max(0.0),
            74 => c.brightness = (f32::from(value) - 64.0) / 64.0 * 2.0,
            72 => c.release = (f32::from(value) - 64.0) / 16.0,
            73 => c.attack = (f32::from(value) - 64.0) / 16.0,
            75 => c.decay = (f32::from(value) - 64.0) / 16.0,
            91 => c.reverb = v,
            93 => c.chorus = v,
            94 => c.variation = v,
            // An NRPN: what follows isn't for an RPN.
            98 | 99 => c.rpn = None,
            100 => c.rpn = Some((c.rpn.map_or(127, |r| r.0), value)),
            101 => c.rpn = Some((value, c.rpn.map_or(127, |r| r.1))),
            120 => return Effect::Cut(ch),
            121 => c.reset_controllers(),
            123..=127 => return Effect::Release(ch),
            _ => {}
        }
        Effect::None
    }
}

/// One sounding voice, as [`Synth::sounding`] tells it.
#[derive(Clone, Copy, Debug)]
pub struct VoiceView {
    /// Which of the synthesizer's voices it is.
    pub slot: usize,
    pub channel: u8,
    pub key: u8,
    /// How loud it is now: its envelope times its velocity, about 0 to 1.
    pub level: f32,
    /// Its key is up (it may still ring).
    pub released: bool,
    /// Counts up with each note: a later note has a higher number.
    pub started: u64,
}

/// The synthesizer. Play it live with [`note_on`](Synth::note_on) and the
/// rest, or feed it a MIDI file's messages; call
/// [`render`](Synth::render) (or [`render_interleaved`](Synth::render_interleaved),
/// [`render_i16`](Synth::render_i16)) for every buffer of sound.
///
/// Channels count from 0: channel 9 (MIDI's channel 10) is the drums.
/// Out-of-range channels, keys and values are ignored or clamped, never a
/// panic. Nothing allocates after [`Synth::new`].
pub struct Synth {
    state: State,
    voices: Vec<Voice>,
    clock: u64,
    /// `clock` as it was when voices were last rendered: one started since has no level yet.
    rendered: u64,
    rate: u32,
    chorus: Chorus,
    reverb: Reverb,
    variation: Variation,
    muted: [bool; 16],
    /// The player's volume, now and where a fade is taking it, a step a
    /// frame.
    volume: f32,
    fade_to: f32,
    fade_step: f32,
    /// Each channel's peak since [`Synth::take_levels`], dry (before the
    /// effects and the player's volume), for meters.
    levels: [f32; 16],
    /// A pan added to each drum key on the drum channel, and each key's peak
    /// since [`Synth::take_drum_levels`]: a drum machine's pads.
    drum_pan: [f32; 128],
    drum_levels: [f32; 128],
    /// The SoundFont or DLS bank it plays through, if any.
    bank: Option<Arc<SoundBank>>,
    /// Voices taken from a sounding note since [`Synth::take_stolen`].
    stolen: u32,
    /// How a sound bank's samples are read between points.
    interpolation: Interpolation,
    /// The threads the voices are shared with, and a lane a voice for them.
    cores: Option<Arc<Cores>>,
    lanes: Vec<Lane>,
}

impl Synth {
    /// A synthesizer at `sample_rate` frames a second (clamped to
    /// [`MIN_RATE`]..=[`MAX_RATE`]). This allocates its voices and effects,
    /// about 2.4 MB at 48 kHz, once.
    pub fn new(sample_rate: u32) -> Synth {
        Synth::with_polyphony(sample_rate, POLYPHONY)
    }

    /// Like [`Synth::new`] with `voices` voices (1 to [`MAX_POLYPHONY`]).
    /// A player who never holds more than a few notes saves the memory of
    /// the rest, and a pad's long releases can never pile up past the cap:
    /// a note past it takes the quietest voice, a released one first.
    pub fn with_polyphony(sample_rate: u32, voices: usize) -> Synth {
        let rate = sample_rate.clamp(MIN_RATE, MAX_RATE);
        let r = rate as f32;
        Synth {
            state: State::new(),
            voices: (0..voices.clamp(1, MAX_POLYPHONY)).map(|i| Voice::new(r, i as u32 + 1)).collect(),
            clock: 0,
            rendered: 0,
            rate,
            chorus: Chorus::new(r),
            reverb: Reverb::new(r),
            variation: Variation::new(r),
            muted: [false; 16],
            volume: 1.0,
            fade_to: 1.0,
            fade_step: 0.0,
            levels: [0.0; 16],
            drum_pan: [0.0; 128],
            drum_levels: [0.0; 128],
            bank: None,
            stolen: 0,
            interpolation: Interpolation::Linear,
            cores: None,
            lanes: vec![Lane::default(); voices.clamp(1, MAX_POLYPHONY)],
        }
    }

    /// Changes how many voices it has (1 to [`MAX_POLYPHONY`]), for a
    /// host that can afford more or wants fewer. Allocates: before playing,
    /// never from the audio callback. Voices past the new count stop.
    pub fn set_polyphony(&mut self, voices: usize) {
        let n = voices.clamp(1, MAX_POLYPHONY);
        let r = self.rate as f32;
        self.voices.truncate(n);
        self.voices.extend((self.voices.len()..n).map(|i| Voice::new(r, i as u32 + 1)));
        self.lanes.resize(n, Lane::default());
    }

    /// Plays through a SoundFont or DLS bank ([`SoundBank`]), or with
    /// `None`, Neumetik's own instruments again. What the bank hasn't
    /// (an instrument, a kit, a bank of Neumetik's classics) Neumetik
    /// plays itself, so nothing goes silent. Notes sounding from the bank
    /// that was set stop at once.
    pub fn set_sound_bank(&mut self, bank: Option<Arc<SoundBank>>) {
        for v in self.voices.iter_mut().filter(|v| v.is_sampled()) {
            v.active = false;
        }
        self.bank = bank;
    }

    /// The sound bank it plays through, if any.
    pub fn sound_bank(&self) -> Option<&Arc<SoundBank>> {
        self.bank.as_ref()
    }

    /// The sample rate it runs at.
    pub fn sample_rate(&self) -> u32 {
        self.rate
    }

    /// Starts a note. A velocity of 0 is a note off, as in MIDI.
    pub fn note_on(&mut self, channel: u8, key: u8, velocity: u8) {
        if channel < 16 {
            self.message(&Message::Channel(0x90 | channel, key, velocity));
        }
    }

    /// Ends a note (it rings on while the sustain pedal is down).
    pub fn note_off(&mut self, channel: u8, key: u8) {
        if channel < 16 {
            self.message(&Message::Channel(0x80 | channel, key, 0));
        }
    }

    /// A control change: 0 bank select, 1 modulation, 7 volume, 10 pan,
    /// 11 expression, 64 sustain, 71 resonance, 72 release, 73 attack, 74
    /// brightness, 75 decay (the sound controllers: 64 none, each 16 an
    /// octave longer or shorter, on the notes that follow), 91 reverb,
    /// 93 chorus, 100/101 and 6/38 RPNs (bend range, tuning), 120 all sound
    /// off, 121 reset controllers, 123 all notes off.
    pub fn control_change(&mut self, channel: u8, controller: u8, value: u8) {
        if channel < 16 {
            self.message(&Message::Channel(0xb0 | channel, controller, value));
        }
    }

    /// Picks the instrument a channel plays from its bank (CC 0).
    pub fn program_change(&mut self, channel: u8, program: u8) {
        if channel < 16 {
            self.message(&Message::Channel(0xc0 | channel, program, 0));
        }
    }

    /// Bank select and program change in one: bank 0 is General MIDI, 1 to
    /// 63 the GS variations, 80 to 82 the classic synth banks. On the drum
    /// channel the program picks the kit.
    pub fn set_instrument(&mut self, channel: u8, bank: u8, program: u8) {
        self.control_change(channel, 0, bank);
        self.program_change(channel, program);
    }

    /// Bends a channel's pitch: -8192 to 8191, 0 in tune; by default the
    /// whole range is two semitones each way (RPN 0 changes it).
    pub fn pitch_bend(&mut self, channel: u8, value: i16) {
        if channel < 16 {
            let raw = (i32::from(value).clamp(-8192, 8191) + 8192) as u16;
            self.message(&Message::Channel(0xe0 | channel, (raw & 0x7f) as u8, (raw >> 7) as u8));
        }
    }

    /// Raw MIDI bytes: one message or many, running status allowed, system
    /// exclusive from `F0` to `F7`. What it doesn't use it skips.
    pub fn send(&mut self, bytes: &[u8]) {
        let mut i = 0;
        let mut running = 0u8;
        while i < bytes.len() {
            let b = bytes[i];
            match b {
                0xf0 => {
                    let rest = &bytes[i + 1..];
                    let len = rest.iter().position(|&x| x == 0xf7).unwrap_or(rest.len());
                    self.send_sysex(&rest[..len]);
                    running = 0;
                    i += len + 2;
                    continue;
                }
                0xff => {
                    // System Reset.
                    self.reset();
                    running = 0;
                    i += 1;
                    continue;
                }
                0xf1..=0xfe => {
                    // System common and real-time messages: not for a synth.
                    i += match b {
                        0xf1 | 0xf3 => 2,
                        0xf2 => 3,
                        _ => 1,
                    };
                    if b < 0xf8 {
                        running = 0;
                    }
                    continue;
                }
                _ => {}
            }
            let status = if b >= 0x80 {
                i += 1;
                running = b;
                b
            } else if running != 0 {
                running
            } else {
                i += 1;
                continue;
            };
            let wants = if matches!(status & 0xf0, 0xc0 | 0xd0) { 1 } else { 2 };
            let mut d = [0u8; 2];
            for slot in d.iter_mut().take(wants) {
                match bytes.get(i) {
                    Some(&x) if x < 0x80 => {
                        *slot = x;
                        i += 1;
                    }
                    _ => return,
                }
            }
            self.message(&Message::Channel(status, d[0], d[1]));
        }
    }

    /// Lets every note go, as if every key were lifted and the pedal up.
    pub fn all_notes_off(&mut self) {
        for v in self.voices.iter_mut().filter(|v| v.active) {
            v.release();
        }
    }

    /// Silences everything at once, reverb and chorus left to fade.
    pub fn all_sound_off(&mut self) {
        for v in self.voices.iter_mut().filter(|v| v.active) {
            v.choke_now();
        }
    }

    /// Silent at once: every voice stopped without its fade and the
    /// reverb's, chorus's and variation's tails dropped. For a host's panic
    /// button or a tone generator's reset; [`all_sound_off`](Synth::all_sound_off)
    /// is the gentler one, without a click.
    pub fn silence(&mut self) {
        for v in &mut self.voices {
            v.active = false;
        }
        self.chorus.clear();
        self.reverb.clear();
        self.variation.clear();
    }

    /// What a channel plays now: its bank (as the Bank Select it took, for
    /// the mode it's in), program, and whether it's a drum part.
    pub fn program(&self, channel: u8) -> (u8, u8, bool) {
        let (drums, bank, program) = self.state.instrument(usize::from(channel & 15));
        (bank, program, drums)
    }

    /// Back to how it started: every channel's instrument and controllers
    /// as General MIDI resets them, and silence. Mutes, the volume and the
    /// reverb's and chorus's types and levels stay (a GM, GS or XG reset
    /// sent as a message puts those back too, as the standards say).
    pub fn reset(&mut self) {
        let (reverb, chorus) = (self.state.reverb, self.state.chorus);
        self.state = State::new();
        self.state.reverb = reverb;
        self.state.chorus = chorus;
        self.all_sound_off();
    }

    /// The reverb every voice sends to: `kind` one of
    /// [`REVERB_TYPES`](crate::REVERB_TYPES) (GS's reverb macro, 0 to 7;
    /// more is 7), `level` its return, 0 to 1 (GS's 0 to 127; 64 of 127 by
    /// default). A host's master effect; GS's and XG's messages set the
    /// same. Allocates nothing, so it may change while playing.
    pub fn set_reverb(&mut self, kind: u8, level: f32) {
        self.state.reverb = (kind.min(7), if level.is_finite() { level.clamp(0.0, 1.0) } else { DEFAULT_LEVEL });
    }

    /// How a sound bank's samples are read between their points (linear by
    /// default; cubic and sinc cost more: see [`Interpolation`]). Notes
    /// that start after it take it; the table the sinc reads is made the
    /// first time it is chosen here, so choose it off the audio thread.
    pub fn set_interpolation(&mut self, interpolation: Interpolation) {
        if interpolation == Interpolation::Sinc {
            crate::sampled::sinc_table();
        }
        self.interpolation = interpolation;
    }

    pub fn interpolation(&self) -> Interpolation {
        self.interpolation
    }

    /// The reverb's type and level, as [`set_reverb`](Synth::set_reverb);
    /// an XG type GS hasn't (a stage, White Room, Tunnel, Basement, none)
    /// is past 7.
    pub fn reverb(&self) -> (u8, f32) {
        self.state.reverb
    }

    /// The chorus every voice sends to: `kind` one of
    /// [`CHORUS_TYPES`](crate::CHORUS_TYPES) (GS's chorus macro, 0 to 7),
    /// `level` its return, 0 to 1; as [`set_reverb`](Synth::set_reverb).
    pub fn set_chorus(&mut self, kind: u8, level: f32) {
        self.state.chorus = (kind.min(7), if level.is_finite() { level.clamp(0.0, 1.0) } else { DEFAULT_LEVEL });
    }

    /// The chorus's type and level, as [`set_chorus`](Synth::set_chorus);
    /// an XG type GS hasn't (a celeste, flanger, symphonic, none) is past 7.
    pub fn chorus(&self) -> (u8, f32) {
        self.state.chorus
    }

    /// Mutes or unmutes a channel; its notes play on, unheard, so it comes
    /// back in time. For music in layers that come and go.
    pub fn set_channel_muted(&mut self, channel: u8, muted: bool) {
        if let Some(m) = self.muted.get_mut(usize::from(channel)) {
            *m = muted;
        }
    }

    pub fn channel_muted(&self, channel: u8) -> bool {
        self.muted.get(usize::from(channel)).copied().unwrap_or(false)
    }

    /// The overall volume, 0 to 1 (up to 4 for quiet music), at once.
    pub fn set_volume(&mut self, volume: f32) {
        let v = if volume.is_finite() { volume.clamp(0.0, 4.0) } else { 1.0 };
        self.volume = v;
        self.fade_to = v;
        self.fade_step = 0.0;
    }

    /// The volume now (partway through a fade, where it's got to).
    pub fn volume(&self) -> f32 {
        self.volume
    }

    /// Fades the volume to `volume` over `seconds`, smoothly.
    pub fn fade_to(&mut self, volume: f32, seconds: f32) {
        let v = if volume.is_finite() { volume.clamp(0.0, 4.0) } else { 1.0 };
        let frames = if seconds.is_finite() { seconds.max(0.0) * self.rate as f32 } else { 0.0 };
        if frames < 1.0 {
            self.set_volume(v);
        } else {
            self.fade_to = v;
            self.fade_step = (v - self.volume) / frames;
        }
    }

    /// Each channel's peak level since the last time they were taken
    /// (dry, as the channel's volume and pan leave it), and starts again.
    pub fn take_levels(&mut self) -> [f32; 16] {
        std::mem::take(&mut self.levels)
    }

    /// Sets a pan (-1 left to 1 right) added to one drum key on the drum
    /// channels, as a drum machine's pad pan.
    pub fn set_drum_pan(&mut self, key: u8, pan: f32) {
        self.drum_pan[usize::from(key & 127)] = pan.clamp(-1.0, 1.0);
    }

    /// Each drum key's peak since the last call, dry like [`Synth::take_levels`].
    pub fn take_drum_levels(&mut self) -> [f32; 128] {
        std::mem::replace(&mut self.drum_levels, [0.0; 128])
    }

    /// How many times a voice was taken from a note still sounding (every voice
    /// busy: the quietest released one, else the quietest) since the last
    /// call, and starts again. For a monitor: a count that keeps rising
    /// says the polyphony is too low for the music.
    pub fn take_stolen(&mut self) -> u32 {
        std::mem::take(&mut self.stolen)
    }

    /// Voices sounding now (at most [`POLYPHONY`], or the cap of [`Synth::with_polyphony`]).
    pub fn active_voices(&self) -> usize {
        self.voices.iter().filter(|v| v.active).count()
    }

    /// The sounding voices, each with the slot it is in (0 up to the
    /// polyphony, the same slot for as long as the note sounds), for a
    /// program that draws them. Allocates nothing.
    pub fn sounding(&self) -> impl Iterator<Item = VoiceView> + '_ {
        self.voices.iter().enumerate().filter(|(_, v)| v.active).map(|(slot, v)| VoiceView {
            slot,
            channel: v.channel,
            key: v.key,
            level: v.loudness(),
            released: v.released,
            started: v.started,
        })
    }

    /// The name of the instrument (or drum kit) a channel plays: the sound
    /// bank's, if it has it.
    pub fn instrument_name(&self, channel: u8) -> &str {
        let Some(c) = self.state.channels.get(usize::from(channel)) else { return "" };
        let (bank, program) = if c.drums { (0, c.program) } else { (c.bank, c.program) };
        if let Some(name) = self.bank.as_ref().and_then(|b| b.preset_name(c.drums, bank, program)) {
            return name;
        }
        if c.drums {
            drums::KITS.iter().find(|(p, _)| *p == c.kit).map_or("Standard", |(_, name)| name)
        } else {
            c.patch.name
        }
    }

    /// Roughly how much memory it holds, in bytes (not counting its sound
    /// bank's, which is shared: [`SoundBank::memory_bytes`]).
    pub fn memory_bytes(&self) -> usize {
        std::mem::size_of::<Synth>() + self.lanes.len() * std::mem::size_of::<Lane>() + self.voices.iter().map(Voice::memory_bytes).sum::<usize>() + self.chorus.memory_bytes() + self.reverb.memory_bytes() + self.variation.memory_bytes()
    }

    /// Shares the voices' rendering with `cores` (or, with `None`, no
    /// longer): the sound is the same, bit for bit. Allocates and frees
    /// nothing but the `Arc`'s count; keep a clone of `cores` where it may
    /// be dropped, since the last one stops its threads.
    pub fn set_cores(&mut self, cores: Option<Arc<Cores>>) {
        self.cores = cores;
    }

    /// Renders the next frames into `left` and `right` (the shorter's
    /// length).
    pub fn render(&mut self, left: &mut [f32], right: &mut [f32]) {
        let n = left.len().min(right.len());
        let mut done = 0;
        while done < n {
            let step = if self.shares(n - done) { (n - done).min(WIDE) } else { (n - done).min(BLOCK) };
            let (l, r) = (&mut left[done..done + step], &mut right[done..done + step]);
            if step > BLOCK {
                self.render_wide(l, r);
            } else {
                self.render_block(l, r);
            }
            done += step;
            self.rendered = self.clock;
        }
    }

    /// Renders interleaved stereo, left then right: `out.len() / 2` frames.
    pub fn render_interleaved(&mut self, out: &mut [f32]) {
        output::interleaved(out, |l, r| self.render(l, r));
    }

    /// Renders interleaved stereo as 16-bit samples, clipped at full scale.
    pub fn render_i16(&mut self, out: &mut [i16]) {
        output::interleaved_i16(out, |l, r| self.render(l, r));
    }

    pub(crate) fn message(&mut self, message: &Message) {
        let effect = self.state.apply(message);
        self.effect(effect);
    }

    pub(crate) fn send_sysex(&mut self, data: &[u8]) {
        let effect = self.state.sysex(data);
        self.effect(effect);
    }

    /// Sets the channels to `state`: where a file stands.
    pub(crate) fn set_state(&mut self, state: State) {
        self.state = state;
    }

    fn effect(&mut self, effect: Effect) {
        let voices = |ch: usize| move |v: &&mut Voice| v.active && usize::from(v.channel) == ch;
        match effect {
            Effect::None => {}
            Effect::NoteOn(ch, key, vel) => self.note_start(ch, key, vel),
            Effect::NoteOff(ch, key) => {
                let pedal = self.state.channels[ch].sustain;
                // An XG drum setup's key that receives note off: Neumetik's drum ends there.
                let ends = self.state.drum_key(ch, key).is_some_and(|k| k.note_off == Some(true));
                for v in self.voices.iter_mut().filter(voices(ch)).filter(|v| v.key == key && !v.released) {
                    if ends && v.is_drum() {
                        v.choke_now();
                    } else {
                        v.note_off(pedal);
                    }
                }
            }
            Effect::PedalUp(ch) => {
                for v in self.voices.iter_mut().filter(voices(ch)).filter(|v| v.sustained) {
                    v.release();
                }
            }
            Effect::Cut(ch) => {
                for v in self.voices.iter_mut().filter(voices(ch)) {
                    v.choke_now();
                }
            }
            Effect::Release(ch) => {
                for v in self.voices.iter_mut().filter(voices(ch)).filter(|v| !v.released) {
                    v.note_off(false);
                }
            }
            Effect::ReleaseAll => self.all_notes_off(),
        }
    }

    fn note_start(&mut self, ch: usize, key: u8, vel: u8) {
        self.clock += 1;
        let c = self.state.channels[ch];
        let setup = self.state.drum_key(ch, key).copied();
        if setup.is_some_and(|k| !k.note_on) {
            return;
        }
        if self.bank.as_ref().is_some_and(|b| b.has(c.drums, c.bank, c.program)) {
            self.sampled_start(ch, key, vel);
            if let Some(k) = setup {
                let clock = self.clock;
                for v in self.voices.iter_mut().filter(|v| v.active && v.started == clock && usize::from(v.channel) == ch) {
                    v.sends = k.sends;
                }
            }
            return;
        }
        if c.drums {
            let Some(mut drum) = drums::drum(c.kit, key) else { return };
            if let Some(k) = setup {
                xg_drum(&mut drum, &k);
            }
            if drum.choke != 0 {
                for v in self.voices.iter_mut().filter(|v| v.active && v.channel as usize == ch && v.choke == drum.choke) {
                    v.choke_now();
                }
            }
            // Key assign single: the same key again ends the last.
            if setup.is_some_and(|k| k.single == Some(true)) {
                for v in self.voices.iter_mut().filter(|v| v.active && v.channel as usize == ch && v.key == key && v.is_drum()) {
                    v.choke_now();
                }
            }
            let i = self.free_voice(ch, key, None);
            self.voices[i].start_drum(ch as u8, key, vel, drum, self.clock);
            if let Some(k) = setup {
                self.voices[i].sends = k.sends;
            }
        } else {
            // The same key again ends the last one.
            for v in self.voices.iter_mut().filter(|v| v.active && v.channel as usize == ch && v.key == key && !v.released) {
                v.note_off(false);
            }
            let i = self.free_voice(ch, key, None);
            self.voices[i].start(ch as u8, key, vel, c.patch, self.clock);
        }
    }

    /// A note from the sound bank: a voice for each region its key and
    /// velocity fall in (a stereo sample is two, a layered sound more).
    fn sampled_start(&mut self, ch: usize, key: u8, vel: u8) {
        // Holding the bank here only counts it: the synth's own keeps it,
        // so nothing is freed while rendering.
        let Some(bank) = self.bank.clone() else { return };
        let c = self.state.channels[ch];
        let Some(regions) = bank.regions_for(c.drums, c.bank, c.program, key, vel) else { return };
        let mut first = true;
        for i in regions {
            let region = &bank.regions[i];
            if first {
                first = false;
                // The same key again ends the last one, but a drum's,
                // which rings on as drums do.
                if !c.drums {
                    for v in self.voices.iter_mut().filter(|v| v.active && v.channel as usize == ch && v.key == key && !v.released) {
                        v.note_off(false);
                    }
                }
            }
            if region.exclusive != 0 {
                for v in self.voices.iter_mut().filter(|v| v.active && v.channel as usize == ch && v.exclusive() == region.exclusive && v.started != self.clock) {
                    v.choke_now();
                }
            }
            let i = self.free_voice(ch, key, Some((region.start, region.pan)));
            let c = &self.state.channels[ch];
            let times = [c.attack, c.decay, c.release];
            self.voices[i].start_sampled(ch as u8, key, vel, region, self.clock, times, self.interpolation);
        }
    }

    /// A voice to play: a silent one, else the quietest of those let go,
    /// else the quietest. One started since the last render has no level yet
    /// (it would read as the quietest of all, and a chord would lose its
    /// first notes to its last): of those, a double goes before a sounding
    /// note does, and the rest only when there is no other, oldest first.
    /// Never one the note just started. `sample` is the coming voice's
    /// ([`Voice::sounds`]).
    fn free_voice(&mut self, ch: usize, key: u8, sample: Option<(u32, f32)>) -> usize {
        if let Some(i) = self.voices.iter().position(|v| !v.active) {
            return i;
        }
        self.stolen = self.stolen.saturating_add(1);
        let (clock, rendered) = (self.clock, self.rendered);
        let quietest = |released: bool| {
            self.voices
                .iter()
                .enumerate()
                .filter(|(_, v)| v.started <= rendered)
                .filter(|(_, v)| !released || v.released)
                .min_by(|(_, a), (_, b)| a.loudness().total_cmp(&b.loudness()).then(a.started.cmp(&b.started)))
                .map(|(i, _)| i)
        };
        // Of those not yet rendered, a double (a stacked drum): one the coming note repeats, or struck again since.
        let fresh = || self.voices.iter().enumerate().filter(|(_, v)| v.started > rendered && v.started != clock);
        let double = || {
            let twins = fresh().filter(|(_, v)| v.sounds(ch, key, sample) || self.voices.iter().any(|w| w.started > v.started && w.same_sound(v)));
            twins.min_by_key(|(_, v)| v.started).map(|(i, _)| i)
        };
        let oldest = || fresh().min_by_key(|(_, v)| v.started).map(|(i, _)| i);
        quietest(true).or_else(double).or_else(|| quietest(false)).or_else(oldest).unwrap_or(0)
    }

    /// Whether the next `frames` are worth the cores.
    fn shares(&self, frames: usize) -> bool {
        frames >= SHARE_FRAMES && self.cores.as_ref().is_some_and(|c| c.workers() > 0) && self.voices.iter().filter(|v| v.active).count() >= SHARE_VOICES
    }

    fn render_block(&mut self, left: &mut [f32], right: &mut [f32]) {
        let n = left.len();
        let mut buses = Buses::new();
        let mut panned = (f32::NAN, 0.0, 0.0);
        let samples: &[i16] = self.bank.as_ref().map_or(&[], |b| &b.samples);
        for v in self.voices.iter_mut().filter(|v| v.active) {
            let c = &self.state.channels[usize::from(v.channel)];
            let mut one = [0f32; BLOCK];
            v.render(&mut one[..n], &c.controls(), samples);
            let g = gains(v, c, self.muted[usize::from(v.channel)], &self.drum_pan, &mut panned);
            let peak = buses.add(&one, &g) * g.left.max(g.right);
            let level = &mut self.levels[usize::from(v.channel) & 15];
            *level = level.max(peak);
            if c.drums {
                let d = &mut self.drum_levels[usize::from(v.key & 127)];
                *d = d.max(peak);
            }
        }
        self.finish_block(&buses, left, right);
    }

    /// Up to `WIDE` frames: each voice's rendered whole on whichever core
    /// takes it, then mixed here a block at a time in the voices' order, as
    /// `render_block` adds them, so the sums are the same.
    fn render_wide(&mut self, left: &mut [f32], right: &mut [f32]) {
        let n = left.len();
        let Some(cores) = self.cores.as_deref() else { return };
        let samples: &[i16] = self.bank.as_ref().map_or(&[], |b| &b.samples);
        let (channels, muted, drum_pan) = (&self.state.channels, &self.muted, &self.drum_pan);
        cores.pairs(&mut self.voices, &mut self.lanes, |v, lane| {
            lane.blocks = 0;
            if !v.active {
                return;
            }
            let c = &channels[usize::from(v.channel)];
            let controls = c.controls();
            let mut done = 0;
            while done < n && v.active {
                let whole = &mut lane.sound[done..done + BLOCK];
                whole.fill(0.0);
                v.render(&mut whole[..(n - done).min(BLOCK)], &controls, samples);
                done += BLOCK;
                lane.blocks += 1;
            }
            lane.gains = gains(v, c, muted[usize::from(v.channel)], drum_pan, &mut (f32::NAN, 0.0, 0.0));
        });
        for (block, (left, right)) in left.chunks_mut(BLOCK).zip(right.chunks_mut(BLOCK)).enumerate() {
            let mut buses = Buses::new();
            for (v, lane) in self.voices.iter().zip(&self.lanes).filter(|(_, l)| block < l.blocks) {
                let mut one = [0f32; BLOCK];
                one.copy_from_slice(&lane.sound[block * BLOCK..(block + 1) * BLOCK]);
                let g = &lane.gains;
                let peak = buses.add(&one, g) * g.left.max(g.right);
                let level = &mut self.levels[usize::from(v.channel) & 15];
                *level = level.max(peak);
                if self.state.channels[usize::from(v.channel)].drums {
                    let d = &mut self.drum_levels[usize::from(v.key & 127)];
                    *d = d.max(peak);
                }
            }
            self.finish_block(&buses, left, right);
        }
    }

    /// A mixed block through the effects and the volume, into `left` and
    /// `right` (at most `BLOCK` frames).
    fn finish_block(&mut self, buses: &Buses, left: &mut [f32], right: &mut [f32]) {
        let n = left.len();
        left.copy_from_slice(&buses.dry[0][..n]);
        right.copy_from_slice(&buses.dry[1][..n]);
        let (chorus, reverb, xg) = (self.state.chorus, self.state.reverb, self.state.xg);
        let kind = (self.state.variation_type, xg.variation_lsb);
        // The variation first, kept apart: it may send on to the others,
        // and is added last, where it always was.
        let (mut vl, mut vr) = ([0f32; BLOCK], [0f32; BLOCK]);
        let (mut to_chorus, mut to_reverb) = (buses.chorus, buses.reverb);
        let variation_pan = balance(u16::from(xg.pans[2]));
        if xg.inserted_part().is_some() {
            let [il, ir] = &buses.insert;
            self.variation.process(kind.0, kind.1, &xg.variation_params, &il[..n], &ir[..n], &mut vl[..n], &mut vr[..n]);
            let whole = in_line(kind.0);
            // XG's dry/wet (parameter 10), where a song set it: else the type's own whole sound, or the part and the effect both whole.
            match xg.variation_params[9] {
                None => {
                    for i in 0..n {
                        left[i] += if whole { vl[i] } else { il[i] + vl[i] } * variation_pan.0;
                        right[i] += if whole { vr[i] } else { ir[i] + vr[i] } * variation_pan.1;
                    }
                }
                Some(w) => {
                    let (dry, wet) = balance(w);
                    // The wet is the effect's sound: for an in-line type the part changed, for the rest what it adds.
                    for i in 0..n {
                        left[i] += (il[i] * dry + vl[i] * wet) * variation_pan.0;
                        right[i] += (ir[i] * dry + vr[i] * wet) * variation_pan.1;
                    }
                }
            }
            (vl, vr) = ([0.0; BLOCK], [0.0; BLOCK]);
        } else {
            self.variation.process(kind.0, kind.1, &xg.variation_params, &buses.variation[..n], &buses.variation[..n], &mut vl[..n], &mut vr[..n]);
            if variation_pan != (1.0, 1.0) {
                for i in 0..n {
                    vl[i] *= variation_pan.0;
                    vr[i] *= variation_pan.1;
                }
            }
            if xg.variation_return != 1.0 {
                for i in 0..n {
                    vl[i] *= xg.variation_return;
                    vr[i] *= xg.variation_return;
                }
            }
            if xg.variation_to_reverb > 0.0 || xg.variation_to_chorus > 0.0 {
                for i in 0..n {
                    let m = (vl[i] + vr[i]) * 0.5;
                    to_reverb[i] += m * xg.variation_to_reverb;
                    to_chorus[i] += m * xg.variation_to_chorus;
                }
            }
        }
        let chorus_pan = balance(u16::from(xg.pans[1]));
        if xg.chorus_to_reverb > 0.0 {
            let (mut cl, mut cr) = ([0f32; BLOCK], [0f32; BLOCK]);
            self.chorus.process(chorus.0, chorus.1, &xg.chorus_params, chorus_pan, &to_chorus[..n], &mut cl[..n], &mut cr[..n]);
            for i in 0..n {
                left[i] += cl[i];
                right[i] += cr[i];
                to_reverb[i] += (cl[i] + cr[i]) * 0.5 * xg.chorus_to_reverb;
            }
        } else {
            self.chorus.process(chorus.0, chorus.1, &xg.chorus_params, chorus_pan, &to_chorus[..n], left, right);
        }
        self.reverb.process(reverb.0, reverb.1, &xg.reverb_params, balance(u16::from(xg.pans[0])), &to_reverb[..n], left, right);
        for i in 0..n {
            left[i] += vl[i];
            right[i] += vr[i];
        }
        let master = self.state.master;
        if master != 1.0 || self.volume != 1.0 || self.fade_step != 0.0 {
            for i in 0..n {
                if self.fade_step != 0.0 {
                    self.volume += self.fade_step;
                    if (self.fade_step > 0.0) == (self.volume >= self.fade_to) {
                        self.volume = self.fade_to;
                        self.fade_step = 0.0;
                    }
                }
                let g = master * self.volume;
                left[i] *= g;
                right[i] *= g;
            }
        }
    }

    #[cfg(test)]
    pub(crate) fn channel_state(&self, ch: usize) -> (bool, f32, bool) {
        let c = &self.state.channels[ch];
        (c.drums, c.bend_range, c.sustain)
    }

    #[cfg(test)]
    pub(crate) fn voices(&self) -> &[Voice] {
        &self.voices
    }

    #[cfg(test)]
    pub(crate) fn play_patch(&mut self, p: &'static Patch, key: u8) {
        self.state.channels[0].patch = p;
        self.note_on(0, key, 100);
    }
}

#[cfg(test)]
mod tests {
    #[test]
    fn sounding_tells_each_sounding_note_its_slot() {
        let mut s = super::Synth::new(48000);
        s.note_on(0, 60, 100);
        s.note_on(1, 64, 100);
        let (mut l, mut r) = ([0f32; 512], [0f32; 512]);
        s.render(&mut l, &mut r);
        let v: Vec<_> = s.sounding().collect();
        assert_eq!(v.len(), s.active_voices());
        assert_eq!((v[0].slot, v[0].channel, v[0].key), (0, 0, 60));
        assert_eq!((v[1].slot, v[1].channel, v[1].key), (1, 1, 64));
        assert!(v[1].started > v[0].started && v[0].level > 0.0 && !v[0].released);
        s.note_off(0, 60);
        assert!(s.sounding().next().unwrap().released);
    }

    use super::*;

    // XG's effect parameters (studio4all.de's tables): the variation's 1 to 10 two bytes each, 11 to 16 one; the reverb's and the
    // chorus's one byte; all dropped when their type changes; the pans.
    #[test]
    fn xg_effect_parameters_are_kept_and_dropped_on_a_type_change() {
        let mut s = State::new();
        s.sysex(&[0x43, 0x10, 0x4c, 0x00, 0x00, 0x7e, 0x00, 0xf7]);
        s.sysex(&[0x43, 0x10, 0x4c, 0x02, 0x01, 0x40, 0x06, 0x00, 0xf7]);
        s.sysex(&[0x43, 0x10, 0x4c, 0x02, 0x01, 0x42, 0x07, 0x68, 0xf7]);
        s.sysex(&[0x43, 0x10, 0x4c, 0x02, 0x01, 0x4a, 0x00, 0x50, 0xf7]);
        s.sysex(&[0x43, 0x10, 0x4c, 0x02, 0x01, 0x72, 0x20, 0xf7]);
        s.sysex(&[0x43, 0x10, 0x4c, 0x02, 0x01, 0x57, 0x10, 0xf7]);
        assert_eq!((s.xg.variation_params[0], s.xg.variation_params[4], s.xg.variation_params[12]), (Some(7 * 128 + 0x68), Some(0x50), Some(0x20)));
        // the LSB alone
        s.sysex(&[0x43, 0x10, 0x4c, 0x02, 0x01, 0x43, 0x01, 0xf7]);
        assert_eq!(s.xg.variation_params[0], Some(7 * 128 + 1));
        assert_eq!(s.xg.pans[2], 0x10);
        s.sysex(&[0x43, 0x10, 0x4c, 0x02, 0x01, 0x40, 0x07, 0x00, 0xf7]);
        assert_eq!(s.xg.variation_params, NO_PARAMS);
        s.sysex(&[0x43, 0x10, 0x4c, 0x02, 0x01, 0x02, 0x30, 0xf7]);
        s.sysex(&[0x43, 0x10, 0x4c, 0x02, 0x01, 0x14, 0x40, 0xf7]);
        s.sysex(&[0x43, 0x10, 0x4c, 0x02, 0x01, 0x22, 0x10, 0xf7]);
        s.sysex(&[0x43, 0x10, 0x4c, 0x02, 0x01, 0x33, 0x50, 0xf7]);
        assert_eq!((s.xg.reverb_params[0], s.xg.reverb_params[14], s.xg.chorus_params[0], s.xg.chorus_params[13]), (Some(0x30), Some(0x40), Some(0x10), Some(0x50)));
        // the return and pans are not parameters
        s.sysex(&[0x43, 0x10, 0x4c, 0x02, 0x01, 0x0c, 0x20, 0xf7]);
        s.sysex(&[0x43, 0x10, 0x4c, 0x02, 0x01, 0x2d, 0x7f, 0xf7]);
        assert_eq!((s.reverb.1, s.xg.pans[1], s.xg.chorus_params[11]), (0x20 as f32 / 127.0, 0x7f, None));
        s.sysex(&[0x43, 0x10, 0x4c, 0x02, 0x01, 0x00, 0x02, 0x00, 0xf7]);
        s.sysex(&[0x43, 0x10, 0x4c, 0x02, 0x01, 0x20, 0x43, 0x00, 0xf7]);
        assert_eq!((s.xg.reverb_params, s.xg.chorus_params), (NO_PARAMS, NO_PARAMS));
    }

    // XG's multi part addresses as Yamaha lists them: 08 nn 17 vibrato delay, 18 cutoff, 19 resonance.
    #[test]
    fn xg_cutoff_and_resonance_are_at_18_and_19() {
        let mut s = State::new();
        s.sysex(&[0x43, 0x10, 0x4c, 0x00, 0x00, 0x7e, 0x00, 0xf7]);
        s.sysex(&[0x43, 0x10, 0x4c, 0x08, 0x02, 0x17, 0x7f, 0xf7]);
        assert_eq!((s.channels[2].brightness, s.channels[2].resonance), (0.0, 0.0));
        s.sysex(&[0x43, 0x10, 0x4c, 0x08, 0x02, 0x18, 0x00, 0xf7]);
        s.sysex(&[0x43, 0x10, 0x4c, 0x08, 0x02, 0x19, 0x60, 0xf7]);
        assert_eq!(s.channels[2].brightness, -2.0);
        assert!(s.channels[2].resonance > 0.0);
    }

    // Yamaha's XG tables (DB50XG data list, 2026-11-14): master tune 00 00 00 (four nibbles, 0x400 the middle, tenths of a cent),
    // transpose 00 00 06, and per part 08 nn 08 note shift, 0F and 10 the note limits.
    #[test]
    fn xg_master_tune_transpose_note_shift_and_limits() {
        let mut s = State::new();
        s.sysex(&[0x43, 0x10, 0x4c, 0x00, 0x00, 0x7e, 0x00, 0xf7]);
        // +50.0 cents: 0x400 + 500 = 0x5f4.
        s.sysex(&[0x43, 0x10, 0x4c, 0x00, 0x00, 0x00, 0x00, 0x05, 0x0f, 0x04, 0xf7]);
        assert!((s.channels[3].controls().bend - 0.5).abs() < 1e-4);
        // Transpose +2 semitones.
        s.sysex(&[0x43, 0x10, 0x4c, 0x00, 0x00, 0x06, 0x42, 0xf7]);
        assert!((s.channels[3].controls().bend - 2.5).abs() < 1e-4);
        // Part 2: note shift -12, notes 48 to 72 only.
        s.sysex(&[0x43, 0x10, 0x4c, 0x08, 0x02, 0x08, 0x34, 0xf7]);
        s.sysex(&[0x43, 0x10, 0x4c, 0x08, 0x02, 0x0f, 0x30, 0xf7]);
        s.sysex(&[0x43, 0x10, 0x4c, 0x08, 0x02, 0x10, 0x48, 0xf7]);
        assert!(matches!(s.channel(0x92, 60, 100), Effect::NoteOn(2, 48, 100)));
        assert!(matches!(s.channel(0x92, 40, 100), Effect::None), "below the limit");
        assert!(matches!(s.channel(0x92, 80, 100), Effect::None), "above the limit");
        assert!(matches!(s.channel(0x82, 60, 0), Effect::NoteOff(2, 48)));
        // Other parts and the drums are not shifted.
        assert!(matches!(s.channel(0x93, 60, 100), Effect::NoteOn(3, 60, 100)));
        assert!(matches!(s.channel(0x99, 36, 100), Effect::NoteOn(9, 36, 100)));
    }

    #[test]
    fn voices_shared_with_the_cores_sound_the_same_bit_for_bit() {
        let cores = Arc::new(Cores::new(3));
        let bank = Arc::new(SoundBank::from_bytes(&crate::doc_bank()).unwrap());
        for bank in [None, Some(bank)] {
            let play = |shared: bool| {
                let mut s = Synth::with_polyphony(22_050, 24);
                s.set_sound_bank(bank.clone());
                s.set_cores(shared.then(|| cores.clone()));
                for c in 0..4u8 {
                    s.program_change(c, c * 25);
                    s.control_change(c, 10, 30 * c);
                    s.control_change(c, 91, 100);
                    s.control_change(c, 93, 60);
                }
                let (mut l, mut r) = (vec![0f32; 900], vec![0f32; 900]);
                let mut out = Vec::new();
                let mut seed = 7u32;
                let mut wide = false;
                for step in 0..400usize {
                    let mut random = |n: u32| {
                        seed = seed.wrapping_mul(1_103_515_245).wrapping_add(12_345);
                        (seed >> 16) % n
                    };
                    let c = [0u8, 1, 2, 3, 9][random(5) as usize];
                    let key = 35 + random(50) as u8;
                    match random(10) {
                        0..=5 => s.note_on(c, key, 30 + random(98) as u8),
                        6 => s.note_off(c, key),
                        7 => s.control_change(c, 1, random(128) as u8),
                        8 => s.pitch_bend(c, random(8000) as i16),
                        _ => s.control_change(c, 123, 0),
                    }
                    if step == 300 {
                        s.set_channel_muted(1, true);
                    }
                    let n = [16, 256, 37, 900, 64, 300, 80][step % 7];
                    wide |= s.shares(n);
                    s.render(&mut l[..n], &mut r[..n]);
                    out.extend(l[..n].iter().chain(&r[..n]).map(|x| x.to_bits()));
                    out.extend(s.take_levels().map(f32::to_bits));
                    out.extend(s.take_drum_levels().map(f32::to_bits));
                }
                assert_eq!(wide, shared, "the cores weren't used as meant");
                out
            };
            assert!(play(false) == play(true), "different with a bank: {}", bank.is_some());
        }
    }

    #[test]
    fn a_drum_keys_own_pan_and_level() {
        let mut s = Synth::new(22_050);
        s.set_drum_pan(38, 1.0);
        s.note_on(9, 38, 110);
        s.note_on(9, 36, 110);
        let (mut l, mut r) = (vec![0f32; 2048], vec![0f32; 2048]);
        s.render(&mut l, &mut r);
        let levels = s.take_drum_levels();
        assert!(levels[38] > 0.0 && levels[36] > 0.0 && levels[42] == 0.0);
        assert_eq!(s.take_drum_levels()[38], 0.0, "taken");
        // The snare is hard right: the right channel has more than the left from it.
        let mut s = Synth::new(22_050);
        s.set_drum_pan(38, 1.0);
        s.note_on(9, 38, 110);
        let (mut l, mut r) = (vec![0f32; 2048], vec![0f32; 2048]);
        s.render(&mut l, &mut r);
        let (el, er): (f32, f32) = (l.iter().map(|x| x * x).sum(), r.iter().map(|x| x * x).sum());
        assert!(er > el * 20.0, "{el} {er}");
    }

    #[test]
    fn a_note_not_yet_rendered_is_not_stolen() {
        let mut s = Synth::with_polyphony(22_050, 4);
        for key in [40, 41, 42, 43] {
            s.note_on(0, key, 100);
        }
        let (mut l, mut r) = (vec![0f32; 2048], vec![0f32; 2048]);
        s.render(&mut l, &mut r);
        // Three more at one instant: none has a level yet, so each must take an older voice, not the one before it.
        for key in [60, 64, 67] {
            s.note_on(0, key, 100);
        }
        let mut keys: Vec<u8> = s.voices.iter().filter(|v| v.active && v.key >= 60).map(|v| v.key).collect();
        keys.sort_unstable();
        assert_eq!(keys, [60, 64, 67]);
    }

    #[test]
    fn more_notes_at_once_than_voices_drops_the_doubles_first() {
        let mut s = Synth::with_polyphony(22_050, 4);
        for key in [60, 64, 67, 72, 72, 72] {
            s.note_on(0, key, 100);
        }
        let mut keys: Vec<u8> = s.voices.iter().filter(|v| v.active).map(|v| v.key).collect();
        keys.sort_unstable();
        assert_eq!(keys, [60, 64, 67, 72]);
    }

    #[test]
    fn polyphony_can_be_changed_before_playing() {
        let (mut a, mut b) = (Synth::with_polyphony(22_050, 8), Synth::with_polyphony(22_050, 2));
        b.set_polyphony(8);
        let play = |s: &mut Synth| {
            for key in [60, 62, 64, 65, 67, 69] {
                s.note_on(0, key, 100);
            }
            let (mut l, mut r) = (vec![0f32; 4096], vec![0f32; 4096]);
            s.render(&mut l, &mut r);
            (s.active_voices(), l)
        };
        assert!(play(&mut a) == play(&mut b), "as one made with that many");
        a.set_polyphony(3);
        assert_eq!(a.active_voices(), 3);
    }
}
