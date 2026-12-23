//! What the Rust programs here share: the same timing loop as `../../src/main.rt`.

use std::time::Instant;

pub const ENTITY_COUNT: i64 = 65536;
pub const SPARSE_STRIDE: i64 = 10;
pub const SPARSE_COUNT: i64 = (ENTITY_COUNT + SPARSE_STRIDE - 1) / SPARSE_STRIDE;

/// Prints the nanoseconds for each of `items`, from a run of at least 200 ms.
pub fn measure(name: &str, items: i64, mut body: impl FnMut()) {
    let mut iterations: u64 = 1;
    loop {
        let start = Instant::now();
        for _ in 0..iterations {
            body();
        }
        let elapsed = start.elapsed().as_nanos() as f64;
        if elapsed >= 200e6 {
            println!("{name} {:.4}", elapsed / iterations as f64 / items as f64);
            return;
        }
        iterations = (iterations + 1).max((iterations as f64 * (280e6 / elapsed).min(10.0)) as u64);
    }
}
