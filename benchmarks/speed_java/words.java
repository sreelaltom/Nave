import java.util.HashMap;
import java.util.Map;

class Main {
    public static void main(String[] args) {
        Map<String, Integer> counts = new HashMap<>();
        long x = 1;
        for (int i = 0; i < 1000000; i++) {
            x = (x * 1103515245L + 12345) % 2147483648L;
            counts.merge("w" + x % 50000, 1, Integer::sum);
        }
        System.out.println(counts.size() + counts.get("w7"));
    }
}
