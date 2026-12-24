// Copyright 2026 ansiapps. Neumetik MIDI, MIT licensed: see LICENSE.

//! **Neumetik MIDI**: General MIDI and Roland GS music for games, played
//! without a SoundFont or any samples. Every instrument is a few numbers
//! for three small synthesis engines (subtractive, FM and plucked string)
//! and every drum a recipe, so there's nothing to download: the whole
//! synthesizer is about 80 KB of WebAssembly, gzipped. No dependencies, no
//! audio API: it turns MIDI into samples and your engine plays them.
//!
//! ```
//! use neumetik_midi::Player;
//! # let midi = neumetik_midi::doc_song();
//!
//! let mut player = Player::new(48_000);
//! player.load(&midi)?;          // a .mid file's bytes
//! player.set_looping(true);     // between its loop markers, if it has them
//! player.play();
//!
//! // In your audio callback, or each frame as your engine asks:
//! let mut buffer = [0f32; 1024]; // 512 frames, left and right interleaved
//! player.render_interleaved(&mut buffer);
//! # Ok::<(), neumetik_midi::Error>(())
//! ```
//!
//! - [`Player`]: a song with play, pause, stop, seek, looping (the file's
//!   loop markers, or your own points), volume and fades, speed, and
//!   channel mutes.
//! - [`Synth`]: the synthesizer alone, to play live (notes, controllers,
//!   pitch bend, raw MIDI bytes). Every player has one: [`Player::synth`].
//! - [`Sequencer`]: MIDI files queued back to back, for music written as
//!   it plays.
//! - [`render`]: a whole file to samples at once; [`wav`] makes a WAV.
//!
//! Banks (Bank Select, CC 0): General MIDI's 128 instruments on 0, the
//! Roland SC-55's variation tones on 1 to 63 (falling back to GM's, as the
//! SC-55 did), and classic synth sounds on 80 (the eighties), 81 (the
//! nineties) and 82 (the 2000s on). Drums on channel 9 (MIDI's 10, or any
//! channel GS makes a drum part): every key 27 to 87, and GS's kits at
//! their program numbers.
//!
//! **Or through a SoundFont or DLS bank**, for sampled instruments: read
//! one with [`SoundBank::from_bytes`] (a `.sf2`, or a `.dls` of DLS level
//! 1 or 2) and give it to the synthesizer with
//! [`Synth::set_sound_bank`] (or [`Player::set_sound_bank`]). What the bank
//! hasn't, Neumetik plays itself.
//!
//! ```
//! use std::sync::Arc;
//! use neumetik_midi::{Player, SoundBank};
//! # let midi = neumetik_midi::doc_song();
//! # let bank_bytes = neumetik_midi::doc_bank();
//!
//! let bank = Arc::new(SoundBank::from_bytes(&bank_bytes)?); // a .sf2 or .dls file's bytes
//! let mut player = Player::new(48_000);
//! player.set_sound_bank(Some(bank));
//! player.load(&midi)?;
//! player.play();
//! # Ok::<(), neumetik_midi::Error>(())
//! ```
//!
//! **And it makes SoundFonts**: [`soundfont`] packs Neumetik's own
//! instruments as an `.sf2` for any SoundFont player
//! ([`SoundFont::neumetik`]), turns a DLS bank into one, trims a bank to
//! what a song plays, or builds one from your own samples.
//!
//! **And it keeps music as text**: [`tmf`], the Text Music Format, writes
//! a [`Score`] (a MIDI file as an editor has it: parts, bars and notes)
//! as a short run of plain characters that survives being typed into a
//! game and printed back wrapped, and reads it back exactly.
//!
//! Rendering never allocates, locks or panics, and the same MIDI always
//! makes the same samples, on one core or sharing its voices with more
//! ([`Cores`], [`Synth::set_cores`]).

mod bank;
mod classics;
mod cores;
pub mod drums;
mod effects;
mod error;
mod gm;
mod gs;
pub mod harmony;
mod output;
mod patch;
mod player;
mod sampled;
pub mod score;
mod sequencer;
mod smf;
pub mod soundfont;
mod synth;
pub mod text;
pub mod tmf;
pub mod xmi;
mod voice;
mod xg_tables;

pub use bank::{Instrument, SoundBank, SoundBankKind};
pub use cores::Cores;
pub use error::Error;
pub use output::wav;
pub use patch::Patch;
pub use player::{PlayState, Player, Song};
pub use score::Score;
pub use sequencer::Sequencer;
pub use soundfont::SoundFont;
pub use effects::{CHORUS_TYPES, REVERB_TYPES};
pub use sampled::Interpolation;
pub use synth::{Synth, VoiceView, MAX_RATE, MIN_RATE};

/// Voices at once; past it, the quietest is stolen.
pub const POLYPHONY: usize = 64;

/// The most voices [`Synth::with_polyphony`] gives (a fast machine that
/// holds more than [`POLYPHONY`]: each voice is about 16 KB at 48 kHz,
/// most of it its string for plucked sounds).
pub const MAX_POLYPHONY: usize = 256;

/// The crate's version.
pub const VERSION: &str = env!("CARGO_PKG_VERSION");

/// A bank of patches a Bank Select picks.
pub struct Bank {
    pub msb: u8,
    pub patches: &'static [Patch],
}

/// General MIDI, then the classics: the 1980s, the 1990s, the 2000s to
/// now.
pub static BANKS: [Bank; 4] = [
    Bank { msb: 0, patches: &gm::GM },
    Bank { msb: 80, patches: classics::EIGHTIES },
    Bank { msb: 81, patches: classics::NINETIES },
    Bank { msb: 82, patches: classics::NOW },
];

/// Roland GS's variation tones Neumetik has, as (bank, program, name), by
/// program then bank, as the SC-55 lists them: what a Bank Select of 1
/// to 63 picks beside GM's.
pub fn variations() -> impl Iterator<Item = (u8, u8, &'static str)> {
    let mut v: Vec<(u8, u8, &'static str)> = gs::GS.iter().map(|(m, p, patch)| (*m, *p, patch.name)).collect();
    v.sort_by_key(|(m, p, _)| (*p, *m));
    v.into_iter()
}

/// The patch a bank and program play: a classic bank's, a GS variation,
/// or else GM's own.
pub fn patch(msb: u8, program: u8) -> &'static Patch {
    let program = program & 0x7f;
    if let Some(bank) = BANKS.iter().find(|b| b.msb == msb && msb != 0) {
        if let Some(p) = bank.patches.get(usize::from(program)) {
            return p;
        }
    }
    if msb != 0 {
        if let Some((_, _, p)) = gs::GS.iter().find(|(m, p, _)| *m == msb && *p == program) {
            return p;
        }
    }
    &gm::GM[usize::from(program)]
}

/// A MIDI file played through the synthesizer, all at once: interleaved
/// stereo at `sample_rate`, as long as the music and then `tail` seconds
/// for the last notes to ring, `longest` seconds at most.
pub fn render(bytes: &[u8], sample_rate: u32, tail: f64, longest: f64) -> Result<Vec<f32>, Error> {
    render_through(bytes, None, sample_rate, tail, longest)
}

/// [`render`], through a SoundFont or DLS bank (or with `None`,
/// Neumetik's own instruments).
pub fn render_through(bytes: &[u8], bank: Option<std::sync::Arc<SoundBank>>, sample_rate: u32, tail: f64, longest: f64) -> Result<Vec<f32>, Error> {
    let events = smf::parse(bytes)?;
    let mut synth = Synth::new(sample_rate);
    synth.set_sound_bank(bank);
    let rate = f64::from(synth.sample_rate());
    let length = events.last().map_or(0.0, |e| e.seconds);
    let frames = ((length + tail).min(longest).max(0.0) * rate) as usize;
    let mut out = Vec::with_capacity(frames * 2);
    let (mut left, mut right) = (vec![0f32; 4096], vec![0f32; 4096]);
    let mut done = 0;
    let mut play_to = |synth: &mut Synth, to: usize, out: &mut Vec<f32>| {
        while done < to {
            let n = (to - done).min(left.len());
            synth.render(&mut left[..n], &mut right[..n]);
            for i in 0..n {
                out.push(left[i]);
                out.push(right[i]);
            }
            done += n;
        }
    };
    for e in &events {
        let at = ((e.seconds * rate) as usize).min(frames);
        play_to(&mut synth, at, &mut out);
        if at >= frames {
            break;
        }
        synth.message(&e.message);
    }
    play_to(&mut synth, frames, &mut out);
    Ok(out)
}

/// A little song for the examples in these docs.
#[doc(hidden)]
pub fn doc_song() -> Vec<u8> {
    let track = [0, 0x90, 60, 100, 96, 0x80, 60, 0, 0, 0xff, 0x2f, 0];
    let mut f = b"MThd\0\0\0\x06\0\0\0\x01\0\x60MTrk".to_vec();
    f.extend_from_slice(&(track.len() as u32).to_be_bytes());
    f.extend_from_slice(&track);
    f
}

/// A little SoundFont for the examples in these docs: a sine for General
/// MIDI's piano.
#[doc(hidden)]
pub fn doc_bank() -> Vec<u8> {
    bank::make::sf2(&[(0, 0, "Sine", vec![(vec![(54, 1)], 0)])], &[bank::make::sine(100, 4, 44_100, 69)])
}

#[cfg(test)]
mod tests {
    use super::smf::tests::file;
    use super::smf::Message;
    use super::*;

    fn loudest(s: &[f32]) -> f32 {
        s.iter().fold(0.0, |m, x| m.max(x.abs()))
    }

    /// Stereo 16-bit WAV, peaking just under full scale.
    fn normalized_wav(samples: &[f32]) -> Vec<u8> {
        let gain = 0.89 / loudest(samples).max(1e-6);
        let scaled: Vec<f32> = samples.iter().map(|s| s * gain).collect();
        wav(&scaled, 44_100)
    }

    fn render_player(p: &mut Player, frames: usize) -> Vec<f32> {
        let mut out = vec![0.0; frames * 2];
        p.render_interleaved(&mut out);
        out
    }

    #[test]
    fn every_patch_in_every_bank_sounds_and_stays_sane() {
        let mut checked = 0;
        let banks = BANKS.iter().flat_map(|b| b.patches.iter()).chain(gs::GS.iter().map(|(_, _, p)| p));
        for p in banks {
            let mut synth = Synth::new(22_050);
            synth.play_patch(p, 60);
            let (mut l, mut r) = (vec![0.0; 22_050], vec![0.0; 22_050]);
            synth.render(&mut l, &mut r);
            let peak = loudest(&l).max(loudest(&r));
            assert!(peak.is_finite() && peak > 1e-4, "{} is silent ({peak})", p.name);
            assert!(peak < 4.0, "{} is far too loud ({peak})", p.name);
            checked += 1;
        }
        assert!(checked > 300, "{checked}");
    }

    #[test]
    fn a_bank_select_picks_gs_and_classic_patches_and_falls_back_to_gm() {
        assert_eq!(patch(0, 0).name, "Acoustic Grand Piano");
        assert_eq!(patch(8, 4).name, "Detuned EP 1");
        assert_eq!(patch(80, 0).name, "Solid Tine EP");
        assert_eq!(patch(81, 2).name, "Supersaw");
        // No such variation: the capital tone.
        assert_eq!(patch(5, 0).name, "Acoustic Grand Piano");
        // Past a classic bank's end: GM's.
        assert_eq!(patch(82, 127).name, "Gunshot");
    }

    #[test]
    fn gm_has_its_128_by_their_names() {
        assert_eq!(gm::GM[0].name, "Acoustic Grand Piano");
        assert_eq!(gm::GM[40].name, "Violin");
        assert_eq!(gm::GM[127].name, "Gunshot");
    }

    #[test]
    fn a_sequencer_plays_files_back_to_back_as_one() {
        // Two files of a note each, 96 ticks (half a second at 120 bpm),
        // and one file of both; in pieces of odd sizes, they sound the same
        // (to within the control-rate block shifting, far below hearing).
        let one = vec![0, 0x90, 60, 100, 96, 0x80, 60, 0];
        let two = vec![0, 0x90, 67, 100, 96, 0x80, 67, 0];
        let both = vec![0, 0x90, 60, 100, 96, 0x80, 60, 0, 0, 0x90, 67, 100, 96, 0x80, 67, 0];
        let whole = render(&file(0, &[both]), 22_050, 0.5, 60.0).unwrap();
        let mut seq = Sequencer::new(22_050);
        assert_eq!(seq.queue(&file(0, &[one])).unwrap(), 11_025);
        assert_eq!(seq.queue(&file(0, &[two])).unwrap(), 11_025);
        assert_eq!(seq.ahead(), 22_050);
        let mut out = Vec::new();
        for size in [1_000, 7, 12_345, 20_000].iter().cycle() {
            if out.len() >= whole.len() {
                break;
            }
            let (mut l, mut r) = (vec![0.0; *size], vec![0.0; *size]);
            seq.render(&mut l, &mut r);
            out.extend(l.iter().zip(&r).flat_map(|(a, b)| [*a, *b]));
        }
        out.truncate(whole.len());
        assert!(loudest(&whole) > 0.01);
        let off = whole.iter().zip(&out).fold(0f32, |m, (a, b)| m.max((a - b).abs()));
        assert!(off < loudest(&whole) * 0.01, "{off}");
        assert_eq!(seq.ahead(), 0);
    }

    #[test]
    fn a_sequencer_plays_sysex_from_its_pool_and_drops_what_it_played() {
        // Part 11 made a drum part, then a note on it.
        let rhythm = vec![0, 0xf0, 10, 0x41, 0x10, 0x42, 0x12, 0x40, 0x1a, 0x15, 0x02, 0x0f, 0xf7, 0, 0x9a, 36, 100];
        let mut seq = Sequencer::new(22_050);
        seq.queue(&file(0, std::slice::from_ref(&rhythm))).unwrap();
        let (mut l, mut r) = (vec![0.0; 512], vec![0.0; 512]);
        seq.render(&mut l, &mut r);
        assert!(seq.synth().channel_state(10).0);
        assert_eq!(seq.pool_len(), 9);
        seq.queue(&file(0, &[rhythm])).unwrap();
        assert_eq!(seq.pool_len(), 9, "the played message is dropped at the next queue");
    }

    #[test]
    fn a_midi_file_plays() {
        // A C major chord on a piano, a drum hit on channel 10, then the
        // GS reset and a supersaw from bank 81.
        let track = vec![
            0, 0x90, 60, 100, 0, 0x90, 64, 100, 0, 0x90, 67, 100, 0, 0x99, 36, 120, //
            96, 0x80, 60, 0, 0, 0x80, 64, 0, 0, 0x80, 67, 0, //
            0, 0xb1, 0, 81, 0, 0xc1, 2, 0, 0x91, 60, 100, 96, 0x81, 60, 0,
        ];
        let out = render(&file(0, &[track]), 22_050, 1.0, 60.0).unwrap();
        assert_eq!(out.len(), 2 * 22_050 * 2);
        let first = loudest(&out[..22_050]);
        let second = loudest(&out[22_050..44_100]);
        assert!(first > 0.01 && second > 0.01, "{first} {second}");
    }

    #[test]
    fn the_sustain_pedal_holds_notes() {
        let mut synth = Synth::new(22_050);
        synth.control_change(0, 64, 127);
        synth.note_on(0, 60, 100);
        synth.note_off(0, 60);
        assert!(synth.voices().iter().any(|v| v.active && v.sustained));
        synth.control_change(0, 64, 0);
        assert!(synth.voices().iter().all(|v| !v.sustained));
    }

    #[test]
    fn the_gs_rhythm_part_message_makes_a_drum_channel() {
        let mut synth = Synth::new(22_050);
        // Part 11 (channel 11, index 10) as drums.
        synth.send(&[0xf0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x1a, 0x15, 0x02, 0x0f, 0xf7]);
        assert!(synth.channel_state(10).0);
        synth.message(&Message::SysEx(vec![0x41, 0x10, 0x42, 0x12, 0x40, 0x00, 0x7f, 0x00, 0x41]));
        assert!(!synth.channel_state(10).0 && synth.channel_state(9).0);
    }

    const XG_ON: [u8; 9] = [0xf0, 0x43, 0x10, 0x4c, 0x00, 0x00, 0x7e, 0x00, 0xf7];

    #[test]
    fn xg_system_on_makes_bank_127_the_drums_and_bank_select_two_bytes() {
        let mut synth = Synth::new(22_050);
        synth.send(&XG_ON);
        assert!(synth.channel_state(9).0);
        // Melodic on the drum channel: MSB 0 takes it back.
        synth.send(&[0xb9, 0, 0, 0xc9, 5]);
        assert!(!synth.channel_state(9).0);
        // And MSB 127 makes any channel drums, 126 the SFX kit.
        synth.send(&[0xb2, 0, 127, 0xc2, 0]);
        assert!(synth.channel_state(2).0);
        synth.send(&[0xb2, 0, 126, 0xc2, 0]);
        assert_eq!(synth.instrument_name(2), "SFX");
        synth.send(&[0xb2, 0, 0, 0xc2, 0]);
        assert!(!synth.channel_state(2).0);
        // The LSB is a variation neither GS nor Neumetik's own has: GM's tone.
        synth.send(&[0xb1, 0, 0, 0xb1, 32, 8, 0xc1, 0]);
        assert_eq!(synth.instrument_name(1), patch(0, 0).name);
        // Without XG On, 127 is still the drums but the LSB is ignored.
        let mut gm = Synth::new(22_050);
        gm.send(&[0xb1, 0, 8, 0xb1, 32, 3, 0xc1, 0]);
        assert_eq!(gm.instrument_name(1), patch(8, 0).name);
    }

    #[test]
    fn xg_bank_lsb_picks_the_sound_banks_variation() {
        let presets = [(0, 0, "Piano", vec![(vec![(54, 1)], 0)]), (3, 0, "Piano 3", vec![(vec![(54, 1)], 0)]), (64, 5, "Cat", vec![(vec![(54, 1)], 0)])];
        let bytes = bank::make::sf2(&presets, &[bank::make::sine(100, 4, 44_100, 69)]);
        let bank = std::sync::Arc::new(SoundBank::from_bytes(&bytes).unwrap());
        let mut synth = Synth::new(22_050);
        synth.set_sound_bank(Some(bank));
        synth.send(&XG_ON);
        synth.send(&[0xb0, 0, 0, 0xb0, 32, 3, 0xc0, 0]);
        assert_eq!(synth.instrument_name(0), "Piano 3");
        // A variation the bank hasn't falls back to the capital tone.
        synth.send(&[0xb0, 32, 9, 0xc0, 0]);
        assert_eq!(synth.instrument_name(0), "Piano");
        // SFX voices: MSB 64.
        synth.send(&[0xb0, 0, 64, 0xb0, 32, 0, 0xc0, 5]);
        assert_eq!(synth.instrument_name(0), "Cat");
        // Part parameters by system exclusive.
        synth.send(&[0xf0, 0x43, 0x10, 0x4c, 0x08, 0x00, 0x01, 0x00, 0xf7, 0xf0, 0x43, 0x10, 0x4c, 0x08, 0x00, 0x02, 0x03, 0xf7, 0xf0, 0x43, 0x10, 0x4c, 0x08, 0x00, 0x03, 0x00, 0xf7]);
        assert_eq!(synth.instrument_name(0), "Piano 3");
    }

    #[test]
    fn xg_variation_send_is_heard_after_the_note() {
        let tail_energy = |send: u8| {
            let mut synth = Synth::new(22_050);
            synth.send(&XG_ON);
            synth.send(&[0xb0, 7, 127, 0xb0, 91, 0, 0xb0, 93, 0, 0xb0, 94, send]);
            synth.note_on(0, 60, 100);
            let mut buf = vec![0f32; 2 * 2205];
            synth.render_interleaved(&mut buf);
            synth.note_off(0, 60);
            synth.all_sound_off();
            let mut energy = 0.0;
            for _ in 0..8 {
                synth.render_interleaved(&mut buf);
                energy += buf.iter().map(|x| x * x).sum::<f32>();
            }
            energy
        };
        assert!(tail_energy(100) > tail_energy(0) * 2.0 + 1e-6);
    }

    #[test]
    fn the_bend_range_rpn_is_kept() {
        let mut synth = Synth::new(22_050);
        for (cc, v) in [(101, 0), (100, 0), (6, 12)] {
            synth.control_change(0, cc, v);
        }
        assert_eq!(synth.channel_state(0).1, 12.0);
    }

    #[test]
    fn the_sound_controllers_lengthen_and_shorten_attack_and_release() {
        // How long a note takes to reach half its level, and how long it
        // rings after the key, by CC 73 and 72.
        fn times(attack: u8, release: u8) -> (usize, usize) {
            let mut s = Synth::new(22_050);
            s.set_instrument(0, 0, 48);
            s.control_change(0, 73, attack);
            s.control_change(0, 72, release);
            s.note_on(0, 60, 100);
            let (mut l, mut r) = (vec![0.0; 22_050], vec![0.0; 22_050]);
            s.render(&mut l, &mut r);
            let peak = l.iter().fold(0f32, |a, x| a.max(x.abs()));
            let rise = l.iter().position(|x| x.abs() > peak * 0.5).unwrap();
            s.note_off(0, 60);
            let mut n = 0;
            while s.active_voices() > 0 && n < 400 {
                s.render(&mut l[..512], &mut r[..512]);
                n += 1;
            }
            (rise, n)
        }
        let plain = times(64, 64);
        let slow = times(127, 127);
        let fast = times(0, 0);
        assert!(slow.0 > plain.0 && fast.0 <= plain.0, "attack {fast:?} {plain:?} {slow:?}");
        assert!(slow.1 > plain.1 && fast.1 < plain.1, "release {fast:?} {plain:?} {slow:?}");
    }

    #[test]
    fn too_many_notes_steal_rather_than_fail() {
        let mut synth = Synth::new(22_050);
        for key in 0..POLYPHONY as u8 + 20 {
            synth.note_on(0, key % 128, 100);
        }
        assert_eq!(synth.active_voices(), POLYPHONY);
    }

    #[test]
    fn a_polyphony_cap_steals_at_the_cap() {
        let mut synth = Synth::with_polyphony(22_050, 8);
        for key in 0..30 {
            synth.note_on(0, key, 100);
        }
        assert_eq!(synth.active_voices(), 8);
        assert_eq!(Synth::with_polyphony(22_050, 0).active_voices(), 0, "a cap of 0 is 1 voice, silent until a note");
        let mut big = Synth::with_polyphony(22_050, 1000);
        for key in 0..=255u8 {
            big.note_on(key % 16, key % 128, 100);
        }
        // Past MAX_POLYPHONY a cap is MAX_POLYPHONY: 200 notes held at once.
        assert!(big.active_voices() > POLYPHONY && big.active_voices() <= MAX_POLYPHONY, "{}", big.active_voices());
    }

    /// A short note on channel 0 with full reverb and chorus sends, then
    /// what rings on after it: the wet tail alone, from 0.3 s to 1.3 s.
    fn effect_tail(setup: impl Fn(&mut Synth)) -> Vec<f32> {
        let mut synth = Synth::new(22_050);
        setup(&mut synth);
        synth.control_change(0, 91, 127);
        synth.control_change(0, 93, 127);
        synth.program_change(0, 0);
        synth.note_on(0, 60, 120);
        let (mut l, mut r) = (vec![0.0; 2205], vec![0.0; 2205]);
        synth.render(&mut l, &mut r);
        synth.all_sound_off();
        let (mut l, mut r) = (vec![0.0; 22_050 * 13 / 10], vec![0.0; 22_050 * 13 / 10]);
        synth.render(&mut l, &mut r);
        l.iter().zip(&r).skip(22_050 * 3 / 10).flat_map(|(a, b)| [*a, *b]).collect()
    }

    fn energy(x: &[f32]) -> f32 {
        x.iter().map(|s| s * s).sum()
    }

    #[test]
    fn every_reverb_and_chorus_type_rings_and_differs() {
        assert_eq!((REVERB_TYPES.len(), CHORUS_TYPES.len()), (8, 8));
        let base = effect_tail(|_| {});
        assert!(energy(&base) > 1e-4, "the default reverb rings on");
        assert_eq!(effect_tail(|s| s.set_reverb(4, 64.0 / 127.0)), base, "the default is Hall 2 at 64");
        let mut tails = Vec::new();
        for kind in 0..8u8 {
            let tail = effect_tail(|s| s.set_reverb(kind, 1.0));
            assert!(tail.iter().all(|x| x.is_finite()) && energy(&tail) > 1e-6, "{}", REVERB_TYPES[usize::from(kind)]);
            assert!(!tails.contains(&tail), "{} sounds like another", REVERB_TYPES[usize::from(kind)]);
            tails.push(tail);
        }
        // Rooms ring shorter than halls, the smallest shortest.
        let e: Vec<f32> = tails.iter().map(|t| energy(t)).collect();
        assert!(e[0] < e[1] && e[1] < e[2] && e[2] < e[4] && e[4] < e[3], "{e:?}");
        assert_eq!(energy(&effect_tail(|s| s.set_reverb(0, 0.0))), 0.0, "level 0: no reverb, and the default chorus ends with the note");
        let dry = |kind: u8| effect_tail(move |s| {
            s.set_reverb(0, 0.0);
            s.set_chorus(kind, 1.0);
        });
        let chorus: Vec<_> = (0..8u8).map(dry).collect();
        for (kind, tail) in chorus.iter().enumerate() {
            assert!(tail.iter().all(|x| x.is_finite()), "{}", CHORUS_TYPES[kind]);
        }
        // The feedback types ring past the note; the plain ones end with it.
        for kind in [4usize, 5, 7] {
            assert!(energy(&chorus[kind]) > energy(&chorus[0]), "{} rings longer than Chorus 1", CHORUS_TYPES[kind]);
        }
        assert_eq!(Synth::new(22_050).chorus(), (2, 64.0 / 127.0));
    }

    #[test]
    fn effect_types_by_message_and_kept_by_reset() {
        let mut synth = Synth::new(22_050);
        // GS: reverb macro 5 (Plate), level 100; chorus macro 5 (Flanger), level 20.
        synth.send(&[0xf0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x01, 0x30, 0x05, 0x0a, 0xf7]);
        synth.send(&[0xf0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x01, 0x33, 100, 0x0b, 0xf7]);
        synth.send(&[0xf0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x01, 0x38, 0x05, 0x02, 0xf7]);
        synth.send(&[0xf0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x01, 0x3a, 20, 0x05, 0xf7]);
        assert_eq!(synth.reverb(), (5, 100.0 / 127.0));
        assert_eq!(synth.chorus(), (5, 20.0 / 127.0));
        synth.reset();
        assert_eq!(synth.reverb(), (5, 100.0 / 127.0), "a host's reset keeps the master effects");
        // A GS reset as a message puts GS's defaults back.
        synth.send(&[0xf0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x00, 0x7f, 0x00, 0x41, 0xf7]);
        assert_eq!((synth.reverb(), synth.chorus()), ((4, 64.0 / 127.0), (2, 64.0 / 127.0)));
        // XG: Room 2 (02 01 00 = 02 01), return 90; Flanger (02 01 20 = 43 00).
        synth.send(&[0xf0, 0x43, 0x10, 0x4c, 0x02, 0x01, 0x00, 0x02, 0x01, 0xf7]);
        synth.send(&[0xf0, 0x43, 0x10, 0x4c, 0x02, 0x01, 0x0c, 90, 0xf7]);
        synth.send(&[0xf0, 0x43, 0x10, 0x4c, 0x02, 0x01, 0x20, 0x43, 0x00, 0xf7]);
        assert_eq!(synth.reverb(), (1, 90.0 / 127.0));
        assert_eq!(synth.chorus().0, 12, "XG's own Flanger 1, after GS's eight");
        synth.set_reverb(200, f32::NAN);
        assert_eq!(synth.reverb(), (7, 64.0 / 127.0), "out of range clamped, NaN the default");
    }

    fn xg(bytes: &[u8]) -> Vec<u8> {
        let mut m = vec![0xf0, 0x43, 0x10, 0x4c];
        m.extend_from_slice(bytes);
        m.push(0xf7);
        m
    }

    #[test]
    fn every_xg_reverb_and_chorus_type_rings_and_differs() {
        let reverbs: [[u8; 2]; 12] = [[1, 0], [1, 1], [2, 0], [2, 1], [2, 2], [3, 0], [3, 1], [4, 0], [0x10, 0], [0x11, 0], [0x13, 0], [0, 0]];
        let mut tails = Vec::new();
        for t in reverbs {
            let tail = effect_tail(|s| {
                s.send(&XG_ON);
                s.send(&xg(&[2, 1, 0, t[0], t[1]]));
                s.send(&xg(&[2, 1, 0x20, 0, 0]));
            });
            assert!(tail.iter().all(|x| x.is_finite()), "{t:?}");
            if t == [0, 0] {
                assert_eq!(energy(&tail), 0.0, "no reverb and no chorus: nothing after the note");
            } else {
                assert!(energy(&tail) > 1e-6, "{t:?} rings");
                assert!(!tails.contains(&tail), "{t:?} sounds like another");
            }
            tails.push(tail);
        }
        let choruses: [[u8; 2]; 12] = [[0x41, 0], [0x41, 1], [0x41, 2], [0x41, 8], [0x42, 0], [0x42, 1], [0x42, 2], [0x42, 8], [0x43, 0], [0x43, 1], [0x43, 8], [0x44, 0]];
        let mut heard = Vec::new();
        for t in choruses {
            let mut synth = Synth::new(22_050);
            synth.send(&XG_ON);
            synth.send(&xg(&[2, 1, 0, 0, 0]));
            synth.send(&xg(&[2, 1, 0x20, t[0], t[1]]));
            synth.send(&[0xb0, 93, 127]);
            synth.note_on(0, 60, 120);
            let (mut l, mut r) = (vec![0.0; 4410], vec![0.0; 4410]);
            synth.render(&mut l, &mut r);
            assert!(l.iter().chain(&r).all(|x| x.is_finite()), "{t:?}");
            assert!(!heard.contains(&l), "{t:?} sounds like another");
            heard.push(l);
        }
        let mut synth = Synth::new(22_050);
        synth.send(&XG_ON);
        synth.send(&xg(&[2, 1, 0x20, 0x44, 0]));
        assert_eq!(synth.chorus().0, 15, "Symphonic");
        synth.send(&xg(&[2, 1, 0, 0x03, 0x01]));
        assert_eq!(synth.reverb().0, 9, "Stage 2");
    }

    /// The sound after a note on part 1 with `setup` sent after XG On, its
    /// variation send full and reverb and chorus none: (during, after).
    fn variation_sound(setup: &[Vec<u8>]) -> (Vec<f32>, Vec<f32>) {
        let mut synth = Synth::new(22_050);
        synth.send(&XG_ON);
        for m in setup {
            synth.send(m);
        }
        synth.send(&[0xb0, 91, 0, 0xb0, 93, 0, 0xb0, 94, 127]);
        synth.note_on(0, 60, 110);
        let mut during = vec![0f32; 2 * 4410];
        synth.render_interleaved(&mut during);
        synth.all_sound_off();
        let mut after = vec![0f32; 2 * 22_050];
        synth.render_interleaved(&mut after);
        (during, after)
    }

    #[test]
    fn every_xg_variation_type_plays() {
        let none = variation_sound(&[xg(&[2, 1, 0x40, 0, 0])]);
        let types: [[u8; 2]; 34] = [
            [1, 0], [1, 1], [2, 0], [2, 1], [2, 2], [3, 0], [3, 1], [4, 0], [5, 0], [6, 0], [7, 0], [8, 0], [9, 0], [9, 1], [0x0a, 0], [0x0b, 0], [0x14, 0], [0x14, 1], [0x14, 2],
            [0x40, 0], [0x41, 0], [0x42, 0], [0x43, 0], [0x44, 0], [0x45, 0], [0x46, 0], [0x47, 0], [0x48, 0], [0x48, 8], [0x49, 0], [0x4a, 0], [0x4b, 0], [0x4c, 0], [0x4e, 0],
        ];
        let mut heard = Vec::new();
        for t in types {
            let (mut during, after) = variation_sound(&[xg(&[2, 1, 0x40, t[0], t[1]])]);
            assert!(during.iter().chain(&after).all(|x| x.is_finite() && x.abs() < 4.0), "{t:?}");
            during.extend(after);
            assert_ne!(during, [&none.0[..], &none.1[..]].concat(), "{t:?} adds something");
            // Thru and the flat EQ add the same: the rest each its own.
            if t != [0x4c, 0] {
                assert!(!heard.contains(&during), "{t:?} sounds like another");
            }
            heard.push(during);
        }
        // A delay rings on after the note; a tremolo doesn't.
        let echo = energy(&variation_sound(&[xg(&[2, 1, 0x40, 7, 0])]).1);
        let tremolo = energy(&variation_sound(&[xg(&[2, 1, 0x40, 0x46, 0])]).1);
        assert!(echo > tremolo * 10.0, "{echo} {tremolo}");
        // Return 0 silences it; sending it on to the reverb makes the reverb ring.
        assert_eq!(variation_sound(&[xg(&[2, 1, 0x40, 0x46, 0]), xg(&[2, 1, 0x56, 0])]).0, none.0);
        let quiet_reverb = [xg(&[2, 1, 0x40, 0x46, 0]), xg(&[2, 1, 0x0c, 127])];
        let mut sent = quiet_reverb.to_vec();
        sent.push(xg(&[2, 1, 0x58, 127]));
        assert!(energy(&variation_sound(&sent).1) > energy(&variation_sound(&quiet_reverb).1) + 1e-6);
    }

    #[test]
    fn xg_variation_inserted_on_one_part() {
        let render = |insert: bool, part: u8| {
            let mut out = Vec::new();
            for ch in 0..2u8 {
                let mut synth = Synth::new(22_050);
                synth.send(&XG_ON);
                synth.send(&xg(&[2, 1, 0x40, 0x49, 0]));
                if insert {
                    synth.send(&xg(&[2, 1, 0x5a, 0]));
                    synth.send(&xg(&[2, 1, 0x5b, part]));
                }
                synth.send(&[0xb0 | ch, 91, 0, 0xb0 | ch, 93, 0]);
                synth.note_on(ch, 57, 110);
                let mut buf = vec![0f32; 2 * 2205];
                synth.render_interleaved(&mut buf);
                out.push(buf);
            }
            out
        };
        let plain = render(false, 0);
        let on_one = render(true, 0);
        assert_ne!(on_one[0], plain[0], "the distortion stands in part 1's way");
        assert_eq!(on_one[1], plain[1], "part 2 is untouched");
        assert_eq!(render(true, 127), plain, "no part: nothing inserted");
        // The drive flattens the peaks: the part's loudest is lower against its level.
        let crest = |x: &[f32]| x.iter().fold(0f32, |m, s| m.max(s.abs())) / (energy(x) / x.len() as f32).sqrt();
        assert!(crest(&on_one[0]) < crest(&plain[0]), "{} {}", crest(&on_one[0]), crest(&plain[0]));
    }

    #[test]
    fn xg_drum_setup_keys() {
        let hit = |setup: &[Vec<u8>], key: u8| {
            let mut synth = Synth::new(22_050);
            synth.send(&XG_ON);
            for m in setup {
                synth.send(m);
            }
            synth.send(&[0xb9, 91, 0, 0xb9, 93, 0]);
            synth.note_on(9, key, 110);
            let mut buf = vec![0f32; 2 * 2205];
            synth.render_interleaved(&mut buf);
            buf
        };
        let kick = hit(&[], 36);
        assert!(energy(&kick) > 1e-3);
        assert_eq!(energy(&hit(&[xg(&[0x30, 36, 0x0a, 0])], 36)), 0.0, "receive note on off: silent");
        assert_eq!(hit(&[xg(&[0x30, 36, 0x0a, 0]), xg(&[0, 0, 0x7d, 0])], 36), kick, "the setup's reset brings it back");
        assert_eq!(hit(&[xg(&[0x31, 36, 0x0a, 0])], 36), kick, "setup 2 is not the drum part's");
        assert_eq!(energy(&hit(&[xg(&[8, 9, 7, 3]), xg(&[0x31, 36, 0x0a, 0])], 36)), 0.0, "part mode 3 plays setup 2");
        let half = hit(&[xg(&[0x30, 36, 0x02, 50])], 36);
        assert!((energy(&half) / energy(&kick) - 0.25).abs() < 0.01, "level 50 of 100: a quarter of the energy");
        assert_ne!(hit(&[xg(&[0x30, 36, 0x00, 64 + 12])], 36), kick, "an octave up");
        let left = hit(&[xg(&[0x30, 36, 0x04, 1])], 36);
        let (l, r): (f32, f32) = left.chunks(2).fold((0.0, 0.0), |(a, b), f| (a + f[0] * f[0], b + f[1] * f[1]));
        assert!(l > r * 100.0, "panned hard left");
        // Hi-hats: an alternate group of their own stops the closed one
        // cutting off the open.
        let hats = |setup: &[Vec<u8>]| {
            let mut synth = Synth::new(22_050);
            synth.send(&XG_ON);
            for m in setup {
                synth.send(m);
            }
            synth.note_on(9, 46, 110);
            let mut buf = vec![0f32; 2 * 441];
            synth.render_interleaved(&mut buf);
            synth.note_on(9, 42, 110);
            synth.render_interleaved(&mut buf);
            synth.active_voices()
        };
        assert_eq!(hats(&[]), 1, "the closed hi-hat chokes the open");
        assert_eq!(hats(&[xg(&[0x30, 46, 0x03, 0])]), 2, "group 0: no choke");
        // The filter, the decay, receive note off and key assign (studio4all.de's drum setup table).
        let snare = hit(&[], 38);
        let dark = hit(&[xg(&[0x30, 38, 0x0b, 0])], 38);
        assert!(energy(&dark) < energy(&snare), "the cutoff down darkens and quietens the snare's noise");
        let short = hit(&[xg(&[0x30, 36, 0x0e, 127])], 36);
        assert!(energy(&short) < energy(&kick) * 0.5, "a faster decay");
        let after_off = |setup: &[Vec<u8>], twice: bool| {
            let mut synth = Synth::new(22_050);
            synth.send(&XG_ON);
            for m in setup {
                synth.send(m);
            }
            synth.note_on(9, 49, 110);
            let mut buf = vec![0f32; 2 * 441];
            synth.render_interleaved(&mut buf);
            if twice {
                synth.note_on(9, 49, 110);
            } else {
                synth.note_off(9, 49);
            }
            synth.render_interleaved(&mut buf);
            synth.active_voices()
        };
        assert_eq!(after_off(&[], false), 1, "a cymbal rings on past its note off");
        assert_eq!(after_off(&[xg(&[0x30, 49, 0x09, 1])], false), 0, "unless its key receives note off");
        assert_eq!(after_off(&[], true), 2, "hit twice, both ring");
        assert_eq!(after_off(&[xg(&[0x30, 49, 0x08, 0])], true), 1, "key assign single: the second ends the first");
    }

    #[test]
    fn voices_stolen_are_counted_until_taken() {
        let mut synth = Synth::with_polyphony(22_050, 8);
        for key in 60..68 {
            synth.note_on(0, key, 100);
        }
        assert_eq!(synth.active_voices(), 8);
        assert_eq!(synth.take_stolen(), 0, "eight notes in eight voices steal none");
        for key in 68..73 {
            synth.note_on(0, key, 100);
        }
        assert_eq!(synth.take_stolen(), 5, "each note past the cap takes one");
        assert_eq!(synth.take_stolen(), 0, "taking the count starts it again");
        // A voice that has rung out is free again, not stolen.
        synth.all_notes_off();
        let (mut l, mut r) = (vec![0f32; 22_050 * 4], vec![0f32; 22_050 * 4]);
        synth.render(&mut l, &mut r);
        assert_eq!(synth.active_voices(), 0);
        synth.note_on(0, 60, 100);
        assert_eq!(synth.take_stolen(), 0);
    }

    #[test]
    fn raw_bytes_play_with_running_status_and_skip_what_isnt_for_a_synth() {
        let mut synth = Synth::new(22_050);
        // A clock tick, two notes on in running status, a stray data byte.
        synth.send(&[0xf8, 0x90, 60, 100, 64, 100, 0xfe]);
        assert_eq!(synth.active_voices(), 2);
        synth.send(&[0x80, 60, 0, 64, 0]);
        assert!(synth.voices().iter().all(|v| !v.active || v.released));
        // A message cut short, and nonsense: ignored.
        synth.send(&[0x90, 61]);
        synth.send(&[1, 2, 3, 0xf0, 1, 2]);
        assert_eq!(synth.instrument_name(0), "Acoustic Grand Piano");
        synth.set_instrument(0, 81, 2);
        assert_eq!(synth.instrument_name(0), "Supersaw");
        assert_eq!(synth.instrument_name(9), "Standard");
        assert_eq!(synth.instrument_name(99), "");
    }

    #[test]
    fn out_of_range_input_never_panics() {
        let mut synth = Synth::new(0);
        assert_eq!(synth.sample_rate(), MIN_RATE);
        synth.note_on(200, 200, 200);
        synth.note_off(16, 255);
        synth.control_change(17, 255, 255);
        synth.pitch_bend(0, i16::MIN);
        synth.set_channel_muted(99, true);
        synth.set_volume(f32::NAN);
        synth.fade_to(f32::INFINITY, -1.0);
        let mut out = [0f32; 64];
        synth.render_interleaved(&mut out);
        assert!(out.iter().all(|s| s.is_finite()));
        let mut p = Player::new(u32::MAX);
        assert_eq!(p.synth().sample_rate(), MAX_RATE);
        p.play();
        p.seek(f64::NAN);
        p.set_speed(f64::INFINITY);
        p.set_loop_points(Some(-1.0), Some(f64::NAN));
        assert_eq!(p.load(b"nope"), Err(Error::NotMidi));
        p.render_interleaved(&mut out);
    }

    /// A song of four quarter notes at 120 bpm, a note a half second,
    /// keys 60, 62, 64, 65, and a program change to the organ before the
    /// third: two seconds long.
    fn four_notes() -> Vec<u8> {
        let mut t = Vec::new();
        for (i, key) in [60u8, 62, 64, 65].into_iter().enumerate() {
            if i == 2 {
                t.extend_from_slice(&[0, 0xc0, 16]);
            }
            t.extend_from_slice(&[0, 0x90, key, 100, 96, 0x80, key, 0]);
        }
        file(0, &[t])
    }

    #[test]
    fn a_player_plays_pauses_and_stops() {
        let mut p = Player::new(22_050);
        p.load(&four_notes()).unwrap();
        assert!((p.duration() - 2.0).abs() < 1e-9);
        assert_eq!(p.state(), PlayState::Stopped);
        // Stopped: silence.
        assert_eq!(loudest(&render_player(&mut p, 2_000)), 0.0);
        p.play();
        assert!(loudest(&render_player(&mut p, 11_025)) > 0.01);
        assert!((p.position() - 0.5).abs() < 1e-3);
        p.pause();
        assert_eq!(loudest(&render_player(&mut p, 2_000)), 0.0);
        assert!((p.position() - 0.5).abs() < 1e-3, "paused, it holds");
        p.play();
        // Past its two seconds the last note and the reverb ring out first.
        render_player(&mut p, 10 * 22_050);
        assert!(p.is_finished() && p.state() == PlayState::Stopped);
        p.play();
        assert!(p.is_playing() && p.position() == 0.0, "played out, play starts again");
        p.stop();
        assert_eq!(p.position(), 0.0);
    }

    #[test]
    fn a_player_seeks_with_the_instruments_set_as_the_song_has_them() {
        let mut p = Player::new(22_050);
        p.load(&four_notes()).unwrap();
        p.seek(1.25);
        assert_eq!(p.synth().instrument_name(0), "Drawbar Organ");
        p.seek(0.25);
        assert_eq!(p.synth().instrument_name(0), "Acoustic Grand Piano");
        p.play();
        render_player(&mut p, 22_050 / 2);
        assert!((p.position() - 0.75).abs() < 1e-3);
    }

    /// A game holding a channel's sound (a player's instrument): the song's
    /// own program change, a seek, every loop and a GM reset keep it.
    #[test]
    fn a_held_channel_keeps_its_sound_through_loops_seeks_and_resets() {
        let mut p = Player::new(22_050);
        p.load(&four_notes()).unwrap();
        p.set_looping(true);
        p.set_channel_sound(0, Some((0, 40))); // Violin
        assert_eq!(p.channel_sound(0), Some((0, 40)));
        assert_eq!(p.synth().instrument_name(0), "Violin");
        p.play();
        // Past the song's change to the organ, and round the loop twice.
        for _ in 0..5 {
            render_player(&mut p, 22_050);
            assert_eq!(p.synth().instrument_name(0), "Violin", "at {}", p.position());
        }
        p.seek(1.5);
        assert_eq!(p.synth().instrument_name(0), "Violin", "a seek keeps it");
        p.stop();
        p.play();
        assert_eq!(p.synth().instrument_name(0), "Violin", "stop and play keep it");
        p.reset();
        assert_eq!(p.synth().instrument_name(0), "Violin", "a reset keeps it");
        // A GM reset in the song itself (F0 7E 7F 09 01 F7) keeps it too.
        let mut t = vec![0, 0xf0, 5, 0x7e, 0x7f, 0x09, 0x01, 0xf7];
        t.extend_from_slice(&[0, 0xc0, 16, 0, 0x90, 60, 100, 96, 0x80, 60, 0]);
        p.load(&file(0, &[t])).unwrap();
        p.play();
        render_player(&mut p, 22_050);
        assert_eq!(p.synth().instrument_name(0), "Violin", "after a reset and a program change in the song");
        // Other channels are the song's, and letting go gives the song its say again.
        assert_eq!(p.channel_sound(1), None);
        p.set_channel_sound(0, None);
        p.load(&four_notes()).unwrap();
        p.seek(1.25);
        assert_eq!(p.synth().instrument_name(0), "Drawbar Organ");
        p.set_channel_sound(16, Some((0, 1))); // no such channel: nothing
        assert_eq!(p.channel_sound(16), None);
    }

    #[test]
    fn a_player_loops_with_no_gap_and_from_the_right_place() {
        let mut p = Player::new(22_050);
        p.load(&four_notes()).unwrap();
        p.set_looping(true);
        p.set_loop_points(Some(1.0), None);
        assert_eq!(p.loop_points(), (1.0, 2.0));
        p.play();
        // Two seconds in, then a quarter of the way into the loop again.
        render_player(&mut p, 2 * 22_050 + 22_050 / 4);
        assert!(p.is_playing());
        assert!((p.position() - 1.25).abs() < 1e-3, "{}", p.position());
        assert_eq!(p.synth().instrument_name(0), "Drawbar Organ");
        // Never silent across the loop.
        p.seek(1.9);
        let out = render_player(&mut p, 22_050 / 5);
        for window in out.chunks(2 * 441) {
            assert!(loudest(window) > 1e-3);
        }
    }

    #[test]
    fn a_files_loop_markers_are_used() {
        let t = vec![0, 0x90, 60, 100, 96, 0xff, 0x06, 9, b'l', b'o', b'o', b'p', b'S', b't', b'a', b'r', b't', 0, 0x80, 60, 0, 0, 0x90, 62, 100, 96, 0x80, 62, 0];
        let song = Song::from_midi(&file(0, &[t])).unwrap();
        assert_eq!(song.loop_points(), Some((0.5, 1.0)));
        let mut p = Player::new(22_050);
        p.load_song(song);
        assert_eq!(p.loop_points(), (0.5, 1.0));
        p.set_loop_points(Some(0.75), Some(0.0));
        assert_eq!(p.loop_points(), (0.75, 1.0), "an end of 0 isn't one");
    }

    #[test]
    fn speed_volume_fades_and_mutes() {
        let mut p = Player::new(22_050);
        p.load(&four_notes()).unwrap();
        p.set_speed(2.0);
        p.play();
        render_player(&mut p, 22_050 / 2);
        assert!((p.position() - 1.0).abs() < 1e-3);
        p.set_volume(0.5);
        assert_eq!(p.volume(), 0.5);
        p.fade_to(0.0, 0.1);
        render_player(&mut p, 22_050 / 5);
        assert_eq!(p.volume(), 0.0);
        assert_eq!(loudest(&render_player(&mut p, 1_000)), 0.0);
        // A muted channel plays on, unheard.
        let mut p = Player::new(22_050);
        p.load(&four_notes()).unwrap();
        p.set_channel_muted(0, true);
        assert!(p.channel_muted(0));
        p.play();
        assert_eq!(loudest(&render_player(&mut p, 5_000)), 0.0);
        assert_eq!(p.synth().active_voices(), 1);
    }

    #[test]
    fn the_same_midi_makes_the_same_samples() {
        let a = render(&four_notes(), 22_050, 1.0, 60.0).unwrap();
        let b = render(&four_notes(), 22_050, 1.0, 60.0).unwrap();
        assert_eq!(a, b);
    }

    /// A tour of the banks to listen to while tuning: each patch plays a
    /// phrase, then the drum kits a beat. Writes a WAV to `OUT`:
    /// `OUT=demo.wav cargo test --release neumetik_demo -- --ignored`.
    #[test]
    #[ignore]
    fn neumetik_demo() {
        let tour: [(u8, u8); 24] = [
            (0, 0), (0, 4), (0, 16), (0, 24), (0, 33), (0, 40), (0, 48), (0, 56), (0, 65), (0, 73), (0, 88), (0, 14),
            (80, 0), (80, 5), (80, 12), (80, 15), (81, 0), (81, 2), (81, 3), (81, 10), (82, 0), (82, 3), (82, 7), (82, 11),
        ];
        let mut t = Vec::new();
        // Ticks to wait before the next event, 96 a quarter note.
        let mut wait = 0u32;
        let ev = |t: &mut Vec<u8>, wait: &mut u32, bytes: &[u8]| {
            let mut d = *wait;
            let mut v = vec![(d & 0x7f) as u8];
            d >>= 7;
            while d > 0 {
                v.insert(0, (d & 0x7f) as u8 | 0x80);
                d >>= 7;
            }
            t.extend(v);
            t.extend_from_slice(bytes);
            *wait = 0;
        };
        for (msb, program) in tour {
            ev(&mut t, &mut wait, &[0xb0, 0, msb]);
            ev(&mut t, &mut wait, &[0xc0, program]);
            let low = if matches!((msb, program), (0, 33) | (80, 12) | (81, 3) | (82, 0) | (82, 7)) { 36 } else { 60 };
            for k in [0, 4, 7, 12] {
                ev(&mut t, &mut wait, &[0x90, low + k, 100]);
                wait = 48;
                ev(&mut t, &mut wait, &[0x80, low + k, 0]);
            }
            for k in [0, 4, 7] {
                ev(&mut t, &mut wait, &[0x90, low + k, 90]);
            }
            wait = 192;
            for k in [0, 4, 7] {
                ev(&mut t, &mut wait, &[0x80, low + k, 0]);
            }
            wait = 96;
        }
        for kit in [0, 25, 30, 40] {
            ev(&mut t, &mut wait, &[0xc9, kit]);
            for step in 0..16u8 {
                let mut hits = vec![42];
                if step % 4 == 0 {
                    hits.push(36);
                }
                if step % 8 == 4 {
                    hits.push(38);
                }
                if step == 15 {
                    hits.extend([49, 39]);
                }
                for h in hits {
                    ev(&mut t, &mut wait, &[0x99, h, 110]);
                }
                wait = 24;
            }
        }
        ev(&mut t, &mut wait, &[0xb0, 123, 0]);
        let out = render(&file(0, &[t]), 44_100, 2.0, 600.0).unwrap();
        assert!(out.iter().all(|s| s.is_finite()));
        if let Ok(path) = std::env::var("OUT") {
            std::fs::write(path, normalized_wav(&out)).unwrap();
        }
    }

    /// Prints how much faster than real time a busy piece renders:
    /// `cargo test --release neumetik_speed -- --ignored --nocapture`.
    #[test]
    #[ignore]
    fn neumetik_speed() {
        let mut track = Vec::new();
        for bar in 0..64u8 {
            for (ch, program) in [(0u8, 48u8), (1, 0), (2, 81), (3, 33)] {
                track.extend_from_slice(&[0, 0xc0 | ch, program]);
                for k in [48, 52, 55, 60] {
                    track.extend_from_slice(&[0, 0x90 | ch, k + bar % 5, 90]);
                }
            }
            track.extend_from_slice(&[0, 0x99, 36, 100, 0, 0x99, 42, 80]);
            track.extend_from_slice(&[96, 0x80, 0, 0]);
        }
        let start = std::time::Instant::now();
        let out = render(&file(0, &[track]), 44_100, 2.0, 600.0).unwrap();
        let seconds = out.len() as f64 / 2.0 / 44_100.0;
        let took = start.elapsed().as_secs_f64();
        println!("{seconds:.1} s of music in {took:.2} s: {:.0}x real time", seconds / took);
    }
}
