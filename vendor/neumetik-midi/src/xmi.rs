// Copyright 2026 ansiapps. Neumetik MIDI, MIT licensed: see LICENSE.

//! **XMIDI (`.xmi`)**, the Miles Sound System's IFF MIDI, turned into a Standard MIDI File, from the format's published descriptions.
//!
//! The file is IFF (big-endian chunk lengths): an optional `FORM XDIR` (its `INFO` says how many sequences), then a `CAT ` of `FORM XMID`
//! sequences (or a lone `FORM XMID`), each holding optional `TIMB` and `RBRN` chunks and the events in `EVNT`. The events are MIDI's with
//! three differences: a delay is the sum of the bytes under 0x80 before an event (no variable-length deltas), there is no running status,
//! and a note-on carries its length as a variable-length number after its velocity (there are no note-offs). Time runs at 120 ticks a
//! second, whatever the file's tempo events say (Miles ignores them), so the MIDI file has 60 ticks a quarter at 120 a minute and its
//! tempo events are dropped. The first sequence is converted; [`sequences`] says how many there are.

/// How many sequences an XMIDI file holds (0 when it isn't one).
pub fn sequences(data: &[u8]) -> usize {
    find_xmid(data).len()
}

/// Whether `data` is an XMIDI file.
pub fn looks_like(data: &[u8]) -> bool {
    data.starts_with(b"FORM") && matches!(data.get(8..12), Some(b"XDIR" | b"XMID"))
}

fn be32(b: &[u8], i: usize) -> Option<usize> {
    Some(u32::from_be_bytes(b.get(i..i + 4)?.try_into().ok()?) as usize)
}

/// Every `FORM XMID`'s body (its chunks), in order, found anywhere in the file's top-level chunks and `CAT `s.
fn find_xmid(data: &[u8]) -> Vec<&[u8]> {
    let mut out = Vec::new();
    let mut at = 0;
    while at + 12 <= data.len() {
        let Some(len) = be32(data, at + 4) else { break };
        let end = (at + 8 + len).min(data.len());
        match (&data[at..at + 4], &data[at + 8..at + 12]) {
            (b"FORM", b"XMID") => out.push(&data[at + 12..end]),
            (b"CAT ", _) => out.extend(find_xmid(&data[at + 12..end])),
            _ => {}
        }
        at = at + 8 + len + (len & 1);
    }
    out
}

fn vlq(d: &[u8], at: &mut usize) -> Option<u32> {
    let mut v = 0u32;
    for _ in 0..4 {
        let b = *d.get(*at)?;
        *at += 1;
        v = v << 7 | u32::from(b & 0x7f);
        if b & 0x80 == 0 {
            return Some(v);
        }
    }
    None
}

fn put_vlq(out: &mut Vec<u8>, v: u32) {
    let mut bytes = vec![(v & 0x7f) as u8];
    let mut v = v >> 7;
    while v > 0 {
        bytes.push((v & 0x7f) as u8 | 0x80);
        v >>= 7;
    }
    bytes.reverse();
    out.extend_from_slice(&bytes);
}

/// The first sequence as a Standard MIDI File (format 0). `Err` says why it can't be.
pub fn to_smf(data: &[u8]) -> Result<Vec<u8>, String> {
    if !looks_like(data) {
        return Err("it isn't an XMIDI file".into());
    }
    let seq = *find_xmid(data).first().ok_or("an XMIDI file with no sequence in it")?;
    // the EVNT chunk
    let mut at = 0;
    let mut evnt = None;
    while at + 8 <= seq.len() {
        let len = be32(seq, at + 4).unwrap_or(0);
        let end = (at + 8 + len).min(seq.len());
        if &seq[at..at + 4] == b"EVNT" {
            evnt = Some(&seq[at + 8..end]);
        }
        at = at + 8 + len + (len & 1);
    }
    let d = evnt.ok_or("an XMIDI sequence with no EVNT chunk")?;
    // (time, order: 0 a note-off before anything at the same time, 1 the rest; the bytes)
    let mut events: Vec<(u64, u8, Vec<u8>)> = Vec::new();
    let mut now = 0u64;
    let mut i = 0;
    while i < d.len() {
        let b = d[i];
        if b < 0x80 {
            now += u64::from(b);
            i += 1;
            continue;
        }
        let status = b;
        i += 1;
        match status & 0xf0 {
            0x90 => {
                let (Some(&key), Some(&vel)) = (d.get(i), d.get(i + 1)) else { break };
                i += 2;
                let Some(len) = vlq(d, &mut i) else { break };
                events.push((now, 1, vec![status, key, vel]));
                // a velocity of 0 is already an off
                if vel > 0 {
                    events.push((now + u64::from(len), 0, vec![0x80 | (status & 15), key, 64]));
                }
            }
            0x80 | 0xa0 | 0xb0 | 0xe0 => {
                let Some(two) = d.get(i..i + 2) else { break };
                events.push((now, 1, vec![status, two[0], two[1]]));
                i += 2;
            }
            0xc0 | 0xd0 => {
                let Some(&one) = d.get(i) else { break };
                events.push((now, 1, vec![status, one]));
                i += 1;
            }
            _ => match status {
                0xf0 | 0xf7 => {
                    let Some(n) = vlq(d, &mut i) else { break };
                    let Some(body) = d.get(i..i + n as usize) else { break };
                    let mut e = vec![status];
                    put_vlq(&mut e, n);
                    e.extend_from_slice(body);
                    events.push((now, 1, e));
                    i += n as usize;
                }
                0xff => {
                    let Some(&kind) = d.get(i) else { break };
                    i += 1;
                    let Some(n) = vlq(d, &mut i) else { break };
                    let Some(body) = d.get(i..i + n as usize) else { break };
                    i += n as usize;
                    if kind == 0x2f {
                        break;
                    }
                    // tempo is fixed at 120 ticks a second: its events are left out
                    if kind != 0x51 {
                        let mut e = vec![0xff, kind];
                        put_vlq(&mut e, n);
                        e.extend_from_slice(body);
                        events.push((now, 1, e));
                    }
                }
                _ => return Err(format!("XMIDI: a status byte 0x{status:02x} it doesn't have, at byte {} of its events", i - 1)),
            },
        }
    }
    if !events.iter().any(|e| e.2[0] & 0xf0 == 0x90) {
        return Err("an XMIDI sequence with no notes".into());
    }
    events.sort_by_key(|e| (e.0, e.1));
    let mut track = Vec::new();
    // 120 ticks a second: 500000 us a quarter at 60 ticks a quarter
    track.extend_from_slice(&[0, 0xff, 0x51, 3, 0x07, 0xa1, 0x20]);
    let mut last = 0u64;
    for (t, _, e) in &events {
        put_vlq(&mut track, (t - last).min(0x0fff_ffff) as u32);
        last = *t;
        track.extend_from_slice(e);
    }
    track.extend_from_slice(&[0, 0xff, 0x2f, 0]);
    let mut out = b"MThd\0\0\0\x06\0\0\0\x01\0\x3c".to_vec();
    out.extend_from_slice(b"MTrk");
    out.extend_from_slice(&(track.len() as u32).to_be_bytes());
    out.extend_from_slice(&track);
    Ok(out)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn chunk(id: &[u8], body: &[u8]) -> Vec<u8> {
        let mut c = id.to_vec();
        c.extend_from_slice(&(body.len() as u32).to_be_bytes());
        c.extend_from_slice(body);
        if body.len() & 1 == 1 {
            c.push(0);
        }
        c
    }

    fn xmi(events: &[u8]) -> Vec<u8> {
        let mut info = b"XDIR".to_vec();
        info.extend(chunk(b"INFO", &[1, 0]));
        let mut seq = b"XMID".to_vec();
        seq.extend(chunk(b"EVNT", events));
        let mut cat = b"XMID".to_vec();
        cat.extend(chunk(b"FORM", &seq));
        let mut f = chunk(b"FORM", &info);
        f.extend(chunk(b"CAT ", &cat));
        f
    }

    #[test]
    fn notes_carry_their_lengths_and_delays_add_up() {
        // a program, then C for 60 ticks; a delay of 127 + 3 ticks; E for 0x81 0x00 = 128 ticks; a tempo event (dropped); the end
        let f = xmi(&[0xc0, 5, 0x90, 60, 100, 60, 127, 3, 0x90, 64, 90, 0x81, 0x00, 0xff, 0x51, 3, 1, 2, 3, 0xff, 0x2f, 0]);
        assert!(looks_like(&f));
        assert_eq!(sequences(&f), 1);
        let smf = to_smf(&f).unwrap();
        assert!(smf.starts_with(b"MThd") && smf[12..14] == [0, 60]);
        let track = &smf[22..];
        // tempo, program, on C, off C at 60, on E at 130, off E at 258, end
        let want: &[u8] = &[0, 0xff, 0x51, 3, 0x07, 0xa1, 0x20, 0, 0xc0, 5, 0, 0x90, 60, 100, 60, 0x80, 60, 64, 70, 0x90, 64, 90, 0x81, 0, 0x80, 64, 64, 0, 0xff, 0x2f, 0];
        assert_eq!(track, want);
        assert!(crate::Song::from_midi(&smf).is_ok());
    }

    #[test]
    fn what_isnt_one_says_so() {
        assert!(to_smf(b"MThd").is_err());
        assert!(to_smf(&xmi(&[0xc0, 5])).unwrap_err().contains("no notes"));
    }

    /// A real one, when `NEUMETIK_MIDI_CORPUS` names a folder holding `xmi/thegrey.xmi` (6,140 bytes; not distributed here).
    #[test]
    fn the_corpus_file_converts() {
        let Some(dir) = std::env::var_os("NEUMETIK_MIDI_CORPUS") else {
            eprintln!("skipped: set NEUMETIK_MIDI_CORPUS to a folder with xmi/thegrey.xmi");
            return;
        };
        let Ok(b) = std::fs::read(std::path::Path::new(&dir).join("xmi/thegrey.xmi")) else { return };
        if b.len() != 6140 {
            eprintln!("skipped: xmi/thegrey.xmi is not the expected file");
            return;
        }
        let smf = to_smf(&b).unwrap();
        let p = crate::Song::from_midi(&smf).unwrap();
        assert!(p.duration() > 10.0, "{}", p.duration());
    }
}
