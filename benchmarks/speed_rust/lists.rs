fn make(size: i64, seed: i64) -> Vec<Vec<i64>> {
    (0..size)
        .map(|i| (0..size).map(|j| (i * seed + j) % 10).collect())
        .collect()
}

fn main() {
    let a = make(160, 3);
    let b = make(160, 7);
    let mut total = 0;
    for i in 0..160 {
        for j in 0..160 {
            let mut sum = 0;
            for k in 0..160 {
                sum += a[i][k] * b[k][j];
            }
            total += sum % 7;
        }
    }
    println!("{total}");
}
