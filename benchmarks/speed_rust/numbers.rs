fn main() {
    let mut x: i64 = 1;
    let mut total: i64 = 0;
    for i in 0..10_000_000 {
        x = (x * 1103515245 + 12345) % 2147483648;
        if x % 3 == 0 {
            total += i;
        }
    }
    println!("{total}");
}
