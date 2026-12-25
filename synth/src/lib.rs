//! The General MIDI synthesizer behind the MPU-401, for engine/midi.c. The sound thread alone calls `midi_take` and `midi_render`;
//! `midi_bank` may take its time on any other.
use neumetik_midi::{SoundBank, Synth};
use std::ffi::{c_char, CStr};
use std::sync::{Arc, Mutex};

const LONGEST: usize = 4096;

pub struct Midi {
    synth: Synth,
    part: Vec<u8>,                         // the message so far
    status: u8,                            // the last channel message's, for those that leave it out
    waiting: Mutex<Option<Arc<SoundBank>>>, // read, and not yet taken up
}

/// How many data bytes follow a status byte; none is known for system exclusive.
fn follow(status: u8) -> usize {
    match status {
        0xc0..=0xdf | 0xf1 | 0xf3 => 1,
        0x80..=0xef | 0xf2 => 2,
        _ => 0,
    }
}

impl Midi {
    fn take(&mut self, b: u8) {
        if b >= 0xf8 {
            if b == 0xff {
                self.synth.send(&[b]); // the other real-time bytes are a sequencer's
            }
            return;
        }
        let exclusive = self.part.first() == Some(&0xf0);
        if b >= 0x80 {
            if exclusive && b == 0xf7 {
                self.part.push(b);
                if self.part.len() <= LONGEST {
                    self.synth.send(&self.part);
                }
                self.part.clear();
                return;
            }
            self.part.clear();
            self.status = if b < 0xf0 { b } else { 0 };
            if b == 0xf0 || follow(b) > 0 {
                self.part.push(b);
            }
            return;
        }
        if exclusive {
            if self.part.len() <= LONGEST {
                self.part.push(b);
            }
            return;
        }
        if self.part.is_empty() {
            if self.status == 0 {
                return;
            }
            self.part.push(self.status);
        }
        self.part.push(b);
        if self.part.len() > follow(self.part[0]) {
            if self.part[0] < 0xf0 {
                self.synth.send(&self.part);
            }
            self.part.clear();
        }
    }
}

#[no_mangle]
pub extern "C" fn midi_new(rate: u32) -> *mut Midi {
    Box::into_raw(Box::new(Midi { synth: Synth::new(rate), part: Vec::with_capacity(LONGEST + 2), status: 0, waiting: Mutex::new(None) }))
}
/// # Safety
/// `m` is from `midi_new` and nobody uses it any more.
#[no_mangle]
pub unsafe extern "C" fn midi_free(m: *mut Midi) {
    if !m.is_null() {
        drop(Box::from_raw(m));
    }
}
/// Reads a SoundFont; its instruments are taken up at the next `midi_render`. False when it is not there or not one.
/// # Safety
/// `m` is from `midi_new`; `path` ends in a zero.
#[no_mangle]
pub unsafe extern "C" fn midi_bank(m: *const Midi, path: *const c_char) -> bool {
    let Ok(path) = CStr::from_ptr(path).to_str() else { return false };
    let Ok(file) = std::fs::File::open(path) else { return false };
    let Ok(Ok(bank)) = SoundBank::from_reader(&mut std::io::BufReader::with_capacity(1 << 20, file)) else { return false };
    if let Ok(mut place) = (*m).waiting.lock() {
        *place = Some(Arc::new(bank));
    }
    true
}
/// The most voices at once, before the first note.
/// # Safety
/// `m` is from `midi_new`.
#[no_mangle]
pub unsafe extern "C" fn midi_voices(m: *mut Midi, most: u32) {
    (*m).synth.set_polyphony(most as usize);
}
/// One byte, as a program sends it.
/// # Safety
/// `m` is from `midi_new`; the sound thread's.
#[no_mangle]
pub unsafe extern "C" fn midi_take(m: *mut Midi, b: u8) {
    (*m).take(b);
}
/// # Safety
/// `m` is from `midi_new`; `left` and `right` hold `frames`; the sound thread's.
#[no_mangle]
pub unsafe extern "C" fn midi_render(m: *mut Midi, left: *mut f32, right: *mut f32, frames: usize) {
    let m = &mut *m;
    let new = m.waiting.try_lock().ok().and_then(|mut w| w.take());
    if new.is_some() {
        m.synth.set_sound_bank(new);
    }
    m.synth.render(std::slice::from_raw_parts_mut(left, frames), std::slice::from_raw_parts_mut(right, frames));
}
