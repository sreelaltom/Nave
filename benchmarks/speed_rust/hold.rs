fn main() {
    let mut numbers: Vec<i64> = Vec::new();
    for i in 0..5_000_000i64 {
        numbers.push(i * 3 % 1_000_003);
    }
    let total: i64 = numbers.iter().sum();
    println!("{}", total + numbers[4_000_000]);
}
