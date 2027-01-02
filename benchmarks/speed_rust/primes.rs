fn is_prime(n: i64) -> bool {
    let mut divisor = 2;
    while divisor * divisor <= n {
        if n % divisor == 0 {
            return false;
        }
        divisor += 1;
    }
    true
}

fn main() {
    println!("{}", (2..300_000).filter(|&n| is_prime(n)).count());
}
