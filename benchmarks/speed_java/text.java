import java.util.ArrayList;
import java.util.List;

class Main {
    public static void main(String[] args) {
        List<String> words = new ArrayList<>();
        for (int i = 0; i < 1000000; i++) words.add("w" + i % 1000);
        int total = 0;
        for (String word : String.join(" ", words).split(" "))
            if (word.equals("w7") || word.endsWith("99")) total += word.length();
        System.out.println(total);
    }
}
