import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

class Main {
    public static void main(String[] args) {
        long x = 1;
        List<Long> values = new ArrayList<>();
        for (int i = 0; i < 300000; i++) {
            x = (x * 1103515245L + 12345) % 2147483648L;
            values.add(x);
        }
        Collections.sort(values);
        System.out.println(values.get(0) + values.get(150000));
    }
}
