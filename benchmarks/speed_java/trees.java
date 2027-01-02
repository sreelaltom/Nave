import java.util.List;

class Main {
    record Node(List<Node> children) {}

    static Node build(int depth) {
        if (depth == 0) return new Node(List.of());
        return new Node(List.of(build(depth - 1), build(depth - 1)));
    }

    static long count(Node node) {
        long total = 1;
        for (Node child : node.children()) total += count(child);
        return total;
    }

    public static void main(String[] args) {
        long total = 0;
        for (int i = 0; i < 40; i++) total += count(build(16));
        System.out.println(total);
    }
}
