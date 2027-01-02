import java.util.HashMap;
import java.util.Map;

class Main {
    public static void main(String[] args) {
        Map<Long, Long> squares = new HashMap<>();
        for (long i = 0; i < 1000000; i++) squares.put(i * 7, i);
        long total = 0;
        for (long i = 0; i < 1000000; i++) total += squares.get(i * 7);
        System.out.println(total);
    }
}
