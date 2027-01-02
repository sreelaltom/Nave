class Main {
    public static void main(String[] args) {
        double x = 1, y = 0;
        for (int i = 0; i < 5000000; i++) {
            double speed = 1 - (x * x + y * y);
            x = x - y * 0.001;
            y = y + x * 0.001 + speed * 0.0001;
        }
        System.out.printf("%.9f%n", x);
    }
}
