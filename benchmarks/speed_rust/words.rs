use std::collections::HashMap;

fn main() {
    let mut counts: HashMap<String, usize> = HashMap::new();
    let mut x: i64 = 1;
    for _ in 0..1_000_000 {
        x = (x * 1103515245 + 12345) % 2147483648;
        *counts.entry(format!("w{}", x % 50000)).or_insert(0) += 1;
    }
    println!("{}", counts.len() + counts["w7"]);
}
