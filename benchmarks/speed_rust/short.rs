fn main() {
    let mut total = 0;
    for i in 0..3_000_000i64 {
        let label = format!("item {}: {}", i, i * 7);
        total += label.len();
    }
    println!("{total}");
}
