fn main() {
    let mut x: i64 = 1;
    let mut values = Vec::new();
    for _ in 0..300_000 {
        x = (x * 1103515245 + 12345) % 2147483648;
        values.push(x);
    }
    values.sort();
    println!("{}", values[0] + values[150_000]);
}
