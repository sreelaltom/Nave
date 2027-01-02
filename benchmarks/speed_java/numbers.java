class Main {
    public static void main(String[] args) {
        long x = 1, total = 0;
        for (long i = 0; i < 10000000; i++) {
            x = (x * 1103515245L + 12345) % 2147483648L;
            if (x % 3 == 0) total += i;
        }
        System.out.println(total);
    }
}
