fn main() {
    let mut x = 1.0_f64;
    let mut y = 0.0_f64;
    for _ in 0..5_000_000 {
        let speed = 1.0 - (x * x + y * y);
        x = x - y * 0.001;
        y = y + x * 0.001 + speed * 0.0001;
    }
    println!("{x:.9}");
}
