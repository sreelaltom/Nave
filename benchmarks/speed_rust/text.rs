fn main() {
    let mut words = Vec::new();
    for i in 0..1_000_000 {
        words.push(format!("w{}", i % 1000));
    }
    let mut total = 0;
    for word in words.join(" ").split(' ') {
        if word == "w7" || word.ends_with("99") {
            total += word.len();
        }
    }
    println!("{total}");
}
