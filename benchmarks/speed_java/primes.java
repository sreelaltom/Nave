class Main {
    static boolean isPrime(long n) {
        for (long divisor = 2; divisor * divisor <= n; divisor++)
            if (n % divisor == 0) return false;
        return true;
    }

    public static void main(String[] args) {
        int count = 0;
        for (long n = 2; n < 300000; n++) if (isPrime(n)) count++;
        System.out.println(count);
    }
}
