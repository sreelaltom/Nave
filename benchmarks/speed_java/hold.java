import java.util.ArrayList;
import java.util.List;

class Main {
    public static void main(String[] args) {
        List<Long> numbers = new ArrayList<>();
        for (long i = 0; i < 5_000_000; i++) numbers.add(i * 3 % 1_000_003);
        long total = 0;
        for (long number : numbers) total += number;
        System.out.println(total + numbers.get(4_000_000));
    }
}
