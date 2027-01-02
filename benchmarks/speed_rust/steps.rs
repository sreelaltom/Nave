fn longest(limit: i64) -> i64 {
    let mut best = 0;
    for start in 1..limit {
        let mut n = start;
        let mut steps = 0;
        while n != 1 {
            n = if n % 2 == 0 { n / 2 } else { n * 3 + 1 };
            steps += 1;
        }
        if steps > best {
            best = steps;
        }
    }
    best
}

fn main() {
    println!("{}", longest(300_000));
}
