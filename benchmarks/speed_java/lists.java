import java.util.ArrayList;
import java.util.List;

class Main {
    static List<List<Long>> make(int size, int seed) {
        List<List<Long>> rows = new ArrayList<>();
        for (int i = 0; i < size; i++) {
            List<Long> row = new ArrayList<>();
            for (int j = 0; j < size; j++) row.add((long) (i * seed + j) % 10);
            rows.add(row);
        }
        return rows;
    }

    public static void main(String[] args) {
        List<List<Long>> a = make(160, 3), b = make(160, 7);
        long total = 0;
        for (int i = 0; i < 160; i++)
            for (int j = 0; j < 160; j++) {
                long sum = 0;
                for (int k = 0; k < 160; k++) sum += a.get(i).get(k) * b.get(k).get(j);
                total += sum % 7;
            }
        System.out.println(total);
    }
}
