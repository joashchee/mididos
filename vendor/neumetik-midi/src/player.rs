// Copyright 2026 ansiapps. Neumetik MIDI, MIT licensed: see LICENSE.

//! A song and the player for a game's music: play, pause, stop, seek,
//! loop (between the file's own loop points or any two you set), volume
//! and fades, speed, and channels muted for music in layers.

use crate::smf::{self, Event, Message};
use crate::synth::{State, Synth};
use crate::Error;

/// A MIDI file, read once, ready to play. Reading it allocates; playing it
/// doesn't, so a game can read songs while loading and hand them to a
/// [`Player`] later.
#[derive(Clone, Debug)]
pub struct Song {
    events: Vec<Event>,
    end: f64,
    loop_start: Option<f64>,
    loop_end: Option<f64>,
}

impl Song {
    /// Reads a Standard MIDI File (format 0, 1 or 2, or RIFF RMID).
    pub fn from_midi(bytes: &[u8]) -> Result<Song, Error> {
        let parsed = smf::parse_song(bytes)?;
        Ok(Song { events: parsed.events, end: parsed.end, loop_start: parsed.loop_start, loop_end: parsed.loop_end })
    }

    /// How long it is, in seconds, to its last End of Track.
    pub fn duration(&self) -> f64 {
        self.end
    }

    /// The program numbers the song changes to, and 0 (where every channel
    /// starts): what to keep of a large bank
    /// ([`SoundBank::from_reader_with`](crate::SoundBank::from_reader_with)).
    /// Every bank of a kept number, and the drum kit of that number, may be
    /// played, so a host keeps them all. Not the programs a game sets itself.
    pub fn programs(&self) -> [bool; 128] {
        let mut used = [false; 128];
        used[0] = true;
        for e in &self.events {
            if let Message::Channel(status, program, _) = e.message {
                if status & 0xf0 == 0xc0 {
                    used[usize::from(program & 0x7f)] = true;
                }
            }
        }
        used
    }

    /// The loop the file marks, in seconds: a `loopStart` marker (or
    /// CC 111) and a `loopEnd` marker, or the end if it marks a start only.
    pub fn loop_points(&self) -> Option<(f64, f64)> {
        let start = self.loop_start?;
        Some((start, self.loop_end.unwrap_or(self.end)))
    }
}

/// Whether a [`Player`] is playing.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
pub enum PlayState {
    /// Not playing: never started, stopped, or played to its end.
    Stopped,
    Playing,
    /// Held where it was, silent, until [`Player::play`].
    Paused,
}

/// After a song's last event, what still rings (releases, the last hits, the
/// reverb) is played out: until it has stayed under `TAIL_QUIET` for a
/// quarter of a second, and never more than `TAIL_MOST` seconds, the last
/// `TAIL_FADE` of them faded.
const TAIL_QUIET: f32 = 2.5e-4;
const TAIL_MOST: f64 = 8.0;
const TAIL_FADE: f64 = 1.0;

/// Plays a [`Song`] through a [`Synth`]. Load a song, call
/// [`play`](Player::play), and call [`render`](Player::render) (or
/// [`render_interleaved`](Player::render_interleaved),
/// [`render_i16`](Player::render_i16)) for every buffer of sound.
///
/// Nothing it does while rendering allocates, locks or panics. It isn't
/// shared between threads by itself: call it from one thread at a time
/// (in most engines, the game loop that fills the audio stream).
pub struct Player {
    synth: Synth,
    rate: f64,
    song: Option<Song>,
    /// The next event to play, and the song's time, in seconds.
    cursor: usize,
    at: f64,
    state: PlayState,
    finished: bool,
    /// Past the song's end, its ring dying away: the frames of it played,
    /// and how many of the latest were quiet.
    tail: Option<(u64, u64)>,
    looping: bool,
    /// Loop points set by the game, over the song's own.
    loop_start: Option<f64>,
    loop_end: Option<f64>,
    /// Where the loop starts, worked out when the loop is set: the time,
    /// the next event there, and the channels as they stand there.
    loop_from: (f64, usize, State),
    speed: f64,
    /// Each channel's sound held by the game (bank, program): the song's own
    /// program changes and bank selects on it are passed over, and it is set
    /// again after every seek, loop and reset.
    held: [Option<(u8, u8)>; 16],
}

/// The held sounds sent to the synthesizer (after its channels were set
/// from the song, or reset).
fn apply_held(synth: &mut Synth, held: &[Option<(u8, u8)>; 16]) {
    for (ch, h) in held.iter().enumerate() {
        if let Some((bank, program)) = *h {
            synth.set_instrument(ch as u8, bank, program);
        }
    }
}

/// Whether a song's message would change the sound of a held channel.
fn changes_held(held: &[Option<(u8, u8)>; 16], message: &Message) -> bool {
    match *message {
        Message::Channel(status, data, _) => {
            held[usize::from(status & 0x0f)].is_some() && (status & 0xf0 == 0xc0 || (status & 0xf0 == 0xb0 && (data == 0 || data == 32)))
        }
        Message::SysEx(_) => false,
    }
}

impl Player {
    /// A player at `sample_rate` frames a second.
    pub fn new(sample_rate: u32) -> Player {
        let synth = Synth::new(sample_rate);
        Player {
            rate: f64::from(synth.sample_rate()),
            synth,
            song: None,
            cursor: 0,
            at: 0.0,
            state: PlayState::Stopped,
            finished: false,
            tail: None,
            looping: false,
            loop_start: None,
            loop_end: None,
            loop_from: (0.0, 0, State::new()),
            speed: 1.0,
            held: [None; 16],
        }
    }

    /// Reads a MIDI file and loads it, stopped at its start. The game's
    /// loop points are cleared; looping stays as it was.
    pub fn load(&mut self, bytes: &[u8]) -> Result<(), Error> {
        self.load_song(Song::from_midi(bytes)?);
        Ok(())
    }

    /// Loads a song already read, stopped at its start, and hands back the
    /// one it replaces.
    pub fn load_song(&mut self, song: Song) -> Option<Song> {
        let old = self.song.replace(song);
        self.loop_start = None;
        self.loop_end = None;
        self.stop();
        self.refresh_loop();
        old
    }

    /// Takes the song out, stopping.
    pub fn unload(&mut self) -> Option<Song> {
        self.stop();
        self.song.take()
    }

    pub fn song(&self) -> Option<&Song> {
        self.song.as_ref()
    }

    /// Plays: from where it's paused or stopped, or from the start if it
    /// played to its end.
    pub fn play(&mut self) {
        if self.song.is_none() {
            return;
        }
        if self.finished {
            self.seek(0.0);
        }
        self.state = PlayState::Playing;
    }

    /// Holds it where it is, silent. [`play`](Player::play) carries on.
    pub fn pause(&mut self) {
        if self.state == PlayState::Playing {
            self.state = PlayState::Paused;
        }
    }

    /// Stops, silences it and goes back to the start.
    pub fn stop(&mut self) {
        self.state = PlayState::Stopped;
        self.seek(0.0);
    }

    pub fn state(&self) -> PlayState {
        self.state
    }

    pub fn is_playing(&self) -> bool {
        self.state == PlayState::Playing
    }

    /// Whether it played to its end, what was still ringing there included
    /// (and isn't looping); [`play`](Player::play) starts it again.
    pub fn is_finished(&self) -> bool {
        self.finished
    }

    /// Goes to `seconds` into the song: what's sounding stops, and every
    /// channel's instrument and controllers are set as the song has them
    /// there. Playing or paused, it stays so.
    pub fn seek(&mut self, seconds: f64) {
        let end = self.duration();
        let t = if seconds.is_finite() { seconds.clamp(0.0, end) } else { 0.0 };
        let (cursor, state) = self.chase(t);
        self.synth.all_sound_off();
        self.synth.set_state(state);
        apply_held(&mut self.synth, &self.held);
        self.cursor = cursor;
        self.at = t;
        self.finished = false;
        self.tail = None;
    }

    /// Where it's got to in the song, in seconds.
    pub fn position(&self) -> f64 {
        self.at
    }

    /// The song's length in seconds (0 with none loaded).
    pub fn duration(&self) -> f64 {
        self.song.as_ref().map_or(0.0, Song::duration)
    }

    /// Loops the song (or stops looping), between its loop points.
    pub fn set_looping(&mut self, looping: bool) {
        self.looping = looping;
    }

    pub fn is_looping(&self) -> bool {
        self.looping
    }

    /// Sets where the loop starts and ends, in seconds, over the file's own
    /// loop points; `None` for either goes back to the file's (or the
    /// song's start and end).
    pub fn set_loop_points(&mut self, start: Option<f64>, end: Option<f64>) {
        self.loop_start = start.filter(|s| s.is_finite() && *s >= 0.0);
        self.loop_end = end.filter(|e| e.is_finite() && *e > 0.0);
        self.refresh_loop();
    }

    /// Where the loop starts and ends, in seconds, as it will play.
    pub fn loop_points(&self) -> (f64, f64) {
        let Some(song) = &self.song else { return (0.0, 0.0) };
        let file = song.loop_points();
        let start = self.loop_start.or(file.map(|f| f.0)).unwrap_or(0.0).min(song.end);
        let end = self.loop_end.or(file.map(|f| f.1)).unwrap_or(song.end).min(song.end);
        if end > start {
            (start, end)
        } else {
            (0.0, song.end)
        }
    }

    /// Plays faster or slower (1 as written, 0.25 to 4), its pitch kept.
    pub fn set_speed(&mut self, speed: f64) {
        self.speed = if speed.is_finite() { speed.clamp(0.25, 4.0) } else { 1.0 };
    }

    pub fn speed(&self) -> f64 {
        self.speed
    }

    /// The overall volume, 0 to 1 (up to 4 for quiet music).
    pub fn set_volume(&mut self, volume: f32) {
        self.synth.set_volume(volume);
    }

    pub fn volume(&self) -> f32 {
        self.synth.volume()
    }

    /// Fades the volume to `volume` over `seconds`: 0 to fade out (it keeps
    /// playing, silent), back to 1 to fade in.
    pub fn fade_to(&mut self, volume: f32, seconds: f32) {
        self.synth.fade_to(volume, seconds);
    }

    /// Mutes or unmutes a channel (0 to 15; 9 is the drums). It plays on,
    /// unheard, so it comes back in time: for music in layers.
    pub fn set_channel_muted(&mut self, channel: u8, muted: bool) {
        self.synth.set_channel_muted(channel, muted);
    }

    pub fn channel_muted(&self, channel: u8) -> bool {
        self.synth.channel_muted(channel)
    }

    /// Holds a channel (0 to 15; 9 is the drums, where `program` is the kit)
    /// on a sound, from now on: bank 0 is General MIDI, 1 to 63 the GS
    /// variations, 80 to 82 the classic banks. The song's own program changes
    /// and bank selects on it are passed over, and it keeps the sound through
    /// play, seek, every loop and a reset, in the song or by the game. A game
    /// gives a player's music the instrument they hold this way. It stays
    /// held when another song is loaded. `None` lets the song choose again
    /// (from its next program change, or the next seek).
    pub fn set_channel_sound(&mut self, channel: u8, sound: Option<(u8, u8)>) {
        let Some(h) = self.held.get_mut(usize::from(channel)) else { return };
        *h = sound.map(|(bank, program)| (bank.min(127), program.min(127)));
        if let Some((bank, program)) = *h {
            self.synth.set_instrument(channel, bank, program);
        }
    }

    /// The sound a channel is held on, or `None`.
    pub fn channel_sound(&self, channel: u8) -> Option<(u8, u8)> {
        self.held.get(usize::from(channel)).copied().flatten()
    }

    /// Every channel back to General MIDI's defaults, and silence; the held
    /// sounds stay held.
    pub fn reset(&mut self) {
        self.synth.reset();
        apply_held(&mut self.synth, &self.held);
    }

    /// Plays through a SoundFont or DLS bank, or with `None`, Neumetik's
    /// own instruments: [`Synth::set_sound_bank`].
    pub fn set_sound_bank(&mut self, bank: Option<std::sync::Arc<crate::SoundBank>>) {
        self.synth.set_sound_bank(bank);
    }

    /// The synthesizer it plays through: what a channel plays, how many
    /// voices are sounding.
    pub fn synth(&self) -> &Synth {
        &self.synth
    }

    /// The synthesizer it plays through, to play notes over the music (a
    /// sound effect, a sting) or change an instrument.
    pub fn synth_mut(&mut self) -> &mut Synth {
        &mut self.synth
    }

    /// Renders the next frames into `left` and `right` (the shorter's
    /// length), playing the song's events on their frames. Never past full
    /// scale: a loud song's peaks are rounded off ([`soft_knee`]), and
    /// everything under 0.9 is as the synthesizer made it.
    pub fn render(&mut self, left: &mut [f32], right: &mut [f32]) {
        self.render_unlimited(left, right);
        let n = left.len().min(right.len());
        crate::output::soft_knee(&mut left[..n]);
        crate::output::soft_knee(&mut right[..n]);
    }

    fn render_unlimited(&mut self, left: &mut [f32], right: &mut [f32]) {
        let n = left.len().min(right.len());
        let mut done = 0;
        while done < n {
            if self.state == PlayState::Paused {
                left[done..n].fill(0.0);
                right[done..n].fill(0.0);
                return;
            }
            let Some(next) = (if self.state == PlayState::Playing { self.advance() } else { None }) else {
                // Stopped: what's still ringing, and any notes played live.
                self.synth.render(&mut left[done..n], &mut right[done..n]);
                self.ring_out(&mut left[done..n], &mut right[done..n]);
                return;
            };
            let frames = ((next - self.at) * self.rate / self.speed).ceil().max(1.0);
            let step = (n - done).min(frames as usize);
            self.synth.render(&mut left[done..done + step], &mut right[done..done + step]);
            self.at += step as f64 * self.speed / self.rate;
            done += step;
        }
    }

    /// Renders interleaved stereo, left then right: `out.len() / 2` frames.
    pub fn render_interleaved(&mut self, out: &mut [f32]) {
        crate::output::interleaved(out, |l, r| self.render(l, r));
    }

    /// Renders interleaved stereo as 16-bit samples, clipped at full scale.
    pub fn render_i16(&mut self, out: &mut [i16]) {
        crate::output::interleaved_i16(out, |l, r| self.render(l, r));
    }

    /// Plays the events that are due, loops if it's time, and says when the
    /// next thing happens; `None` once it's played to its end.
    fn advance(&mut self) -> Option<f64> {
        self.song.as_ref()?;
        let (_, loop_end) = self.loop_points();
        if self.looping && self.at >= loop_end {
            let (start, cursor, state) = self.loop_from;
            // Notes held over the end are let go; the channels go back to
            // how they stand at the loop's start.
            self.synth.all_notes_off();
            self.synth.set_state(state);
            apply_held(&mut self.synth, &self.held);
            self.cursor = cursor;
            self.at = start + (self.at - loop_end).min(loop_end - start);
        }
        let song = self.song.as_ref()?;
        while let Some(e) = song.events.get(self.cursor).filter(|e| e.seconds <= self.at) {
            self.cursor += 1;
            if changes_held(&self.held, &e.message) {
                continue;
            }
            self.synth.message(&e.message);
            if matches!(e.message, Message::SysEx(_)) {
                // A GM, GS or XG reset in the song sets every channel's sound back: the held ones go on.
                apply_held(&mut self.synth, &self.held);
            }
        }
        let end = if self.looping { loop_end } else { song.end };
        if !self.looping && self.at >= song.end && self.cursor >= song.events.len() {
            if self.tail.is_none() {
                // Keys still down, or held by the pedal, are let go.
                for ch in 0..16 {
                    self.synth.message(&Message::Channel(0xb0 | ch, 64, 0));
                }
                self.synth.all_notes_off();
                self.tail = Some((0, 0));
            }
            return None;
        }
        Some(song.events.get(self.cursor).map_or(end, |e| e.seconds.min(end)))
    }

    /// Counts what has just been rendered past the end of the song, and
    /// finishes it once that has died away.
    fn ring_out(&mut self, left: &mut [f32], right: &mut [f32]) {
        if self.state != PlayState::Playing {
            return;
        }
        let Some((mut age, mut quiet)) = self.tail else { return };
        let (most, fade) = ((TAIL_MOST * self.rate) as u64, (TAIL_FADE * self.rate) as u64);
        for (l, r) in left.iter_mut().zip(right.iter_mut()) {
            let gain = (most.saturating_sub(age) as f32 / fade as f32).min(1.0);
            *l *= gain;
            *r *= gain;
            quiet = if l.abs() < TAIL_QUIET && r.abs() < TAIL_QUIET { quiet + 1 } else { 0 };
            age += 1;
        }
        if quiet >= (self.rate / 4.0) as u64 || age >= most {
            self.tail = None;
            self.state = PlayState::Stopped;
            self.finished = true;
        } else {
            self.tail = Some((age, quiet));
        }
    }

    /// The next event at `t`, and the channels as they stand there.
    fn chase(&self, t: f64) -> (usize, State) {
        let mut state = State::new();
        let Some(song) = &self.song else { return (0, state) };
        let mut cursor = 0;
        for e in song.events.iter().take_while(|e| e.seconds < t) {
            state.chase(&e.message);
            cursor += 1;
        }
        (cursor, state)
    }

    fn refresh_loop(&mut self) {
        let (start, _) = self.loop_points();
        let (cursor, state) = self.chase(start);
        self.loop_from = (start, cursor, state);
    }
}

#[cfg(test)]
mod end_tests {
    use super::*;

    /// A format 0 file whose note off and end of track fall together, a quarter at 120 bpm after the note on.
    fn cut_short() -> Vec<u8> {
        let track = [0, 0xc0, 48, 0, 0x90, 60, 100, 96, 0x80, 60, 0, 0, 0xff, 0x2f, 0];
        let mut f = b"MThd\0\0\0\x06\0\0\0\x01\0\x60MTrk".to_vec();
        f.extend((track.len() as u32).to_be_bytes());
        f.extend(track);
        f
    }

    #[test]
    fn what_rings_at_the_end_is_played_out() {
        let mut p = Player::new(44_100);
        p.load(&cut_short()).unwrap();
        p.play();
        let (mut l, mut r) = (vec![0.0f32; 512], vec![0.0f32; 512]);
        let (mut frames, mut after_end, mut last) = (0u64, 0.0f32, 0.0f32);
        while !p.is_finished() {
            p.render(&mut l, &mut r);
            if frames >= 22_050 {
                after_end = l.iter().fold(after_end, |m, x| m.max(x.abs()));
            }
            last = l.iter().fold(0.0f32, |m, x| m.max(x.abs()));
            frames += 512;
            assert!(frames < 44_100 * 10, "it never finished");
        }
        assert!(after_end > 0.01, "nothing rang after the end: {after_end}");
        assert!(last < 1e-3, "it stopped while still sounding: {last}");
        assert_eq!(p.state(), PlayState::Stopped);
    }
}
