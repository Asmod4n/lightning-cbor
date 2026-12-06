// The driver of enarx/ciborium (Rust) in the bench across languages: decode into a struct with typed members
// through serde derive, each text an owned String, and encode of that struct into a Vec that keeps its memory.
// usage: bench-ciborium <message file> <warm-up milliseconds>
use serde::{Deserialize, Serialize};
use std::hint::black_box;
use std::time::{Duration, Instant};

#[derive(Serialize, Deserialize)]
struct Address {
    x0: u8,
    x1: u8,
    x2: u8,
    x3: u8,
}

#[derive(Serialize, Deserialize)]
struct Log {
    address: Address,
    identity: String,
    userid: String,
    date: String,
    request: String,
    code: u16,
    size: u64,
}

#[derive(Serialize, Deserialize)]
struct Logs {
    logs: Vec<Log>,
}

const COUNT_OF_SAMPLES: usize = 7;
const TIME_OF_A_SAMPLE: Duration = Duration::from_millis(50);

fn print_the_samples(row: &str, warm_up: Duration, records: usize, mut one_pass: impl FnMut()) {
    let start = Instant::now();
    while start.elapsed() < warm_up {
        one_pass();
    }
    for _ in 0..COUNT_OF_SAMPLES {
        let mut passes = 0u64;
        let start = Instant::now();
        let mut elapsed = Duration::ZERO;
        while elapsed < TIME_OF_A_SAMPLE {
            one_pass();
            passes += 1;
            elapsed = start.elapsed();
        }
        println!("{} {:.2}", row, elapsed.as_nanos() as f64 / passes as f64 / records as f64);
    }
}

fn main() {
    let arguments: Vec<String> = std::env::args().collect();
    let message = std::fs::read(&arguments[1]).expect("the message file is read");
    let warm_up = Duration::from_millis(arguments[2].parse().expect("the warm-up is a count of milliseconds"));

    let value: Logs = ciborium::from_reader(&message[..]).expect("the message decodes");
    let mut written: Vec<u8> = Vec::new();
    ciborium::into_writer(&value, &mut written).expect("the value encodes");
    let sum_of_sizes: u64 = value.logs.iter().map(|line| line.size).sum();
    let bytes_of_text: usize = value
        .logs
        .iter()
        .map(|line| line.identity.len() + line.userid.len() + line.date.len() + line.request.len())
        .sum();
    println!(
        "check records {} sum_of_sizes {} bytes_of_text {} encoded_bytes {} encode_equals_the_message {}",
        value.logs.len(),
        sum_of_sizes,
        bytes_of_text,
        written.len(),
        if written == message { "yes" } else { "no" }
    );

    let records = value.logs.len();
    print_the_samples("decode", warm_up, records, || {
        let decoded: Logs = ciborium::from_reader(black_box(&message[..])).expect("the message decodes");
        black_box(decoded);
    });
    print_the_samples("encode", warm_up, records, || {
        written.clear();
        ciborium::into_writer(black_box(&value), &mut written).expect("the value encodes");
        black_box(&written);
    });
}
