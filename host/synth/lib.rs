// The built-in synthesizer's C calls (host/linux/synth.h). One thread at a time uses a synthesizer: host/linux/synth.c's.
// SPDX-License-Identifier: GPL-2.0-or-later WITH LicenseRef-mididos-host-exception
use neumetik_midi::{Cores, SoundBank, Synth, MAX_RATE, MIN_RATE};
use std::ffi::{c_char, CStr};
use std::sync::Arc;

const SYSEX_MOST: usize = 4096; // a longer system exclusive message is skipped

/// A synthesizer and the message being put together from the bytes a DOS program sends one at a time.
pub struct NmidiSynth {
    synth: Synth,
    message: Vec<u8>,
    running: u8,     // the last channel status, for running status
    wants: usize,    // data bytes still to come for the message being built
    in_sysex: bool,
}

impl NmidiSynth {
    fn byte(&mut self, b: u8) {
        if b >= 0xf8 {
            // real time: one byte, between any others; only System Reset matters to a synthesizer
            if b == 0xff {
                self.synth.send(&[0xff]);
            }
            return;
        }
        if self.in_sysex {
            if b == 0xf7 {
                self.message.push(b);
                if self.message.len() <= SYSEX_MOST {
                    self.synth.send(&self.message);
                }
                self.in_sysex = false;
                self.message.clear();
            } else if b & 0x80 != 0 {
                // a status byte ends an unfinished system exclusive message, which is dropped
                self.in_sysex = false;
                self.message.clear();
                self.byte(b);
            } else if self.message.len() <= SYSEX_MOST {
                self.message.push(b);
            }
            return;
        }
        if b & 0x80 != 0 {
            self.message.clear();
            match b {
                0xf0 => {
                    self.in_sysex = true;
                    self.message.push(b);
                    self.running = 0;
                }
                0xf1..=0xf7 => {
                    // system common: not for a synthesizer; its data bytes are skipped
                    self.running = 0;
                    self.wants = match b {
                        0xf1 | 0xf3 => 1,
                        0xf2 => 2,
                        _ => 0,
                    };
                }
                _ => {
                    self.running = b;
                    self.message.push(b);
                    self.wants = if matches!(b & 0xf0, 0xc0 | 0xd0) { 1 } else { 2 };
                }
            }
            return;
        }
        // a data byte
        if self.message.is_empty() {
            if self.running == 0 {
                self.wants = self.wants.saturating_sub(1); // a system common message's, or stray
                return;
            }
            self.message.push(self.running);
            self.wants = if matches!(self.running & 0xf0, 0xc0 | 0xd0) { 1 } else { 2 };
        }
        self.message.push(b);
        self.wants -= 1;
        if self.wants == 0 {
            self.synth.send(&self.message);
            self.message.clear();
        }
    }
}

/// A synthesizer at `rate` frames a second (clamped to what it takes). Never NULL.
#[no_mangle]
pub extern "C" fn nmidi_new(rate: u32) -> *mut NmidiSynth {
    let synth = Synth::new(rate.clamp(MIN_RATE, MAX_RATE));
    Box::into_raw(Box::new(NmidiSynth { synth, message: Vec::with_capacity(SYSEX_MOST + 2), running: 0, wants: 0, in_sysex: false }))
}

/// # Safety
/// `s` from `nmidi_new`, not used after.
#[no_mangle]
pub unsafe extern "C" fn nmidi_free(s: *mut NmidiSynth) {
    if !s.is_null() {
        drop(Box::from_raw(s));
    }
}

/// MIDI bytes as a DOS program sends them: a message may come over many calls.
/// # Safety
/// `s` from `nmidi_new`; `data` holds `n` bytes.
#[no_mangle]
pub unsafe extern "C" fn nmidi_bytes(s: *mut NmidiSynth, data: *const u8, n: usize) {
    let (Some(s), false) = (s.as_mut(), data.is_null()) else { return };
    for &b in std::slice::from_raw_parts(data, n) {
        s.byte(b);
    }
}

/// The voices are rendered on `workers` threads besides the caller's; the sound is the same. The threads take the caller's
/// priority and cores. 0: the caller alone.
/// # Safety
/// `s` from `nmidi_new`.
#[no_mangle]
pub unsafe extern "C" fn nmidi_cores(s: *mut NmidiSynth, workers: usize) {
    if let Some(s) = s.as_mut() {
        s.synth.set_cores((workers > 0).then(|| Arc::new(Cores::new(workers))));
    }
}

/// Every note stops at once (the reverb's tail fades, so there is no click), and the message being built is dropped.
/// # Safety
/// `s` from `nmidi_new`.
#[no_mangle]
pub unsafe extern "C" fn nmidi_silence(s: *mut NmidiSynth) {
    if let Some(s) = s.as_mut() {
        s.synth.all_sound_off();
        s.message.clear();
        s.in_sysex = false;
        s.running = 0;
    }
}

/// The next `frames` frames, as separate left and right floats.
/// # Safety
/// `s` from `nmidi_new`; `left` and `right` hold `frames` floats each.
#[no_mangle]
pub unsafe extern "C" fn nmidi_render(s: *mut NmidiSynth, left: *mut f32, right: *mut f32, frames: usize) {
    let Some(s) = s.as_mut() else { return };
    if left.is_null() || right.is_null() {
        return;
    }
    let l = std::slice::from_raw_parts_mut(left, frames);
    let r = std::slice::from_raw_parts_mut(right, frames);
    s.synth.render(l, r);
}

/// A sound bank read from a file, to hand to a synthesizer (on any thread).
pub struct NmidiBank(Arc<SoundBank>);

/// Reads a SoundFont 2 or DLS file. NULL when it cannot be read or is not a bank.
/// # Safety
/// `path` is a NUL-terminated path.
#[no_mangle]
pub unsafe extern "C" fn nmidi_bank_load(path: *const c_char) -> *mut NmidiBank {
    if path.is_null() {
        return std::ptr::null_mut();
    }
    let Ok(path) = CStr::from_ptr(path).to_str() else { return std::ptr::null_mut() };
    let Ok(mut file) = std::fs::File::open(path) else { return std::ptr::null_mut() };
    match SoundBank::from_reader(&mut std::io::BufReader::with_capacity(1 << 20, &mut file)) {
        Ok(Ok(bank)) => Box::into_raw(Box::new(NmidiBank(Arc::new(bank)))),
        _ => std::ptr::null_mut(),
    }
}

/// The bytes a bank holds in memory.
/// # Safety
/// `b` from `nmidi_bank_load`.
#[no_mangle]
pub unsafe extern "C" fn nmidi_bank_bytes(b: *const NmidiBank) -> usize {
    b.as_ref().map_or(0, |b| b.0.memory_bytes())
}

/// The synthesizer plays the bank's instruments from its next note on (its own fill in what the bank lacks). Takes `b`.
/// # Safety
/// `s` from `nmidi_new`, `b` from `nmidi_bank_load`, neither used by another thread now; `b` not used after.
#[no_mangle]
pub unsafe extern "C" fn nmidi_set_bank(s: *mut NmidiSynth, b: *mut NmidiBank) {
    if b.is_null() {
        return;
    }
    let bank = Box::from_raw(b);
    if let Some(s) = s.as_mut() {
        s.synth.set_sound_bank(Some(bank.0));
    }
}

/// # Safety
/// `b` from `nmidi_bank_load`, not used after.
#[no_mangle]
pub unsafe extern "C" fn nmidi_bank_free(b: *mut NmidiBank) {
    if !b.is_null() {
        drop(Box::from_raw(b));
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn loudest(s: *mut NmidiSynth, frames: usize) -> f32 {
        let (mut l, mut r) = (vec![0.0f32; frames], vec![0.0f32; frames]);
        unsafe { nmidi_render(s, l.as_mut_ptr(), r.as_mut_ptr(), frames) };
        l.iter().chain(r.iter()).fold(0.0, |m, x| m.max(x.abs()))
    }

    fn send(s: *mut NmidiSynth, bytes: &[u8]) {
        unsafe { nmidi_bytes(s, bytes.as_ptr(), bytes.len()) };
    }

    #[test]
    fn a_note_sent_a_byte_at_a_time_sounds() {
        let s = nmidi_new(48000);
        assert_eq!(loudest(s, 4800), 0.0, "silent before any note");
        for b in [0x90u8, 60, 100] {
            send(s, &[b]);
        }
        assert!(loudest(s, 4800) > 0.01, "the note sounds");
        unsafe { nmidi_silence(s) };
        loudest(s, 96000); // the reverb's tail fades
        assert!(loudest(s, 4800) < 0.001, "silence stops it");
        unsafe { nmidi_free(s) };
    }

    #[test]
    fn on_two_cores_it_sounds_the_same() {
        let (one, two) = (nmidi_new(48000), nmidi_new(48000));
        unsafe { nmidi_cores(two, 1) };
        for s in [one, two] {
            for key in 40..72u8 {
                send(s, &[0x90, key, 100]);
            }
        }
        for _ in 0..40 {
            let mut b = [[0.0f32; 256]; 4];
            let [l1, r1, l2, r2] = &mut b;
            unsafe { nmidi_render(one, l1.as_mut_ptr(), r1.as_mut_ptr(), 256) };
            unsafe { nmidi_render(two, l2.as_mut_ptr(), r2.as_mut_ptr(), 256) };
            assert!(l1 == l2 && r1 == r2);
        }
        unsafe { nmidi_free(one) };
        unsafe { nmidi_free(two) };
    }

    #[test]
    fn running_status_and_real_time_bytes_between() {
        let s = nmidi_new(48000);
        send(s, &[0x90, 60, 100, 0xf8, 64, 100]); // a clock byte inside the second note, running status
        assert!(loudest(s, 4800) > 0.01);
        send(s, &[0x80, 60, 0, 64, 0]);
        loudest(s, 48000); // the release dies away
        assert!(loudest(s, 4800) < 0.001, "both notes were let go by running status");
        unsafe { nmidi_free(s) };
    }

    #[test]
    fn a_missing_or_wrong_bank_is_null() {
        let missing = std::ffi::CString::new("/nowhere/none.sf2").unwrap();
        assert!(unsafe { nmidi_bank_load(missing.as_ptr()) }.is_null());
        let not_a_bank = std::ffi::CString::new(concat!(env!("CARGO_MANIFEST_DIR"), "/lib.rs")).unwrap();
        assert!(unsafe { nmidi_bank_load(not_a_bank.as_ptr()) }.is_null());
    }

    #[test]
    fn sysex_split_over_calls_and_a_stray_data_byte() {
        let s = nmidi_new(48000);
        send(s, &[0x40, 0x41]); // stray data bytes: nothing
        send(s, &[0xf0, 0x7e, 0x7f]);
        send(s, &[0x09, 0x01, 0xf7]); // General MIDI on
        send(s, &[0x91, 62, 90]);
        assert!(loudest(s, 4800) > 0.01, "the note after the system exclusive message sounds");
        unsafe { nmidi_free(s) };
    }
}
