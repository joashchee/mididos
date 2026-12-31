// The built-in synthesizer's level and load test: a MIDI file through Neumetik MIDI as MIDIDOS plays it, before its limiter, with a
// sound bank or without. Prints its peak, loudness, cost and the gain that brings the peak to just under full scale.
//   cargo run --release --example level -- SONG.MID [BANK.sf2|none] [TARGET_PEAK]
// The player is run at a low volume, where its own peak rounding (above 0.9 of full scale) never acts, and the figures scaled
// back; the volume is linear, which the test checks by running at two volumes.
// SPDX-License-Identifier: GPL-2.0-or-later WITH LicenseRef-mididos-host-exception
use neumetik_midi::{Player, SoundBank};
use std::{sync::Arc, time::Instant};

const RATE: u32 = 48_000;
const BLOCK: usize = 256; // as host/linux/synth.c renders

struct Run {
    peak: f32,
    sum_sq: f64,
    frames: u64,
    seconds_cpu: f64,
    worst_block: f64,
}

fn run(song: &[u8], bank: &Option<Arc<SoundBank>>, volume: f32) -> Run {
    let mut player = Player::new(RATE);
    player.set_sound_bank(bank.clone());
    player.load(song).expect("not a MIDI file");
    player.set_volume(volume);
    player.play();
    let (mut l, mut r) = (vec![0f32; BLOCK], vec![0f32; BLOCK]);
    let mut out = Run { peak: 0.0, sum_sq: 0.0, frames: 0, seconds_cpu: 0.0, worst_block: 0.0 };
    let tail = (RATE * 3) as u64; // the reverb's tail after the last note
    let mut after_end = 0u64;
    while after_end < tail {
        let t = Instant::now();
        player.render(&mut l, &mut r);
        let took = t.elapsed().as_secs_f64();
        out.seconds_cpu += took;
        out.worst_block = out.worst_block.max(took);
        for i in 0..BLOCK {
            out.peak = out.peak.max(l[i].abs()).max(r[i].abs());
            out.sum_sq += f64::from(l[i]) * f64::from(l[i]) + f64::from(r[i]) * f64::from(r[i]);
        }
        out.frames += BLOCK as u64;
        if player.is_finished() {
            after_end += BLOCK as u64;
        }
    }
    out
}

fn db(x: f64) -> f64 {
    20.0 * x.max(1e-9).log10()
}

fn main() {
    let args: Vec<String> = std::env::args().collect();
    let song = std::fs::read(args.get(1).expect("usage: level SONG.MID [BANK|none] [TARGET_PEAK]")).expect("cannot read the song");
    let bank = match args.get(2).map(String::as_str) {
        None | Some("none") => None,
        Some(path) => {
            let mut f = std::fs::File::open(path).expect("cannot read the bank");
            Some(Arc::new(SoundBank::from_reader(&mut f).expect("cannot read the bank").expect("not a sound bank")))
        }
    };
    let target: f32 = args.get(3).map_or(0.98, |t| t.parse().expect("TARGET_PEAK is a number"));
    let (low, lower) = (0.125f32, 0.0625f32);
    let a = run(&song, &bank, low);
    let b = run(&song, &bank, lower);
    let linear = (a.peak / b.peak - low / lower).abs() < 0.01 * (low / lower);
    let peak = a.peak / low; // the synthesizer's own peak, 1.0 = full scale
    let rms = (a.sum_sq / (2.0 * a.frames as f64)).sqrt() / f64::from(low);
    let seconds = a.frames as f64 / f64::from(RATE);
    println!("song {:.1} s, bank {}", seconds, if bank.is_some() { args[2].rsplit('/').next().unwrap() } else { "none (Neumetik's own)" });
    println!("peak {:.4} of full scale ({:+.2} dBFS), loudness {:+.2} dBFS RMS, volume linear: {}", peak, db(f64::from(peak)), db(rms), linear);
    println!("cost {:.2} % of one core, worst {}-frame block {:.3} ms (it lasts {:.3} ms)", a.seconds_cpu / seconds * 100.0, BLOCK,
        a.worst_block * 1000.0, BLOCK as f64 * 1000.0 / f64::from(RATE));
    println!("gain for a peak of {:.3}: {:.4}", target, target / peak);
    if !linear {
        std::process::exit(1);
    }
}
