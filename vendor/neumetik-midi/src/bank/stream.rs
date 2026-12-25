// Copyright 2026 ansiapps. Neumetik MIDI, MIT licensed: see LICENSE.

//! A bank read from an open file: of a SoundFont, only its lists and the
//! 16-bit samples, whatever else the file holds.

use std::io::{self, Read, Seek, SeekFrom};

use super::riff::{fourcc, u32_at};
use super::sf2::{self, Decode, Fail, Source, Want};
use super::SoundBank;
use crate::Error;

pub(super) fn read<R: Read + Seek>(file: &mut R, mut decode: Option<Decode>, mut want: Option<Want>) -> io::Result<Result<SoundBank, Error>> {
    let length = file.seek(SeekFrom::End(0))?;
    file.seek(SeekFrom::Start(0))?;
    let mut head = [0u8; 12];
    if length >= 12 {
        file.read_exact(&mut head)?;
    }
    if &head[..4] != b"RIFF" || &head[8..] != b"sfbk" {
        return whole(file, decode, want);
    }
    let end = (8 + u64::from(u32_at(&head, 4))).clamp(12, length);
    let (mut info, mut pdta, mut sdta) = (None, None, None);
    let mut at = 12;
    while at + 8 <= end {
        let (id, start, stop, next) = chunk(file, at, end)?;
        at = next;
        let (kind, body) = match list(file, id, start, stop)? {
            Some(kind) => (kind, start + 4),
            None => (id, start),
        };
        match &kind {
            b"INFO" if info.is_none() => info = Some(bytes(file, body, stop)?),
            b"pdta" if pdta.is_none() => pdta = Some(bytes(file, body, stop)?),
            b"sdta" if sdta.is_none() => sdta = Some((body, stop)),
            _ => {}
        }
    }
    let (Some(pdta), Some((from, to))) = (pdta, sdta) else { return Ok(Err(Error::BadSoundBank)) };
    // The 16-bit samples among what the sample list holds.
    let (mut smpl, mut at) = ((0, 0), from);
    while at + 8 <= to {
        let (id, start, stop, next) = chunk(file, at, to)?;
        at = next;
        let found = match list(file, id, start, stop)? {
            Some(kind) if &kind == b"smpl" => Some(start + 4),
            _ if &id == b"smpl" => Some(start),
            _ => None,
        };
        if let Some(body) = found {
            smpl = (body, stop);
            break;
        }
    }
    let points = usize::try_from((smpl.1 - smpl.0) / 2).unwrap_or(usize::MAX);
    let source = Source::File { file: &mut *file, at: smpl.0, points };
    // Lent again, so that both are still here for a compressed font.
    let (lent_decode, lent_want): (Option<Decode>, Option<Want>) = (
        match decode.as_mut() {
            Some(d) => Some(&mut **d),
            None => None,
        },
        match want.as_mut() {
            Some(w) => Some(&mut **w),
            None => None,
        },
    );
    match sf2::read_parts(info.as_deref().unwrap_or(&[]), &pdta, source, lent_decode, lent_want) {
        Ok(bank) => Ok(Ok(bank)),
        Err(Fail::Bank(e)) => Ok(Err(e)),
        Err(Fail::Read(e)) => Err(e),
        Err(Fail::NeedsBytes) => whole(file, decode, want),
    }
}

/// The file read whole, and its bytes read.
fn whole<R: Read + Seek>(file: &mut R, decode: Option<Decode>, want: Option<Want>) -> io::Result<Result<SoundBank, Error>> {
    file.seek(SeekFrom::Start(0))?;
    let mut all = Vec::new();
    file.read_to_end(&mut all)?;
    Ok(SoundBank::read_wanting(&all, decode, want))
}

/// The chunk at `at`, in a list ending at `end`: its id, where its data starts and stops (cut to the list), and the next one's place.
fn chunk<R: Read + Seek>(file: &mut R, at: u64, end: u64) -> io::Result<([u8; 4], u64, u64, u64)> {
    file.seek(SeekFrom::Start(at))?;
    let mut head = [0u8; 8];
    file.read_exact(&mut head)?;
    let size = u64::from(u32_at(&head, 4));
    let start = at + 8;
    let stop = (start + size).min(end);
    Ok((fourcc(&head, 0), start, stop, stop + (size & 1)))
}

/// A `LIST`'s type; None for any other chunk.
fn list<R: Read + Seek>(file: &mut R, id: [u8; 4], start: u64, stop: u64) -> io::Result<Option<[u8; 4]>> {
    if (&id != b"LIST" && &id != b"RIFF") || stop - start < 4 {
        return Ok(None);
    }
    file.seek(SeekFrom::Start(start))?;
    let mut kind = [0u8; 4];
    file.read_exact(&mut kind)?;
    Ok(Some(kind))
}

fn bytes<R: Read + Seek>(file: &mut R, from: u64, to: u64) -> io::Result<Vec<u8>> {
    let n = usize::try_from(to - from).unwrap_or(usize::MAX);
    let mut out = Vec::new();
    out.try_reserve_exact(n).map_err(|_| io::Error::from(io::ErrorKind::OutOfMemory))?;
    out.resize(n, 0);
    file.seek(SeekFrom::Start(from))?;
    file.read_exact(&mut out)?;
    Ok(out)
}
