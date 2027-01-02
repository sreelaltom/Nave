#include <iostream>
#include <string>
#include <vector>
std::vector<std::string> split(const std::string &text, char separator) {
    std::vector<std::string> parts;
    size_t start = 0, end;
    while ((end = text.find(separator, start)) != std::string::npos) {
        parts.push_back(text.substr(start, end - start));
        start = end + 1;
    }
    parts.push_back(text.substr(start));
    return parts;
}
bool ends_with(const std::string &text, const std::string &end) {
    return text.size() >= end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
}
int main() {
    std::vector<std::string> words;
    for (int i = 0; i < 1000000; ++i) words.push_back("w" + std::to_string(i % 1000));
    std::string joined;
    for (const auto &word : words) {
        if (!joined.empty()) joined += " ";
        joined += word;
    }
    size_t total = 0;
    for (const auto &word : split(joined, ' '))
        if (word == "w7" || ends_with(word, "99")) total += word.size();
    std::cout << total << "\n";
}
