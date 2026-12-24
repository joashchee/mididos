// Copyright 2026 ansiapps. Neumetik MIDI, MIT licensed: see LICENSE.

//! **Voice leading**: a chord's notes placed so that each voice moves as
//! little as it can to the next chord. Written from common-practice
//! part-writing (keep common tones, move by step, no parallel fifths or
//! octaves, no crossed voices), Tymoczko's geometry of chords (a voice
//! leading's size is the total distance its voices move) and the low
//! interval limits of keyboard and arranging practice. TinyNTT's
//! `docs/harmonic-reference-kit.md` has the background.
//!
//! A chord is a list of pitch classes (0 is C); a pitch class listed
//! twice is doubled an octave or more apart. A **voicing** is the chord's
//! MIDI keys, lowest first. [`voicings`] lists every voicing of a chord
//! inside a range, [`cost`] says what a move from one to another costs,
//! and [`lead`] picks a whole progression's voicings at once, round a
//! loop too, so its last chord leads back to its first. Pure, standard
//! library only and deterministic.

/// The widest a voicing spans, lowest to highest note, in semitones (an
/// octave and a fifth): close and open positions, not spread ones.
pub const SPAN: u8 = 19;

/// What a pair of parallel perfect fifths or octaves (or unisons) costs,
/// in semitones of movement.
const PARALLEL: u32 = 6;
/// What a pair of notes below its low interval limit costs.
const MUDDY: u32 = 8;

/// The lowest a note may be with another `interval` semitones above it
/// before the pair sounds muddy: the low interval limits (a minor second
/// from E3, a major third from Bb2, a fifth from Bb1, ...; 60 is C4).
pub fn low_interval_limit(interval: u8) -> u8 {
    match interval {
        0 => 0,
        1 => 52,
        2 => 51,
        3 => 48,
        4 => 46,
        5 => 45,
        6 => 46,
        7 => 34,
        8 => 43,
        9 => 41,
        10 | 11 => 41,
        _ => 0, // an octave or more apart: any register
    }
}

/// Every voicing of `chord` (pitch classes) with each note in
/// `low..=high` and no wider than [`SPAN`], lowest note first, sorted.
/// When none fits the span (a pitch class doubled three times, say), the
/// span is let go. Empty only when a pitch class has no key in the range.
pub fn voicings(chord: &[u8], low: u8, high: u8) -> Vec<Vec<u8>> {
    let mut out = gather(chord, low, high, SPAN);
    if out.is_empty() {
        out = gather(chord, low, high, 127);
    }
    out
}

fn gather(chord: &[u8], low: u8, high: u8, span: u8) -> Vec<Vec<u8>> {
    let high = high.min(127);
    let places: Vec<Vec<u8>> = chord.iter().map(|pc| (low..=high).filter(|k| k % 12 == pc % 12).collect()).collect();
    let mut out = Vec::new();
    if chord.is_empty() || places.iter().any(|p| p.is_empty()) {
        return out;
    }
    let mut pick = vec![0usize; chord.len()];
    loop {
        let mut v: Vec<u8> = pick.iter().zip(&places).map(|(i, p)| p[*i]).collect();
        sort_small(&mut v);
        if v.windows(2).all(|w| w[0] != w[1]) && v[v.len() - 1] - v[0] <= span {
            // Kept sorted and without repeats as they come (cheaper in code than a sort).
            if let Err(at) = out.binary_search(&v) {
                out.insert(at, v);
            }
        }
        // The next choice, like an odometer.
        let mut d = 0;
        loop {
            if d == pick.len() {
                return out;
            }
            pick[d] += 1;
            if pick[d] < places[d].len() {
                break;
            }
            pick[d] = 0;
            d += 1;
        }
    }
}

/// An insertion sort: a chord has a handful of notes, and the standard
/// sort would add kilobytes to the web builds.
fn sort_small(v: &mut [u8]) {
    for i in 1..v.len() {
        let mut j = i;
        while j > 0 && v[j - 1] > v[j] {
            v.swap(j - 1, j);
            j -= 1;
        }
    }
}

/// What a voicing costs on its own: its pairs of notes below their low
/// interval limit.
pub fn spacing_cost(v: &[u8]) -> u32 {
    let mut c = 0;
    for (i, a) in v.iter().enumerate() {
        for b in &v[i + 1..] {
            if *a < low_interval_limit(b - a) {
                c += MUDDY;
            }
        }
    }
    c
}

/// What moving from voicing `a` to voicing `b` costs: the semitones the
/// voices move (lowest to lowest, next to next: no voice crosses), plus
/// [`PARALLEL`] for each pair of voices moving the same way in perfect
/// fifths or octaves, plus [`spacing_cost`] of `b`. Chords of different
/// sizes are matched each note to the nearest of the other chord, both
/// ways, and halved.
pub fn cost(a: &[u8], b: &[u8]) -> u32 {
    let mut c = spacing_cost(b);
    if a.len() != b.len() || a.is_empty() {
        let near = |x: &u8, set: &[u8]| set.iter().map(|y| u32::from(x.abs_diff(*y))).min().unwrap_or(0);
        let there: u32 = a.iter().map(|x| near(x, b)).sum();
        let back: u32 = b.iter().map(|y| near(y, a)).sum();
        return c + (there + back).div_ceil(2);
    }
    let mut a = a.to_vec();
    let mut b = b.to_vec();
    sort_small(&mut a);
    sort_small(&mut b);
    c += a.iter().zip(&b).map(|(x, y)| u32::from(x.abs_diff(*y))).sum::<u32>();
    for i in 0..a.len() {
        for j in i + 1..a.len() {
            let (from, to) = (a[j] - a[i], b[j] - b[i]);
            let perfect = |iv: u8| iv % 12 == 0 || iv % 12 == 7;
            let up = |x: u8, y: u8| y.cmp(&x);
            let (mi, mj) = (up(a[i], b[i]), up(a[j], b[j]));
            if perfect(from) && from % 12 == to % 12 && mi == mj && mi != std::cmp::Ordering::Equal {
                c += PARALLEL;
            }
        }
    }
    c
}

/// How far a voicing's middle sits from `centre`, the register asked
/// for: each semitone past two costs one.
fn register_cost(v: &[u8], centre: u8) -> u32 {
    let n = v.len().max(1) as u32;
    let sum: u32 = v.iter().map(|k| u32::from(*k)).sum();
    // |mean - centre| - 2, rounded, in whole numbers: (|sum - centre n| - 2n) / n.
    (sum.abs_diff(u32::from(centre) * n).saturating_sub(2 * n) + n / 2) / n
}

/// The voicings of a whole progression, picked together for the least
/// total [`cost`] (and staying near `centre`, each note in
/// `low..=high`). `cyclic`: the progression is a loop, so its last chord
/// leads back to its first as well. A chord with no voicing in the range
/// gets an empty one (and the chords either side of it are led as if it
/// were not there).
pub fn lead(chords: &[Vec<u8>], low: u8, high: u8, centre: u8, cyclic: bool) -> Vec<Vec<u8>> {
    solve(chords, low, high, centre, cyclic, [None, None], 0)
}

/// [`lead`] keeping the top note: each semitone the highest voice moves
/// costs `top_weight` more (0 is [`lead`]; 2 or 3 keeps a top note
/// where the chords allow, 20 or more holds it as a pedal whenever any
/// voicing has it).
pub fn lead_keeping_top(chords: &[Vec<u8>], low: u8, high: u8, centre: u8, cyclic: bool, top_weight: u32) -> Vec<Vec<u8>> {
    solve(chords, low, high, centre, cyclic, [None, None], top_weight)
}

/// [`lead`] for a passage between music already voiced: `before` is the
/// voicing (keys, as [`lead`] gives them) its first chord is come to
/// from, `after` the one its last chord goes on to, either or neither. An
/// introduction led into a loop that is already voiced gives the loop's
/// first voicing as `after`. Neither is changed or returned.
pub fn lead_between(chords: &[Vec<u8>], low: u8, high: u8, centre: u8, before: Option<&[u8]>, after: Option<&[u8]>) -> Vec<Vec<u8>> {
    let given = |v: Option<&[u8]>| v.filter(|v| !v.is_empty()).map(<[u8]>::to_vec);
    solve(chords, low, high, centre, false, [given(before), given(after)], 0)
}

fn solve(chords: &[Vec<u8>], low: u8, high: u8, centre: u8, cyclic: bool, [before, after]: [Option<Vec<u8>>; 2], top_weight: u32) -> Vec<Vec<u8>> {
    let top = |v: &[u8]| v.iter().max().copied().unwrap_or(0);
    let cost = |a: &[u8], b: &[u8]| cost(a, b) + top_weight * u32::from(top(a).abs_diff(top(b)));
    let options: Vec<Vec<Vec<u8>>> = chords.iter().map(|c| voicings(c, low, high)).collect();
    let used: Vec<usize> = (0..chords.len()).filter(|i| !options[*i].is_empty()).collect();
    let mut out = vec![Vec::new(); chords.len()];
    let Some(&first) = used.first() else { return out };
    let own = |i: usize, k: usize| register_cost(&options[i][k], centre) + spacing_cost(&options[i][k]);
    // Dynamic programming over the chords that have voicings, once for
    // each voicing of the first when the progression goes round.
    let starts: Vec<Option<usize>> = if cyclic && used.len() > 1 { (0..options[first].len()).map(Some).collect() } else { vec![None] };
    let mut best: Option<(u32, Vec<usize>)> = None;
    for start in starts {
        // total[k]: the least cost of the chords so far ending on voicing k.
        let come = |k: usize| before.as_ref().map_or(0, |b| cost(b, &options[first][k]) - spacing_cost(&options[first][k]));
        let mut total: Vec<Option<u32>> = (0..options[first].len()).map(|k| if start.map_or(true, |s| s == k) { Some(own(first, k) + come(k)) } else { None }).collect();
        let mut back: Vec<Vec<usize>> = Vec::new();
        for w in used.windows(2) {
            let (p, q) = (w[0], w[1]);
            let mut next = vec![None; options[q].len()];
            let mut from = vec![0; options[q].len()];
            for (k, v) in options[q].iter().enumerate() {
                for (j, t) in total.iter().enumerate() {
                    let Some(t) = t else { continue };
                    let c = t + cost(&options[p][j], v) - spacing_cost(v) + own(q, k);
                    if next[k].map_or(true, |n| c < n) {
                        next[k] = Some(c);
                        from[k] = j;
                    }
                }
            }
            total = next;
            back.push(from);
        }
        let last = *used.last().unwrap_or(&first);
        for (k, t) in total.iter().enumerate() {
            let Some(mut t) = *t else { continue };
            if let Some(s) = start {
                t += cost(&options[last][k], &options[first][s]) - spacing_cost(&options[first][s]);
            }
            if let Some(a) = &after {
                t += cost(&options[last][k], a) - spacing_cost(a);
            }
            if best.as_ref().map_or(true, |(b, _)| t < *b) {
                let mut path = vec![k];
                for from in back.iter().rev() {
                    path.push(from[*path.last().unwrap_or(&0)]);
                }
                path.reverse();
                best = Some((t, path));
            }
        }
    }
    if let Some((_, path)) = best {
        for (i, k) in used.iter().zip(path) {
            out[*i] = options[*i][k].clone();
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    const C: [u8; 3] = [0, 4, 7];
    const F: [u8; 3] = [5, 9, 0];
    const G: [u8; 3] = [7, 11, 2];
    const AM: [u8; 3] = [9, 0, 4];

    fn moved(a: &[u8], b: &[u8]) -> u32 {
        a.iter().zip(b).map(|(x, y)| u32::from(x.abs_diff(*y))).sum()
    }

    #[test]
    fn every_voicing_has_each_note_once_inside_the_range_and_span() {
        let v = voicings(&C, 48, 72);
        assert!(v.contains(&vec![48, 52, 55]) && v.contains(&vec![52, 55, 60]) && v.contains(&vec![55, 60, 64]), "the three close positions");
        assert!(v.contains(&vec![48, 55, 64]), "an open position");
        for x in &v {
            assert!(x.windows(2).all(|w| w[0] < w[1]) && x[2] - x[0] <= SPAN && x[0] >= 48 && x[2] <= 72);
            let mut pcs: Vec<u8> = x.iter().map(|k| k % 12).collect();
            pcs.sort_unstable();
            assert_eq!(pcs, [0, 4, 7]);
        }
        // A pitch class three times over needs more than the span.
        assert_eq!(voicings(&[0, 0, 0], 36, 84)[0], vec![36, 48, 60]);
        assert!(voicings(&[1], 48, 48).is_empty());
    }

    #[test]
    fn common_tones_stay_and_the_rest_move_by_step() {
        // I IV V I in C, starting on C E G: the textbook leading.
        let out = lead(&[C.to_vec(), F.to_vec(), G.to_vec(), C.to_vec()], 48, 76, 52, false);
        assert_eq!(out[0], vec![48, 52, 55]);
        assert_eq!(out[1], vec![48, 53, 57], "C stays, E and G step up to F and A");
        assert!(out.windows(2).all(|w| w[0].iter().zip(&w[1]).all(|(a, b)| a.abs_diff(*b) <= 5)), "{out:?}");
        assert!(out.windows(2).all(|w| moved(&w[0], &w[1]) <= 6), "{out:?}");
    }

    #[test]
    fn a_loop_leads_back_to_its_start() {
        // I V vi IV round and round: the wrap moves as little as the rest.
        let prog = [C.to_vec(), G.to_vec(), AM.to_vec(), F.to_vec()];
        let out = lead(&prog, 48, 76, 57, true);
        let total: u32 = (0..4).map(|i| moved(&out[i], &out[(i + 1) % 4])).sum();
        assert!(total <= 12, "{out:?}: {total}");
        // Stacked root positions (what a chord on each degree would be) move far more.
        let stacked = [vec![48, 52, 55], vec![55, 59, 62], vec![57, 60, 64], vec![53, 57, 60]];
        let theirs: u32 = (0..4).map(|i| moved(&stacked[i], &stacked[(i + 1) % 4])).sum();
        assert!(total * 2 < theirs, "{total} vs {theirs}");
    }

    #[test]
    fn parallel_fifths_cost_more_than_contrary_motion() {
        // Root position C to root position D (minor): every voice up a step, fifths in parallel.
        let parallel = cost(&[48, 52, 55], &[50, 53, 57]);
        assert_eq!(parallel, 5 + PARALLEL);
        assert_eq!(cost(&[48, 52, 55], &[48, 52, 55]), 0);
        // A unison or octave held still is not a parallel.
        assert_eq!(cost(&[48, 60], &[48, 60]), 0);
    }

    #[test]
    fn low_thirds_are_muddy_and_low_fifths_are_not() {
        assert!(spacing_cost(&[40, 44]) > 0, "a third on E2");
        assert_eq!(spacing_cost(&[36, 43]), 0, "a fifth on C2");
        assert_eq!(spacing_cost(&[48, 52, 55]), 0, "a triad on C3");
        // Asked to sit low, a lead keeps its thirds up.
        let out = lead(&[C.to_vec()], 36, 72, 42, false);
        assert_eq!(spacing_cost(&out[0]), 0, "{out:?}");
    }

    #[test]
    fn chords_of_different_sizes_and_chords_out_of_range() {
        let c7 = [0, 4, 7, 10];
        let out = lead(&[C.to_vec(), c7.to_vec(), F.to_vec()], 48, 72, 55, false);
        assert_eq!((out[0].len(), out[1].len(), out[2].len()), (3, 4, 3));
        assert!(cost(&out[0], &out[1]) <= 3 && cost(&out[1], &out[2]) <= 4, "{out:?}");
        // F# has no key in C3..D3: it gets no voicing, and the others are led round it.
        let out = lead(&[vec![0, 2], vec![6], vec![2, 0]], 48, 50, 49, true);
        assert_eq!(out, [vec![48, 50], vec![], vec![48, 50]]);
        assert!(lead(&[], 48, 72, 55, true).is_empty());
    }

    #[test]
    fn a_passage_is_led_from_and_into_voicings_already_fixed() {
        let intro = [AM.to_vec(), F.to_vec(), G.to_vec()];
        // A C chord fixed high: the passage goes up to meet it.
        let high = [64u8, 67, 72];
        let alone = lead(&intro, 48, 76, 55, false);
        let into = lead_between(&intro, 48, 76, 55, None, Some(&high));
        assert!(cost(&into[2], &high) < cost(&alone[2], &high), "{alone:?} {into:?}");
        // Come from the same chord, it starts by it.
        let from = lead_between(&intro, 48, 76, 55, Some(&high), None);
        assert!(cost(&high, &from[0]) < cost(&high, &alone[0]), "{alone:?} {from:?}");
        // With neither, it is lead's own.
        assert_eq!(lead_between(&intro, 48, 76, 55, None, None), alone);
        assert_eq!(lead_between(&intro, 48, 76, 55, Some(&[]), Some(&[])), alone);
    }

    #[test]
    fn keeping_the_top_holds_a_pedal() {
        let prog = [C.to_vec(), F.to_vec(), G.to_vec(), C.to_vec()];
        let top = |v: &Vec<u8>| *v.iter().max().unwrap();
        let free = lead(&prog, 48, 76, 57, false);
        assert_eq!(lead_keeping_top(&prog, 48, 76, 57, false, 0), free);
        let held = lead_keeping_top(&prog, 48, 76, 57, false, 3);
        let moves = |o: &[Vec<u8>]| o.windows(2).map(|w| top(&w[0]).abs_diff(top(&w[1]))).sum::<u8>();
        assert!(moves(&held) <= moves(&free), "{free:?} {held:?}");
        // C, Am and F/C all hold a C on top.
        let pedal = lead_keeping_top(&[C.to_vec(), AM.to_vec(), F.to_vec()], 48, 76, 57, false, 30);
        assert!(pedal.iter().all(|v| top(v) == top(&pedal[0])), "{pedal:?}");
    }

    #[test]
    fn the_same_chord_keeps_its_voicing() {
        let out = lead(&[C.to_vec(), C.to_vec(), C.to_vec()], 40, 80, 60, true);
        assert!(out[0] == out[1] && out[1] == out[2]);
    }
}
