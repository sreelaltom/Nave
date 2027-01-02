import java.util.ArrayList;
import java.util.List;

record Sale(long id, double price, long count) {}

class Main {
    public static void main(String[] args) {
        List<Sale> sales = new ArrayList<>();
        for (long i = 0; i < 1000000; i++) sales.add(new Sale(i, i * 0.5, i % 7));
        double total = 0;
        for (Sale sale : sales) if (sale.count() > 2) total += sale.price() * sale.count();
        System.out.printf("%.1f%n", total);
    }
}
