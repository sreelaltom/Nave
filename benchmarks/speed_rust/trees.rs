struct Node {
    children: Vec<Node>,
}

fn build(depth: u32) -> Node {
    if depth == 0 {
        return Node { children: vec![] };
    }
    Node { children: vec![build(depth - 1), build(depth - 1)] }
}

fn count(node: &Node) -> i64 {
    1 + node.children.iter().map(count).sum::<i64>()
}

fn main() {
    let total: i64 = (0..40).map(|_| count(&build(16))).sum();
    println!("{total}");
}
