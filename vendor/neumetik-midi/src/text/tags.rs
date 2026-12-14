// Copyright 2026 ansiapps. Neumetik MIDI, MIT licensed: see LICENSE.

//! What music as text and a MIDI file say about themselves besides the notes: the title, who wrote it, a copyright line, a date.
//! Read on their own (a light scan, no score is made), so a player can show them without playing.
//!
//! Text: ABC (`T:`, `C:`, `Z:` is a transcriber and left out), MusicXML and MXL (`<work-title>`, `<creator type="composer">`, `<rights>`), ChordPro
//! (`{title}`, `{artist}`, `{composer}`, `{copyright}`, `{year}`, `{album}`), humdrum `**kern` (`!!!OTL`, `!!!COM`, `!!!YEC` copyright). A MIDI file: the
//! first track's name (meta 3, the song's title by convention), its copyright (meta 2).

/// A file's own words about itself; each empty when it says nothing.
#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct Tags {
    pub title: String,
    /// Who wrote or played it (a composer, or ChordPro's artist).
    pub artist: String,
    pub album: String,
    pub copyright: String,
    pub date: String,
}

impl Tags {
    pub fn is_empty(&self) -> bool {
        *self == Tags::default()
    }
}

fn clean(s: &str) -> String {
    s.split_whitespace().collect::<Vec<_>>().join(" ")
}

fn first(slot: &mut String, value: &str) {
    if slot.is_empty() {
        *slot = clean(value);
    }
}

/// A text-music file's tags, its format found as [`super::detect`] does; `None` when it is not music as text.
pub fn of_text(bytes: &[u8], extension: Option<&str>) -> Option<Tags> {
    use super::Format;
    let format = super::detect(bytes, extension)?;
    let mut t = Tags::default();
    match format {
        Format::Mxl | Format::MusicXml => {
            let owned;
            let text = if format == Format::Mxl {
                owned = super::musicxml::unzip(bytes).ok()?;
                owned.as_str()
            } else {
                owned = String::from_utf8_lossy(bytes).into_owned();
                owned.as_str()
            };
            let doc = super::xml::parse(text.trim_start_matches('\u{feff}')).ok()?;
            if let Some(w) = doc.child("work").and_then(|w| w.get("work-title")) {
                first(&mut t.title, &w);
            }
            if let Some(m) = doc.get("movement-title") {
                first(&mut t.title, &m);
            }
            if let Some(id) = doc.child("identification") {
                for c in id.all("creator") {
                    if c.attr("type").is_none_or(|k| k.eq_ignore_ascii_case("composer")) {
                        first(&mut t.artist, &c.text());
                    }
                }
                if let Some(r) = id.child("rights") {
                    first(&mut t.copyright, &r.text());
                }
                if let Some(d) = id.child("encoding").and_then(|e| e.get("encoding-date")) {
                    first(&mut t.date, &d);
                }
            }
        }
        Format::Abc => {
            for line in String::from_utf8_lossy(bytes).lines() {
                // only the tune's header is read: a field is `X:` at the line's start, and the first `K:` ends the header
                let l = line.trim_start_matches('\u{feff}');
                let Some((f, v)) = l.split_once(':') else { continue };
                if f.len() != 1 {
                    continue;
                }
                match f {
                    "T" => first(&mut t.title, v),
                    "C" => first(&mut t.artist, v),
                    "K" => break,
                    _ => {}
                }
            }
        }
        Format::ChordPro => {
            for line in String::from_utf8_lossy(bytes).lines() {
                let l = line.trim();
                let Some(inner) = l.strip_prefix('{').and_then(|r| r.split_once('}')).map(|(a, _)| a) else { continue };
                let (name, value) = inner.split_once([':', ' ']).unwrap_or((inner, ""));
                match name.trim().to_ascii_lowercase().as_str() {
                    "title" | "t" => first(&mut t.title, value),
                    "artist" | "composer" => first(&mut t.artist, value),
                    "album" => first(&mut t.album, value),
                    "copyright" => first(&mut t.copyright, value),
                    "year" => first(&mut t.date, value),
                    _ => {}
                }
            }
        }
        Format::Kern => {
            for line in String::from_utf8_lossy(bytes).lines() {
                let Some(r) = line.strip_prefix("!!!") else { continue };
                let Some((k, v)) = r.split_once(':') else { continue };
                match k.trim() {
                    "OTL" => first(&mut t.title, v),
                    "COM" => first(&mut t.artist, v),
                    "YEC" => first(&mut t.copyright, v),
                    "ODT" | "OYR" => first(&mut t.date, v),
                    _ => {}
                }
            }
        }
        // MML, FlMML, SiON, mini-notation, RTTTL, Alda and TMF carry no composer field the readers know; RTTTL's name is its title
        Format::Rtttl => {
            let text = String::from_utf8_lossy(bytes);
            if let Some(name) = text.split(':').next() {
                first(&mut t.title, name);
            }
        }
        _ => {}
    }
    Some(t)
}

/// A Standard MIDI File's (or RMID's) first track name and copyright; `None` when it is not one.
pub fn of_midi(bytes: &[u8]) -> Option<Tags> {
    let at = if bytes.starts_with(b"RIFF") { bytes.windows(4).position(|w| w == b"MThd")? } else { 0 };
    let b = bytes.get(at..)?;
    if !b.starts_with(b"MThd") {
        return None;
    }
    let mut t = Tags::default();
    let mut p = 8 + u32::from_be_bytes(b.get(4..8)?.try_into().ok()?) as usize;
    let mut track = 0;
    // the meta events of every track, in order: the song's name is the first track's (meta 3 before any note), a copyright can be in any
    while let Some(head) = b.get(p..p + 8) {
        let len = u32::from_be_bytes(head[4..8].try_into().ok()?) as usize;
        let body = b.get(p + 8..(p + 8 + len).min(b.len()))?;
        p += 8 + len;
        if &head[..4] != b"MTrk" {
            continue;
        }
        let (mut i, mut running) = (0usize, 0u8);
        while i < body.len() {
            while i < body.len() && body[i] & 0x80 != 0 {
                i += 1; // the delta time's continuation bytes
            }
            i += 1;
            let Some(&s) = body.get(i) else { break };
            let status = if s & 0x80 != 0 {
                i += 1;
                s
            } else {
                running
            };
            match status {
                0xFF => {
                    let (Some(&kind), true) = (body.get(i), i + 1 < body.len()) else { break };
                    i += 1;
                    let (mut n, mut k) = (0usize, 0);
                    while let Some(&c) = body.get(i) {
                        i += 1;
                        n = n << 7 | usize::from(c & 0x7F);
                        k += 1;
                        if c & 0x80 == 0 || k == 4 {
                            break;
                        }
                    }
                    let Some(text) = body.get(i..i + n) else { break };
                    i += n;
                    let s = String::from_utf8_lossy(text);
                    match kind {
                        3 if track == 0 => first(&mut t.title, &s),
                        2 => first(&mut t.copyright, &s),
                        0x2F => break,
                        _ => {}
                    }
                }
                0xF0 | 0xF7 => {
                    let (mut n, mut k) = (0usize, 0);
                    while let Some(&c) = body.get(i) {
                        i += 1;
                        n = n << 7 | usize::from(c & 0x7F);
                        k += 1;
                        if c & 0x80 == 0 || k == 4 {
                            break;
                        }
                    }
                    i += n;
                }
                0x80..=0xEF => {
                    running = status;
                    i += if matches!(status & 0xF0, 0xC0 | 0xD0) { 1 } else { 2 };
                }
                _ => break,
            }
        }
        track += 1;
    }
    Some(t)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn abc_chordpro_and_kern_say_who_wrote_them() {
        let abc = of_text(b"X:1\nT:Jig\nC:Trad.\nM:6/8\nK:D\nabc|\n", Some("abc")).unwrap();
        assert_eq!((abc.title.as_str(), abc.artist.as_str()), ("Jig", "Trad."));
        let cp = of_text(b"{title: Song}\n{artist: A B}\n{year: 1999}\n[C]la\n", Some("cho")).unwrap();
        assert_eq!((cp.title.as_str(), cp.artist.as_str(), cp.date.as_str()), ("Song", "A B", "1999"));
        let kern = of_text(b"!!!COM: Bach, J.S.\n!!!OTL: Chorale\n**kern\n4c\n*-\n", Some("krn")).unwrap();
        assert_eq!((kern.title.as_str(), kern.artist.as_str()), ("Chorale", "Bach, J.S."));
    }

    #[test]
    fn musicxml_creator_and_rights() {
        let x = "<?xml version=\"1.0\"?><score-partwise><work><work-title>Little Piece</work-title></work><identification><creator type=\"composer\">An Author</creator><rights>(c) 2026</rights></identification><part-list/></score-partwise>";
        let t = of_text(x.as_bytes(), Some("musicxml")).unwrap();
        assert_eq!((t.title.as_str(), t.artist.as_str(), t.copyright.as_str()), ("Little Piece", "An Author", "(c) 2026"));
    }

    #[test]
    fn a_midi_file_names_its_song_and_copyright() {
        let mut m = b"MThd\0\0\0\x06\0\0\0\x01\x01\xE0".to_vec();
        let mut tr = vec![0, 0xFF, 3, 4];
        tr.extend_from_slice(b"Tune");
        tr.extend_from_slice(&[0, 0xFF, 2, 3]);
        tr.extend_from_slice(b"(c)");
        tr.extend_from_slice(&[0, 0x90, 60, 90, 8, 0x80, 60, 0, 0, 0xFF, 0x2F, 0]);
        m.extend_from_slice(b"MTrk");
        m.extend_from_slice(&(tr.len() as u32).to_be_bytes());
        m.extend_from_slice(&tr);
        let t = of_midi(&m).unwrap();
        assert_eq!((t.title.as_str(), t.copyright.as_str()), ("Tune", "(c)"));
        assert!(of_midi(b"nope").is_none());
    }
}
