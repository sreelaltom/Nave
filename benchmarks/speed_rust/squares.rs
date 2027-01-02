use std::collections::HashMap;

fn main() {
    let mut squares: HashMap<i64, i64> = HashMap::new();
    for i in 0..1_000_000 {
        squares.insert(i * 7, i);
    }
    let mut total = 0;
    for i in 0..1_000_000 {
        total += squares[&(i * 7)];
    }
    println!("{total}");
}
