class Main {
    static long longest(long limit) {
        long best = 0;
        for (long start = 1; start < limit; start++) {
            long n = start, steps = 0;
            while (n != 1) {
                n = n % 2 == 0 ? n / 2 : n * 3 + 1;
                steps++;
            }
            best = Math.max(best, steps);
        }
        return best;
    }

    public static void main(String[] args) {
        System.out.println(longest(300000));
    }
}
