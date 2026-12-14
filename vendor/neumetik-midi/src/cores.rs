// Copyright 2026 ansiapps. Neumetik MIDI, MIT licensed: see LICENSE.

//! [`Cores`]: a few worker threads a sound callback shares its rendering
//! with, so an instrument uses more of the processor than one core.
//!
//! Made off the audio thread and kept; handing it a job locks nothing and
//! allocates nothing. The caller works through the job's items itself and
//! the workers take what they get to first, so a worker still asleep (or
//! one that never started) costs nothing: the caller only ever waits for
//! an item a worker has already begun. For that wait to be short the
//! workers need the sound thread's own priority, which is the host's to
//! give ([`Cores::with_setup`]): under a real-time sound thread, a worker
//! refused that priority is better not run at all.

use std::panic::{catch_unwind, AssertUnwindSafe};
use std::sync::atomic::{AtomicBool, AtomicPtr, AtomicU32, AtomicU64, Ordering};
use std::sync::Arc;
use std::thread::JoinHandle;

/// The most items one job is shared out in; a longer one is done by the
/// caller alone.
const MOST: usize = 0xffff;
/// How long a worker out of work looks for more before it sleeps: a few
/// microseconds, for a job that follows at once.
const LINGER: u32 = 2_000;
/// A caller waiting this many looks lets another thread of its priority
/// run between them.
const PATIENCE: u32 = 1 << 10;

type Job<'a> = &'a (dyn Fn(usize) + Sync);

#[derive(Default)]
struct Shared {
    /// The job's number (high 32 bits), its items (next 16) and the next
    /// one to take (low 16). Taking an item is an exchange of all three, so
    /// a worker late for one job can't take an item of the next.
    state: AtomicU64,
    /// The job: a `Job` on the caller's stack, there until every item is done.
    job: AtomicPtr<()>,
    done: AtomicU32,
    panicked: AtomicBool,
    stop: AtomicBool,
}

impl Shared {
    fn waiting(&self) -> bool {
        let s = self.state.load(Ordering::Relaxed);
        (s & 0xffff) < ((s >> 16) & 0xffff)
    }

    /// Does one item of the job there is, if any is left to take.
    fn take(&self) -> bool {
        let mut s = self.state.load(Ordering::Acquire);
        loop {
            let (next, count) = (s & 0xffff, (s >> 16) & 0xffff);
            if next >= count {
                return false;
            }
            match self.state.compare_exchange_weak(s, s + 1, Ordering::AcqRel, Ordering::Acquire) {
                Ok(_) => {
                    let job = self.job.load(Ordering::Relaxed) as *const Job<'_>;
                    // SAFETY: the item taken isn't done yet, so its caller is
                    // still in `run`, which holds the `Job` the pointer is to
                    // (stored before the state that offered the item).
                    let job = unsafe { *job };
                    // The caller waits for every item: one that panics must
                    // still count.
                    if catch_unwind(AssertUnwindSafe(|| job(next as usize))).is_err() {
                        self.panicked.store(true, Ordering::Relaxed);
                    }
                    self.done.fetch_add(1, Ordering::Release);
                    return true;
                }
                Err(now) => s = now,
            }
        }
    }
}

fn work(shared: &Shared) {
    while !shared.stop.load(Ordering::Acquire) {
        if shared.take() {
            continue;
        }
        let mut looks = 0;
        while looks < LINGER && !shared.waiting() {
            std::hint::spin_loop();
            looks += 1;
        }
        if looks == LINGER {
            // An unpark since the last look makes this return at once, so no
            // job is slept through.
            std::thread::park();
        }
    }
}

/// Worker threads shared by whatever one sound callback renders. See the
/// [module](self).
pub struct Cores {
    shared: Arc<Shared>,
    workers: Vec<JoinHandle<()>>,
    /// A job is in hand: one made meanwhile (from inside it, or from
    /// another thread) is done by its caller alone.
    busy: AtomicBool,
}

impl Cores {
    /// `workers` threads besides the caller's (fewer where they can't be
    /// started; none on the web). Allocates and starts threads: never from
    /// the audio callback, nor drop it there.
    pub fn new(workers: usize) -> Cores {
        Cores::with_setup(workers, |_| true)
    }

    /// [`Cores::new`], each worker first calling `setup` with its number:
    /// where a host gives it the sound thread's priority. A worker whose
    /// `setup` says `false` takes no jobs and ends.
    pub fn with_setup(workers: usize, setup: impl Fn(usize) -> bool + Send + Sync + 'static) -> Cores {
        let shared = Arc::new(Shared::default());
        let setup = Arc::new(setup);
        let workers = (0..workers)
            .filter_map(|i| {
                let (shared, setup) = (shared.clone(), setup.clone());
                std::thread::Builder::new()
                    .name(format!("neumetik-core-{i}"))
                    .spawn(move || {
                        if setup(i) {
                            work(&shared);
                        }
                    })
                    .ok()
            })
            .collect();
        Cores {
            shared,
            workers,
            busy: AtomicBool::new(false),
        }
    }

    /// The processor's cores less the caller's own: what [`Cores::new`]
    /// would use of it.
    pub fn spare() -> usize {
        std::thread::available_parallelism().map_or(0, |n| n.get() - 1)
    }

    /// How many workers there are, besides the caller.
    pub fn workers(&self) -> usize {
        self.workers.len()
    }

    /// `job(i)` for every `i` below `count`, on the caller and the workers,
    /// each once, all done on return. Locks and allocates nothing.
    ///
    /// # Panics
    /// If an item panicked, after the others are done.
    pub fn run(&self, count: usize, job: &(dyn Fn(usize) + Sync)) {
        if count < 2 || count > MOST || self.workers.is_empty() || self.busy.swap(true, Ordering::Acquire) {
            (0..count).for_each(job);
            return;
        }
        let s = &*self.shared;
        let held: Job<'_> = job;
        s.job.store((&held as *const Job<'_>).cast_mut().cast(), Ordering::Relaxed);
        s.done.store(0, Ordering::Relaxed);
        let number = (s.state.load(Ordering::Relaxed) >> 32).wrapping_add(1) & 0xffff_ffff;
        s.state.store((number << 32) | ((count as u64) << 16), Ordering::Release);
        for w in self.workers.iter().take(count - 1) {
            w.thread().unpark();
        }
        while s.take() {}
        let mut looks = 0u32;
        while (s.done.load(Ordering::Acquire) as usize) < count {
            looks = looks.wrapping_add(1);
            if looks % PATIENCE == 0 {
                std::thread::yield_now();
            } else {
                std::hint::spin_loop();
            }
        }
        let panicked = s.panicked.swap(false, Ordering::Relaxed);
        self.busy.store(false, Ordering::Release);
        assert!(!panicked, "a job shared out on the cores panicked");
    }

    /// `f` on each item, shared out as [`run`](Cores::run) does.
    pub fn each<T: Send>(&self, items: &mut [T], f: impl Fn(&mut T) + Sync) {
        let base = Items(items.as_mut_ptr());
        self.run(items.len(), &move |i| {
            // SAFETY: `i` is below the length, each is run once, and `items`
            // is borrowed until `run` returns.
            f(unsafe { base.at(i) })
        });
    }

    /// `f` on each pair of `a` and `b` (the shorter's length), shared out as
    /// [`run`](Cores::run) does.
    pub fn pairs<A: Send, B: Send>(&self, a: &mut [A], b: &mut [B], f: impl Fn(&mut A, &mut B) + Sync) {
        let n = a.len().min(b.len());
        let (a, b) = (Items(a.as_mut_ptr()), Items(b.as_mut_ptr()));
        self.run(n, &move |i| {
            // SAFETY: as `each`'s.
            f(unsafe { a.at(i) }, unsafe { b.at(i) })
        });
    }
}

/// A slice's start, to hand its items to the threads one each.
struct Items<T>(*mut T);

impl<T> Items<T> {
    /// # Safety
    /// `i` is within the slice, which outlives the borrow, and nothing else
    /// reaches that item meanwhile.
    #[allow(clippy::mut_from_ref)]
    unsafe fn at(&self, i: usize) -> &mut T {
        // SAFETY: the caller's.
        unsafe { &mut *self.0.add(i) }
    }
}

// SAFETY: an item is reached by one thread (`at`'s contract), so only
// sending it there matters.
unsafe impl<T: Send> Sync for Items<T> {}
unsafe impl<T: Send> Send for Items<T> {}

impl Drop for Cores {
    fn drop(&mut self) {
        self.shared.stop.store(true, Ordering::Release);
        for w in self.workers.drain(..) {
            w.thread().unpark();
            let _ = w.join();
        }
    }
}

impl std::fmt::Debug for Cores {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(f, "Cores({} workers)", self.workers.len())
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::sync::atomic::AtomicUsize;

    #[test]
    fn every_item_is_done_once_job_after_job() {
        for workers in [0, 1, 3, 7] {
            let cores = Cores::new(workers);
            let mut items = vec![0u32; 40];
            for round in 0..3000 {
                let n = round % items.len();
                cores.each(&mut items[..n], |x| *x += 1);
                // Now and then the workers get to sleep.
                if round % 500 == 0 {
                    std::thread::sleep(std::time::Duration::from_millis(1));
                }
            }
            let expected: Vec<u32> = (0..items.len()).map(|i| (0..3000).filter(|r| r % 40 > i).count() as u32).collect();
            assert_eq!(items, expected, "{workers} workers");
        }
    }

    #[test]
    fn the_workers_take_items_too() {
        let cores = Cores::new(2);
        let me = std::thread::current().id();
        let others = AtomicUsize::new(0);
        for _ in 0..200 {
            cores.run(3, &|_| {
                if std::thread::current().id() != me {
                    others.fetch_add(1, Ordering::Relaxed);
                }
                std::thread::sleep(std::time::Duration::from_micros(200));
            });
        }
        assert!(others.load(Ordering::Relaxed) > 0);
    }

    #[test]
    fn a_job_inside_a_job_and_two_callers_at_once() {
        let cores = Cores::new(3);
        let sum = AtomicUsize::new(0);
        std::thread::scope(|s| {
            for _ in 0..2 {
                s.spawn(|| {
                    for _ in 0..200 {
                        cores.run(4, &|_| {
                            cores.run(4, &|i| {
                                sum.fetch_add(i, Ordering::Relaxed);
                            })
                        });
                    }
                });
            }
        });
        assert_eq!(sum.load(Ordering::Relaxed), 2 * 200 * 4 * 6);
    }

    #[test]
    fn a_panic_reaches_the_caller_and_the_cores_go_on() {
        let cores = Cores::new(2);
        assert!(catch_unwind(AssertUnwindSafe(|| cores.run(8, &|i| assert_ne!(i, 5)))).is_err());
        let mut items = [1u32; 8];
        cores.each(&mut items, |x| *x += 1);
        assert_eq!(items, [2; 8]);
    }

    #[test]
    fn setup_runs_on_each_worker() {
        let seen = Arc::new(AtomicUsize::new(0));
        let s = seen.clone();
        let cores = Cores::with_setup(3, move |i| {
            s.fetch_add(1 << (8 * i), Ordering::SeqCst);
            // One refused: the others, and the caller, do the work.
            i != 1
        });
        let mut items = [0u32; 32];
        cores.each(&mut items, |x| *x += 1);
        assert_eq!(items, [1; 32]);
        assert_eq!(cores.workers(), 3);
        drop(cores);
        assert_eq!(seen.load(Ordering::SeqCst), 0x01_0101);
    }
}
