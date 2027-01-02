#[allow(dead_code)]
struct Sale {
    id: i64,
    price: f64,
    count: i64,
}

fn main() {
    let mut sales = Vec::new();
    for i in 0..1_000_000 {
        sales.push(Sale { id: i, price: i as f64 * 0.5, count: i % 7 });
    }
    let mut total = 0.0;
    for sale in &sales {
        if sale.count > 2 {
            total += sale.price * sale.count as f64;
        }
    }
    println!("{total:.1}");
}
