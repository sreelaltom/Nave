class Main {
    public static void main(String[] args) {
        long total = 0;
        for (long i = 0; i < 3_000_000; i++) {
            String label = "item " + i + ": " + i * 7;
            total += label.length();
        }
        System.out.println(total);
    }
}
